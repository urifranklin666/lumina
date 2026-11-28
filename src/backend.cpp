#include "backend.h"
#include "portalfilepicker.h"

#include <QCamera>
#include <QCameraDevice>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMediaCaptureSession>
#include <QMediaDevices>
#include <QSaveFile>
#include <QStandardPaths>
#include <QVideoFrame>
#include <QVideoSink>
#include <algorithm>
#include <cmath>

namespace {

Backend::Paths defaultPaths() {
    Backend::Paths p;
    const QString cfg = qEnvironmentVariable("XDG_CONFIG_HOME", QDir::homePath() + QStringLiteral("/.config"));
    p.snapkamEffectsDir = cfg + QStringLiteral("/snapkam/effects");
    const QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    p.defaultExportDir = docs.isEmpty() ? QDir::homePath() : docs;
    return p;
}

QVariantMap layerToVariant(const LayerSpec &l) {
    QVariantMap m;
    m.insert(QStringLiteral("id"), l.id);
    m.insert(QStringLiteral("name"), l.name);
    m.insert(QStringLiteral("kind"), l.kind);
    m.insert(QStringLiteral("enabled"), l.enabled);
    m.insert(QStringLiteral("blendMode"), l.blendMode);
    m.insert(QStringLiteral("opacity"), l.opacity);
    m.insert(QStringLiteral("paletteId"), l.paletteId);
    m.insert(QStringLiteral("invertPalette"), l.invertPalette);
    m.insert(QStringLiteral("colorCycles"), l.colorCycles);
    m.insert(QStringLiteral("scale"), l.scale);
    m.insert(QStringLiteral("speed"), l.speed);
    m.insert(QStringLiteral("detail"), l.detail);
    m.insert(QStringLiteral("glow"), l.glow);
    m.insert(QStringLiteral("sharpness"), l.sharpness);
    m.insert(QStringLiteral("warp"), l.warp);
    return m;
}

} // namespace

Backend::Backend(FilePicker *picker, QObject *parent)
    : Backend(defaultPaths(), picker, true, parent) {}

Backend::Backend(const Paths &paths, FilePicker *picker, bool startRenderLoop, QObject *parent)
    : QObject(parent),
      m_paths(paths),
      m_picker(picker ? picker : new PortalFilePicker(this)) {
    m_doc = ShaderBuilder::builtinPresets().first();
    m_cachedSnapKamGlsl = ShaderBuilder::generate(m_doc, ShaderFormat::SnapKam, true);

    connect(&m_snapkamWatcher, &QFileSystemWatcher::directoryChanged, this, &Backend::refreshSnapKamEffects);
    connect(&m_snapkamWatcher, &QFileSystemWatcher::fileChanged, this, &Backend::refreshSnapKamEffects);
    refreshSnapKamEffects();
    refreshCameras();

    m_clock.start();
    m_fpsWindowStartMs = m_clock.elapsed();

    if (startRenderLoop) {
        QString gpuErr;
        if (m_renderer.initialize(gpuErr)) {
            emit gpuChanged();
        } else {
            reportStatus(gpuErr, true);
        }
        m_renderTimer.setInterval(33);
        connect(&m_renderTimer, &QTimer::timeout, this, &Backend::tickFrame);
        m_renderTimer.start();
        tickFrame();
    }
}

Backend::~Backend() {
    stopCameraCapture();
}

bool Backend::writeTextAtomically(const QString &path, const QByteArray &utf8Data, QString &errorOut) {
    const QFileInfo info(path);
    QDir parentDir = info.dir();
    if (!parentDir.exists() && !parentDir.mkpath(QStringLiteral("."))) {
        errorOut = QObject::tr("Could not create directory %1.").arg(parentDir.absolutePath());
        return false;
    }

    QSaveFile save(path);
    if (!save.open(QIODevice::WriteOnly)) {
        errorOut = save.errorString();
        return false;
    }
    if (save.write(utf8Data) != utf8Data.size()) {
        errorOut = save.errorString();
        save.cancelWriting();
        return false;
    }
    if (!save.commit()) {
        errorOut = save.errorString();
        return false;
    }
    return true;
}

void Backend::pushUndoSnapshot() {
    m_undoStack.append(m_doc);
    if (m_undoStack.size() > 40)
        m_undoStack.removeFirst();
    m_redoStack.clear();
    emit historyChanged();
}

void Backend::rebuildCachedShader(bool markDirty) {
    m_cachedSnapKamGlsl = ShaderBuilder::generate(m_doc, ShaderFormat::SnapKam, true);
    if (markDirty && !m_dirty) {
        m_dirty = true;
        emit dirtyChanged();
    }
    emit documentChanged();
    emit selectionChanged();
}

void Backend::setTitle(const QString &title) {
    const QString trimmed = title.left(60);
    if (m_doc.title == trimmed)
        return;
    pushUndoSnapshot();
    m_doc.title = trimmed;
    if (m_doc.customCodeMode) {
        // Update or insert `// name:` header in custom code as well.
        QStringList lines = m_doc.customCode.split('\n');
        if (!lines.isEmpty() && lines.first().trimmed().startsWith(QStringLiteral("// name:"))) {
            lines[0] = QStringLiteral("// name: %1").arg(trimmed);
        } else {
            lines.prepend(QStringLiteral("// name: %1").arg(trimmed));
        }
        m_doc.customCode = lines.join('\n');
    }
    rebuildCachedShader(true);
}

void Backend::setPlaying(bool on) {
    if (m_playing == on)
        return;
    m_playing = on;
    emit playbackChanged();
}

void Backend::togglePlay() {
    setPlaying(!m_playing);
}

void Backend::setSpeed(double s) {
    s = std::clamp(s, 0.0, 3.0);
    if (qFuzzyCompare(m_speed, s))
        return;
    m_speed = s;
    emit playbackChanged();
}

void Backend::setStrength(double a) {
    a = std::clamp(a, 0.0, 1.0);
    if (qFuzzyCompare(m_strength, a))
        return;
    m_strength = a;
    emit previewParamsChanged();
}

void Backend::setWhereMode(int w) {
    w = std::clamp(w, 0, 2);
    if (m_whereMode == w)
        return;
    m_whereMode = w;
    if (w != 0 && (m_backdropMode == 4 || m_backdropMode == 3)) {
        reportStatus(tr("Person/Background preview uses the Studio Portrait mask; SnapKam applies its live segmenter automatically."), false);
    }
    emit previewParamsChanged();
}

void Backend::setBackdropMode(int mode) {
    mode = std::clamp(mode, 0, 4);
    if (m_backdropMode == mode)
        return;
    m_backdropMode = mode;
    if (mode == 4) {
        startCameraCapture();
    } else {
        stopCameraCapture();
    }
    m_renderer.resetHistory();
    emit backdropChanged();
}

void Backend::refreshCameras() {
    const QString prevId = (m_selectedCameraIndex >= 0 && m_selectedCameraIndex < m_cameras.size())
                               ? m_cameras.at(m_selectedCameraIndex).toMap().value(QStringLiteral("id")).toString()
                               : QString();

    QVariantList list;
    int preferredPhysical = -1;
    int restoredIndex = -1;
    const auto devs = QMediaDevices::videoInputs();
    for (int i = 0; i < devs.size(); ++i) {
        const QCameraDevice &dev = devs.at(i);
        const QString id = QString::fromUtf8(dev.id());
        const QString desc = dev.description();
        QVariantMap m;
        m.insert(QStringLiteral("id"), id);
        m.insert(QStringLiteral("description"), desc);
        list.append(m);

        if (!prevId.isEmpty() && id == prevId)
            restoredIndex = i;

        const bool looksVirtual = desc.contains(QStringLiteral("loopback"), Qt::CaseInsensitive) ||
                                  desc.contains(QStringLiteral("SnapKam"), Qt::CaseInsensitive) ||
                                  desc.contains(QStringLiteral("Dummy"), Qt::CaseInsensitive) ||
                                  desc.contains(QStringLiteral("Virtual"), Qt::CaseInsensitive);
        if (preferredPhysical < 0 && !looksVirtual)
            preferredPhysical = i;
    }
    m_cameras = list;
    if (restoredIndex >= 0)
        m_selectedCameraIndex = restoredIndex;
    else if (preferredPhysical >= 0)
        m_selectedCameraIndex = preferredPhysical;
    else
        m_selectedCameraIndex = 0;
    emit camerasChanged();
}

void Backend::setSelectedCameraIndex(int index) {
    if (index < 0 || index >= m_cameras.size())
        return;
    const bool changed = (index != m_selectedCameraIndex);
    m_selectedCameraIndex = index;
    if (changed)
        emit camerasChanged();
    const QString name = m_cameras.at(index).toMap().value(QStringLiteral("description")).toString();
    if (m_backdropMode != 4) {
        setBackdropMode(4);
    } else if (changed) {
        startCameraCapture();
    }
    reportStatus(tr("Using camera: %1").arg(name));
}

void Backend::startCameraCapture() {
    stopCameraCapture();
    const auto devs = QMediaDevices::videoInputs();
    if (devs.isEmpty()) {
        reportStatus(tr("No webcam was detected. Showing the Studio Portrait instead."), true);
        m_backdropMode = 0;
        emit backdropChanged();
        return;
    }

    const int idx = std::clamp(m_selectedCameraIndex, 0, int(devs.size()) - 1);
    m_captureSession = new QMediaCaptureSession(this);
    m_camera = new QCamera(devs.at(idx), m_captureSession);
    m_videoSink = new QVideoSink(m_captureSession);
    m_captureSession->setCamera(m_camera);
    m_captureSession->setVideoSink(m_videoSink);

    connect(m_camera, &QCamera::errorOccurred, this, [this](QCamera::Error err, const QString &errStr) {
        if (err != QCamera::NoError) {
            reportStatus(tr("Camera unavailable: %1").arg(errStr), true);
        }
    });
    connect(m_videoSink, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame &vf) {
        if (!vf.isValid())
            return;
        const QImage img = vf.toImage();
        if (!img.isNull())
            m_cameraFrame = img.scaled(640, 360, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    });
    m_camera->start();
}

void Backend::stopCameraCapture() {
    if (m_camera) {
        m_camera->stop();
    }
    delete m_captureSession;
    m_captureSession = nullptr;
    m_camera = nullptr;
    m_videoSink = nullptr;
}

void Backend::reseed() {
    m_seed = std::fmod(m_seed * 1.618f + 7.31f, 97.0f);
    reportStatus(tr("Reseeded variation (%1) — just like clicking the picture in SnapKam.").arg(QString::number(m_seed, 'f', 1)));
}

QVariantList Backend::presets() const {
    QVariantList out;
    for (const EffectDocument &p : ShaderBuilder::builtinPresets()) {
        QVariantMap m;
        m.insert(QStringLiteral("id"), p.id);
        m.insert(QStringLiteral("title"), p.title);
        m.insert(QStringLiteral("label"),
                 p.category == QLatin1String("Camera")
                     ? QStringLiteral("[Webcam FX] %1").arg(p.title)
                     : QStringLiteral("[Background / Gen] %1").arg(p.title));
        m.insert(QStringLiteral("category"), p.category);
        m.insert(QStringLiteral("summary"), p.summary);
        out.append(m);
    }
    return out;
}

QVariantList Backend::layers() const {
    QVariantList out;
    for (const LayerSpec &l : m_doc.layers)
        out.append(layerToVariant(l));
    return out;
}

QVariantMap Backend::selectedLayer() const {
    if (m_doc.layers.isEmpty())
        return {};
    const int idx = std::clamp(m_selectedLayerIndex, 0, int(m_doc.layers.size()) - 1);
    return layerToVariant(m_doc.layers.at(idx));
}

QVariantMap Backend::warp() const {
    QVariantMap m;
    m.insert(QStringLiteral("mirrorWedges"), m_doc.warp.mirrorWedges);
    m.insert(QStringLiteral("swirl"), m_doc.warp.swirl);
    m.insert(QStringLiteral("ripple"), m_doc.warp.ripple);
    m.insert(QStringLiteral("fisheye"), m_doc.warp.fisheye);
    m.insert(QStringLiteral("pixelate"), m_doc.warp.pixelate);
    m.insert(QStringLiteral("tapeTear"), m_doc.warp.tapeTear);
    m.insert(QStringLiteral("zoom"), m_doc.warp.zoom);
    m.insert(QStringLiteral("spinSpeed"), m_doc.warp.spinSpeed);
    return m;
}

QVariantMap Backend::polish() const {
    QVariantMap m;
    m.insert(QStringLiteral("rgbSplit"), m_doc.polish.rgbSplit);
    m.insert(QStringLiteral("bloom"), m_doc.polish.bloom);
    m.insert(QStringLiteral("vignette"), m_doc.polish.vignette);
    m.insert(QStringLiteral("scanlines"), m_doc.polish.scanlines);
    m.insert(QStringLiteral("grain"), m_doc.polish.grain);
    m.insert(QStringLiteral("contrast"), m_doc.polish.contrast);
    m.insert(QStringLiteral("saturation"), m_doc.polish.saturation);
    m.insert(QStringLiteral("hueTurn"), m_doc.polish.hueTurn);
    return m;
}

void Backend::loadPreset(const QString &id) {
    for (const EffectDocument &p : ShaderBuilder::builtinPresets()) {
        if (p.id == id) {
            pushUndoSnapshot();
            m_doc = p;
            m_selectedLayerIndex = 0;
            m_renderer.resetHistory();
            m_dirty = false;
            emit dirtyChanged();
            rebuildCachedShader(false);
            reportStatus(tr("Loaded preset: %1").arg(p.title));
            return;
        }
    }
}

void Backend::surpriseMe() {
    pushUndoSnapshot();
    m_randomCounter = m_randomCounter * 1664525u + 1013904223u + unsigned(m_clock.nsecsElapsed() & 0xffff);
    m_doc = ShaderBuilder::randomDocument(m_randomCounter);
    m_selectedLayerIndex = 0;
    m_renderer.resetHistory();
    rebuildCachedShader(true);
    reportStatus(tr("Rolled a fresh shader combination: %1").arg(m_doc.title));
}

void Backend::mutate() {
    pushUndoSnapshot();
    m_randomCounter = m_randomCounter * 22695477u + 1u + unsigned(m_clock.nsecsElapsed() & 0xffff);
    m_doc = ShaderBuilder::mutatedDocument(m_doc, m_randomCounter);
    rebuildCachedShader(true);
    reportStatus(tr("Evolved %1 by 15%.").arg(m_doc.title));
}

void Backend::undo() {
    if (m_undoStack.isEmpty())
        return;
    m_redoStack.append(m_doc);
    m_doc = m_undoStack.takeLast();
    m_selectedLayerIndex = std::clamp(m_selectedLayerIndex, 0, std::max(0, int(m_doc.layers.size()) - 1));
    emit historyChanged();
    rebuildCachedShader(true);
}

void Backend::redo() {
    if (m_redoStack.isEmpty())
        return;
    m_undoStack.append(m_doc);
    m_doc = m_redoStack.takeLast();
    m_selectedLayerIndex = std::clamp(m_selectedLayerIndex, 0, std::max(0, int(m_doc.layers.size()) - 1));
    emit historyChanged();
    rebuildCachedShader(true);
}

void Backend::selectLayer(int index) {
    if (index < 0 || index >= m_doc.layers.size() || index == m_selectedLayerIndex)
        return;
    m_selectedLayerIndex = index;
    emit selectionChanged();
    emit documentChanged();
}

void Backend::addLayer(const QString &kind) {
    if (m_doc.layers.size() >= 6) {
        reportStatus(tr("Up to 6 layers can be stacked in one effect."), true);
        return;
    }
    pushUndoSnapshot();
    m_doc.customCodeMode = false;
    LayerSpec layer = ShaderBuilder::defaultLayer(kind, tr("Layer %1").arg(m_doc.layers.size() + 1));
    if (!m_doc.layers.isEmpty()) {
        layer.blendMode = QStringLiteral("screen");
        layer.opacity = 0.75;
    }
    m_doc.layers.append(layer);
    m_selectedLayerIndex = int(m_doc.layers.size()) - 1;
    rebuildCachedShader(true);
}

void Backend::removeLayer(int index) {
    if (m_doc.layers.size() <= 1 || index < 0 || index >= m_doc.layers.size())
        return;
    pushUndoSnapshot();
    m_doc.customCodeMode = false;
    m_doc.layers.removeAt(index);
    m_selectedLayerIndex = std::clamp(m_selectedLayerIndex, 0, int(m_doc.layers.size()) - 1);
    rebuildCachedShader(true);
}

void Backend::duplicateLayer(int index) {
    if (index < 0 || index >= m_doc.layers.size() || m_doc.layers.size() >= 6)
        return;
    pushUndoSnapshot();
    m_doc.customCodeMode = false;
    LayerSpec copy = m_doc.layers.at(index);
    copy.id = QStringLiteral("layer_dup_%1").arg(m_clock.nsecsElapsed() % 1000000);
    copy.name = tr("%1 Copy").arg(copy.name);
    m_doc.layers.insert(index + 1, copy);
    m_selectedLayerIndex = index + 1;
    rebuildCachedShader(true);
}

void Backend::moveLayer(int index, int delta) {
    const int target = index + delta;
    if (index < 0 || index >= m_doc.layers.size() || target < 0 || target >= m_doc.layers.size())
        return;
    pushUndoSnapshot();
    m_doc.customCodeMode = false;
    m_doc.layers.swapItemsAt(index, target);
    m_selectedLayerIndex = target;
    rebuildCachedShader(true);
}

void Backend::setLayerField(int index, const QString &field, const QVariant &value) {
    if (index < 0 || index >= m_doc.layers.size())
        return;
    m_doc.customCodeMode = false;
    LayerSpec &l = m_doc.layers[index];
    if (field == QLatin1String("name")) l.name = value.toString().left(40);
    else if (field == QLatin1String("kind")) { pushUndoSnapshot(); l.kind = value.toString(); }
    else if (field == QLatin1String("enabled")) { pushUndoSnapshot(); l.enabled = value.toBool(); }
    else if (field == QLatin1String("blendMode")) { pushUndoSnapshot(); l.blendMode = value.toString(); }
    else if (field == QLatin1String("opacity")) l.opacity = std::clamp(value.toDouble(), 0.0, 1.0);
    else if (field == QLatin1String("paletteId")) { pushUndoSnapshot(); l.paletteId = value.toString(); }
    else if (field == QLatin1String("invertPalette")) { pushUndoSnapshot(); l.invertPalette = value.toBool(); }
    else if (field == QLatin1String("colorCycles")) l.colorCycles = std::clamp(value.toDouble(), 0.25, 8.0);
    else if (field == QLatin1String("scale")) l.scale = std::clamp(value.toDouble(), 0.2, 10.0);
    else if (field == QLatin1String("speed")) l.speed = std::clamp(value.toDouble(), 0.0, 4.0);
    else if (field == QLatin1String("detail")) l.detail = std::clamp(value.toDouble(), 1.0, 6.0);
    else if (field == QLatin1String("glow")) l.glow = std::clamp(value.toDouble(), 0.2, 3.5);
    else if (field == QLatin1String("sharpness")) l.sharpness = std::clamp(value.toDouble(), 0.2, 3.0);
    else if (field == QLatin1String("warp")) l.warp = std::clamp(value.toDouble(), 0.0, 3.0);
    rebuildCachedShader(true);
}

void Backend::setWarpField(const QString &field, const QVariant &value) {
    m_doc.customCodeMode = false;
    LensWarpSpec &w = m_doc.warp;
    if (field == QLatin1String("mirrorWedges")) w.mirrorWedges = std::clamp(value.toInt(), 0, 16);
    else if (field == QLatin1String("swirl")) w.swirl = std::clamp(value.toDouble(), -4.0, 4.0);
    else if (field == QLatin1String("ripple")) w.ripple = std::clamp(value.toDouble(), 0.0, 1.5);
    else if (field == QLatin1String("fisheye")) w.fisheye = std::clamp(value.toDouble(), -0.9, 1.2);
    else if (field == QLatin1String("pixelate")) w.pixelate = std::clamp(value.toInt(), 0, 200);
    else if (field == QLatin1String("tapeTear")) w.tapeTear = std::clamp(value.toDouble(), 0.0, 1.0);
    else if (field == QLatin1String("zoom")) w.zoom = std::clamp(value.toDouble(), 0.3, 3.0);
    else if (field == QLatin1String("spinSpeed")) w.spinSpeed = std::clamp(value.toDouble(), -2.0, 2.0);
    rebuildCachedShader(true);
}

void Backend::setPolishField(const QString &field, const QVariant &value) {
    m_doc.customCodeMode = false;
    PolishSpec &p = m_doc.polish;
    if (field == QLatin1String("rgbSplit")) p.rgbSplit = std::clamp(value.toDouble(), 0.0, 1.5);
    else if (field == QLatin1String("bloom")) p.bloom = std::clamp(value.toDouble(), 0.0, 1.5);
    else if (field == QLatin1String("vignette")) p.vignette = std::clamp(value.toDouble(), 0.0, 1.0);
    else if (field == QLatin1String("scanlines")) p.scanlines = std::clamp(value.toDouble(), 0.0, 1.0);
    else if (field == QLatin1String("grain")) p.grain = std::clamp(value.toDouble(), 0.0, 0.4);
    else if (field == QLatin1String("contrast")) p.contrast = std::clamp(value.toDouble(), 0.5, 2.0);
    else if (field == QLatin1String("saturation")) p.saturation = std::clamp(value.toDouble(), 0.0, 2.0);
    else if (field == QLatin1String("hueTurn")) p.hueTurn = std::clamp(value.toDouble(), 0.0, 1.0);
    rebuildCachedShader(true);
}

void Backend::resetWarp() {
    pushUndoSnapshot();
    m_doc.customCodeMode = false;
    m_doc.warp = LensWarpSpec{};
    rebuildCachedShader(true);
}

bool Backend::cameraOccluded() const {
    if (m_doc.customCodeMode)
        return false;
    static const QStringList camKinds = {
        QStringLiteral("camera"),
        QStringLiteral("trails"),
        QStringLiteral("liquid_chrome"),
        QStringLiteral("voronoi_glass")
    };
    for (const LayerSpec &l : m_doc.layers) {
        if (!l.enabled)
            continue;
        if (!camKinds.contains(l.kind) && l.blendMode == QLatin1String("normal") && l.opacity >= 0.95)
            return true;
    }
    return false;
}

void Backend::blendOverCamera() {
    pushUndoSnapshot();
    m_doc.customCodeMode = false;
    static const QStringList camKinds = {
        QStringLiteral("camera"),
        QStringLiteral("trails"),
        QStringLiteral("liquid_chrome"),
        QStringLiteral("voronoi_glass")
    };
    bool hasCamBase = false;
    for (const LayerSpec &l : m_doc.layers) {
        if (l.enabled && camKinds.contains(l.kind)) {
            hasCamBase = true;
            break;
        }
    }
    if (!hasCamBase && m_doc.layers.size() < 6) {
        m_doc.layers.prepend(ShaderBuilder::defaultLayer(QStringLiteral("camera"), tr("Camera Feed")));
    }
    for (int i = 0; i < m_doc.layers.size(); ++i) {
        LayerSpec &l = m_doc.layers[i];
        if (!camKinds.contains(l.kind) && l.blendMode == QLatin1String("normal")) {
            l.blendMode = QStringLiteral("screen");
            l.opacity = std::min(l.opacity, 0.72);
        }
    }
    m_selectedLayerIndex = int(m_doc.layers.size()) - 1;
    rebuildCachedShader(true);
    reportStatus(tr("Blended generative layer over the camera picture using Screen mode."));
}

void Backend::resetPolish() {
    pushUndoSnapshot();
    m_doc.customCodeMode = false;
    m_doc.polish = PolishSpec{};
    rebuildCachedShader(true);
}

void Backend::setCustomGlsl(const QString &code) {
    m_doc.customCodeMode = true;
    m_doc.customCode = code;
    m_doc.title = ShaderBuilder::extractName(code, m_doc.title);
    rebuildCachedShader(true);
}

void Backend::exitCustomCodeMode() {
    if (!m_doc.customCodeMode)
        return;
    pushUndoSnapshot();
    m_doc.customCodeMode = false;
    rebuildCachedShader(true);
    reportStatus(tr("Returned to Visual Layer Builder."));
}

bool Backend::saveToSnapKam() {
    const QString fileName = ShaderBuilder::slugify(m_doc.title) + QStringLiteral(".glsl");
    const QString targetPath = QDir(m_paths.snapkamEffectsDir).filePath(fileName);
    const QString glsl = ShaderBuilder::generate(m_doc, ShaderFormat::SnapKam, true);

    QString err;
    if (!writeTextAtomically(targetPath, glsl.toUtf8(), err)) {
        reportStatus(tr("Could not save to SnapKam: %1").arg(err), true);
        return false;
    }

    m_dirty = false;
    emit dirtyChanged();
    refreshSnapKamEffects();
    reportStatus(tr("Saved to SnapKam ('Yours'): %1").arg(targetPath), false);
    return true;
}

void Backend::exportGlslDialog(int formatInt) {
    const auto fmt = static_cast<ShaderFormat>(std::clamp(formatInt, 0, 2));
    const QString suggested = ShaderBuilder::slugify(m_doc.title) + QStringLiteral(".glsl");
    const QString code = ShaderBuilder::generate(m_doc, fmt, fmt == ShaderFormat::SnapKam);

    m_picker->saveFile(tr("Export GLSL Shader"), m_paths.defaultExportDir, suggested,
                       [this, code](const QString &chosenPath, const QString &portalError) {
                           if (!portalError.isEmpty()) {
                               reportStatus(portalError, true);
                               return;
                           }
                           if (chosenPath.isEmpty())
                               return;
                           QString path = chosenPath;
                           if (!path.endsWith(QStringLiteral(".glsl"), Qt::CaseInsensitive) &&
                               !path.endsWith(QStringLiteral(".frag"), Qt::CaseInsensitive)) {
                               path += QStringLiteral(".glsl");
                           }
                           QString writeErr;
                           if (!writeTextAtomically(path, code.toUtf8(), writeErr)) {
                               reportStatus(tr("Could not write %1: %2").arg(path, writeErr), true);
                               return;
                           }
                           m_paths.defaultExportDir = QFileInfo(path).absolutePath();
                           m_dirty = false;
                           emit dirtyChanged();
                           reportStatus(tr("Exported shader to %1").arg(path));
                       });
}

void Backend::openGlslDialog() {
    const QString startDir = QDir(m_paths.snapkamEffectsDir).exists() ? m_paths.snapkamEffectsDir : m_paths.defaultExportDir;
    m_picker->openFile(tr("Open GLSL Effect"), startDir,
                       [this](const QString &path, const QString &portalError) {
                           if (!portalError.isEmpty()) {
                               reportStatus(portalError, true);
                               return;
                           }
                           if (!path.isEmpty())
                               loadGlslFile(path);
                       });
}

void Backend::openBackdropDialog() {
    m_picker->openFile(tr("Choose Preview Picture"), m_paths.defaultExportDir,
                       [this](const QString &path, const QString &portalError) {
                           if (!portalError.isEmpty()) {
                               reportStatus(portalError, true);
                               return;
                           }
                           if (!path.isEmpty())
                               loadBackdropFile(path);
                       });
}

void Backend::saveSnapshotDialog() {
    const QString suggested = ShaderBuilder::slugify(m_doc.title) + QStringLiteral(".png");
    m_picker->saveFile(tr("Save Preview Snapshot"), m_paths.defaultExportDir, suggested,
                       [this](const QString &chosenPath, const QString &portalError) {
                           if (!portalError.isEmpty()) {
                               reportStatus(portalError, true);
                               return;
                           }
                           if (chosenPath.isEmpty())
                               return;
                           QString path = chosenPath;
                           if (!path.endsWith(QStringLiteral(".png"), Qt::CaseInsensitive))
                               path += QStringLiteral(".png");

                           const QSize hdSize(1920, 1080);
                           QImage srcPic;
                           if (m_backdropMode == 3 && !m_customBackdrop.isNull())
                               srcPic = m_customBackdrop.scaled(hdSize, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation).copy(0, 0, hdSize.width(), hdSize.height());
                           else if (m_backdropMode == 4 && !m_cameraFrame.isNull())
                               srcPic = m_cameraFrame.scaled(hdSize, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation).copy(0, 0, hdSize.width(), hdSize.height());
                           else
                               srcPic = GpuRenderer::makeBackdrop(static_cast<GpuRenderer::BackdropKind>(std::clamp(m_backdropMode, 0, 2)), hdSize, m_simTime);

                           const QImage mask = GpuRenderer::makePortraitMask(hdSize, m_simTime);
                           QString err;
                           const QImage rendered = m_renderer.renderFrame(m_cachedSnapKamGlsl, srcPic, mask, m_simTime, float(m_strength), m_seed, m_whereMode, err);

                           QSaveFile out(path);
                           if (!out.open(QIODevice::WriteOnly) || !rendered.save(&out, "PNG") || !out.commit()) {
                               reportStatus(tr("Could not save snapshot to %1.").arg(path), true);
                               return;
                           }
                           reportStatus(tr("Saved 1080p snapshot to %1").arg(path));
                       });
}

bool Backend::loadGlslFile(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        reportStatus(tr("Could not open %1: %2").arg(path, file.errorString()), true);
        return false;
    }
    const QString src = QString::fromUtf8(file.readAll());
    EffectDocument loaded;
    if (!ShaderBuilder::tryLoadFromGlsl(src, QFileInfo(path).completeBaseName(), loaded)) {
        reportStatus(tr("Could not parse %1.").arg(path), true);
        return false;
    }
    pushUndoSnapshot();
    m_doc = loaded;
    m_selectedLayerIndex = 0;
    m_renderer.resetHistory();
    m_dirty = false;
    emit dirtyChanged();
    rebuildCachedShader(false);
    reportStatus(loaded.customCodeMode
                     ? tr("Loaded %1 in Custom GLSL mode.").arg(QFileInfo(path).fileName())
                     : tr("Loaded %1 with full visual layers.").arg(m_doc.title));
    return true;
}

bool Backend::loadBackdropFile(const QString &path) {
    QImage img(path);
    if (img.isNull()) {
        reportStatus(tr("Could not load image %1.").arg(path), true);
        return false;
    }
    m_customBackdrop = img.scaled(960, 540, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    setBackdropMode(3);
    reportStatus(tr("Using %1 as preview picture.").arg(QFileInfo(path).fileName()));
    return true;
}

bool Backend::openFileArgument(const QString &path) {
    if (path.endsWith(QStringLiteral(".glsl"), Qt::CaseInsensitive) ||
        path.endsWith(QStringLiteral(".frag"), Qt::CaseInsensitive)) {
        return loadGlslFile(path);
    }
    return loadBackdropFile(path);
}

void Backend::copyCode(int formatInt) {
    const auto fmt = static_cast<ShaderFormat>(std::clamp(formatInt, 0, 2));
    const QString code = ShaderBuilder::generate(m_doc, fmt, fmt == ShaderFormat::SnapKam);
    if (auto *cb = QGuiApplication::clipboard())
        cb->setText(code);
    reportStatus(tr("Copied GLSL shader code to clipboard."));
}

void Backend::refreshSnapKamEffects() {
    const auto watched = m_snapkamWatcher.directories() + m_snapkamWatcher.files();
    if (!watched.isEmpty())
        m_snapkamWatcher.removePaths(watched);

    QDir dir(m_paths.snapkamEffectsDir);
    QString ancestor = m_paths.snapkamEffectsDir;
    while (!QFileInfo::exists(ancestor) && ancestor != QStringLiteral("/"))
        ancestor = QFileInfo(ancestor).absolutePath();
    if (QFileInfo::exists(ancestor))
        m_snapkamWatcher.addPath(ancestor);
    if (dir.exists())
        m_snapkamWatcher.addPath(dir.absolutePath());

    QVariantList list;
    if (dir.exists()) {
        const auto entries = dir.entryInfoList({QStringLiteral("*.glsl")}, QDir::Files, QDir::Name);
        for (const QFileInfo &entry : entries) {
            QFile f(entry.filePath());
            if (!f.open(QIODevice::ReadOnly))
                continue;
            const QString head = QString::fromUtf8(f.read(4096));
            QVariantMap item;
            item.insert(QStringLiteral("fileName"), entry.fileName());
            item.insert(QStringLiteral("name"), ShaderBuilder::extractName(head, entry.completeBaseName()));
            item.insert(QStringLiteral("path"), entry.filePath());
            item.insert(QStringLiteral("hasRecipe"), head.contains(QStringLiteral("// lumina:")) ||
                                                     QString::fromUtf8(f.readAll()).contains(QStringLiteral("// lumina:")));
            list.append(item);
            m_snapkamWatcher.addPath(entry.filePath());
        }
    }
    m_snapkamEffects = list;
    emit snapkamEffectsChanged();
}

void Backend::renderOnce() {
    tickFrame();
}

void Backend::tickFrame() {
    const qint64 nowNs = m_clock.nsecsElapsed();
    if (m_lastTickNs == 0)
        m_lastTickNs = nowNs;
    const double dt = double(nowNs - m_lastTickNs) * 1e-9;
    m_lastTickNs = nowNs;

    if (m_playing)
        m_simTime += dt * m_speed;

    const QSize previewSize(640, 360);
    QImage srcPic;
    if (m_backdropMode == 4 && !m_cameraFrame.isNull()) {
        srcPic = m_cameraFrame;
    } else if (m_backdropMode == 3 && !m_customBackdrop.isNull()) {
        srcPic = m_customBackdrop;
    } else {
        const auto kind = static_cast<GpuRenderer::BackdropKind>(std::clamp(m_backdropMode, 0, 2));
        srcPic = GpuRenderer::makeBackdrop(kind, previewSize, m_simTime);
    }

    const QImage mask = (m_whereMode != 0) ? GpuRenderer::makePortraitMask(srcPic.size(), m_simTime) : QImage();
    QString err;
    m_frame = m_renderer.renderFrame(m_cachedSnapKamGlsl, srcPic, mask, m_simTime, float(m_strength), m_seed, m_whereMode, err);
    if (err != m_shaderError) {
        m_shaderError = err;
        emit shaderErrorChanged();
    }
    emit frameChanged();

    ++m_framesInWindow;
    const qint64 nowMs = m_clock.elapsed();
    if (nowMs - m_fpsWindowStartMs >= 1000) {
        m_fps = int(std::lround(double(m_framesInWindow) * 1000.0 / double(std::max<qint64>(1, nowMs - m_fpsWindowStartMs))));
        m_framesInWindow = 0;
        m_fpsWindowStartMs = nowMs;
        emit fpsChanged();
    }
}

void Backend::reportStatus(const QString &msg, bool isError) {
    m_statusMessage = msg;
    m_statusIsError = isError;
    emit statusChanged();
}
