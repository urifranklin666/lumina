#pragma once

#include "filepicker.h"
#include "gpurenderer.h"
#include "shaderbuilder.h"

#include <QElapsedTimer>
#include <QFileSystemWatcher>
#include <QImage>
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

class QCamera;
class QMediaCaptureSession;
class QVideoSink;

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY documentChanged)
    Q_PROPERTY(bool playing READ playing WRITE setPlaying NOTIFY playbackChanged)
    Q_PROPERTY(double speed READ speed WRITE setSpeed NOTIFY playbackChanged)
    Q_PROPERTY(double strength READ strength WRITE setStrength NOTIFY previewParamsChanged)
    Q_PROPERTY(int whereMode READ whereMode WRITE setWhereMode NOTIFY previewParamsChanged)
    Q_PROPERTY(int backdropMode READ backdropMode WRITE setBackdropMode NOTIFY backdropChanged)
    Q_PROPERTY(QVariantList cameras READ cameras NOTIFY camerasChanged)
    Q_PROPERTY(int selectedCameraIndex READ selectedCameraIndex WRITE setSelectedCameraIndex NOTIFY camerasChanged)

    Q_PROPERTY(QVariantList presets READ presets CONSTANT)
    Q_PROPERTY(QVariantList palettes READ palettes CONSTANT)
    Q_PROPERTY(QVariantList layerKinds READ layerKinds CONSTANT)
    Q_PROPERTY(QVariantList blendModes READ blendModes CONSTANT)
    Q_PROPERTY(QVariantList snapkamEffects READ snapkamEffects NOTIFY snapkamEffectsChanged)
    Q_PROPERTY(QString snapkamFolder READ snapkamFolder CONSTANT)

    Q_PROPERTY(QVariantList layers READ layers NOTIFY documentChanged)
    Q_PROPERTY(int selectedLayerIndex READ selectedLayerIndex WRITE selectLayer NOTIFY selectionChanged)
    Q_PROPERTY(QVariantMap selectedLayer READ selectedLayer NOTIFY documentChanged)
    Q_PROPERTY(QVariantMap warp READ warp NOTIFY documentChanged)
    Q_PROPERTY(QVariantMap polish READ polish NOTIFY documentChanged)
    Q_PROPERTY(bool customCodeMode READ customCodeMode NOTIFY documentChanged)
    Q_PROPERTY(bool cameraOccluded READ cameraOccluded NOTIFY documentChanged)

    Q_PROPERTY(QString generatedGlsl READ generatedGlsl NOTIFY documentChanged)
    Q_PROPERTY(QString standaloneGlsl READ standaloneGlsl NOTIFY documentChanged)
    Q_PROPERTY(QString shadertoyGlsl READ shadertoyGlsl NOTIFY documentChanged)
    Q_PROPERTY(QString targetFileName READ targetFileName NOTIFY documentChanged)

    Q_PROPERTY(QImage frame READ frame NOTIFY frameChanged)
    Q_PROPERTY(QString shaderError READ shaderError NOTIFY shaderErrorChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusChanged)
    Q_PROPERTY(bool statusIsError READ statusIsError NOTIFY statusChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY dirtyChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyChanged)
    Q_PROPERTY(QString gpuName READ gpuName NOTIFY gpuChanged)
    Q_PROPERTY(int fps READ fps NOTIFY fpsChanged)

public:
    struct Paths {
        QString snapkamEffectsDir;
        QString defaultExportDir;
    };

    explicit Backend(FilePicker *picker = nullptr, QObject *parent = nullptr);
    explicit Backend(const Paths &paths, FilePicker *picker = nullptr, bool startRenderLoop = true, QObject *parent = nullptr);
    ~Backend() override;

    QString title() const { return m_doc.title; }
    void setTitle(const QString &title);

    bool playing() const { return m_playing; }
    void setPlaying(bool on);

    double speed() const { return m_speed; }
    void setSpeed(double s);

    double strength() const { return m_strength; }
    void setStrength(double a);

    int whereMode() const { return m_whereMode; }
    void setWhereMode(int w);

    int backdropMode() const { return m_backdropMode; }
    void setBackdropMode(int mode);

    QVariantList cameras() const { return m_cameras; }
    int selectedCameraIndex() const { return m_selectedCameraIndex; }
    void setSelectedCameraIndex(int index);

    QVariantList presets() const;
    QVariantList palettes() const { return ShaderBuilder::palettesVariant(); }
    QVariantList layerKinds() const { return ShaderBuilder::layerKindsVariant(); }
    QVariantList blendModes() const { return ShaderBuilder::blendModesVariant(); }
    QVariantList snapkamEffects() const { return m_snapkamEffects; }
    QString snapkamFolder() const { return m_paths.snapkamEffectsDir; }

    QVariantList layers() const;
    int selectedLayerIndex() const { return m_selectedLayerIndex; }
    QVariantMap selectedLayer() const;
    QVariantMap warp() const;
    QVariantMap polish() const;
    bool customCodeMode() const { return m_doc.customCodeMode; }
    bool cameraOccluded() const;

    QString generatedGlsl() const { return m_cachedSnapKamGlsl; }
    QString standaloneGlsl() const { return ShaderBuilder::generate(m_doc, ShaderFormat::StandaloneGLES3, false); }
    QString shadertoyGlsl() const { return ShaderBuilder::generate(m_doc, ShaderFormat::Shadertoy, false); }
    QString targetFileName() const { return ShaderBuilder::slugify(m_doc.title) + QStringLiteral(".glsl"); }

    QImage frame() const { return m_frame; }
    QString shaderError() const { return m_shaderError; }
    QString statusMessage() const { return m_statusMessage; }
    bool statusIsError() const { return m_statusIsError; }
    bool dirty() const { return m_dirty; }
    bool canUndo() const { return !m_undoStack.isEmpty(); }
    bool canRedo() const { return !m_redoStack.isEmpty(); }
    QString gpuName() const { return m_renderer.gpuName(); }
    int fps() const { return m_fps; }

    Q_INVOKABLE void primaryAction() { togglePlay(); }
    Q_INVOKABLE void togglePlay();
    Q_INVOKABLE void reseed();
    Q_INVOKABLE void loadPreset(const QString &id);
    Q_INVOKABLE void surpriseMe();
    Q_INVOKABLE void mutate();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();

    Q_INVOKABLE void selectLayer(int index);
    Q_INVOKABLE void addLayer(const QString &kind);
    Q_INVOKABLE void removeLayer(int index);
    Q_INVOKABLE void duplicateLayer(int index);
    Q_INVOKABLE void moveLayer(int index, int delta);
    Q_INVOKABLE void setLayerField(int index, const QString &field, const QVariant &value);
    Q_INVOKABLE void setWarpField(const QString &field, const QVariant &value);
    Q_INVOKABLE void setPolishField(const QString &field, const QVariant &value);
    Q_INVOKABLE void resetWarp();
    Q_INVOKABLE void resetPolish();
    Q_INVOKABLE void blendOverCamera();

    Q_INVOKABLE void setCustomGlsl(const QString &code);
    Q_INVOKABLE void exitCustomCodeMode();

    Q_INVOKABLE bool saveToSnapKam();
    Q_INVOKABLE void exportGlslDialog(int format = 0);
    Q_INVOKABLE void openGlslDialog();
    Q_INVOKABLE void openBackdropDialog();
    Q_INVOKABLE void saveSnapshotDialog();
    Q_INVOKABLE bool loadGlslFile(const QString &path);
    Q_INVOKABLE bool loadBackdropFile(const QString &path);
    Q_INVOKABLE bool openFileArgument(const QString &path);
    Q_INVOKABLE void copyCode(int format = 0);
    Q_INVOKABLE void refreshSnapKamEffects();
    Q_INVOKABLE void refreshCameras();
    Q_INVOKABLE void renderOnce();

    static bool writeTextAtomically(const QString &path, const QByteArray &utf8Data, QString &errorOut);

signals:
    void documentChanged();
    void selectionChanged();
    void playbackChanged();
    void previewParamsChanged();
    void backdropChanged();
    void camerasChanged();
    void snapkamEffectsChanged();
    void frameChanged();
    void shaderErrorChanged();
    void statusChanged();
    void dirtyChanged();
    void historyChanged();
    void gpuChanged();
    void fpsChanged();

private:
    void pushUndoSnapshot();
    void rebuildCachedShader(bool markDirty);
    void tickFrame();
    void startCameraCapture();
    void stopCameraCapture();
    void reportStatus(const QString &msg, bool isError = false);

    Paths m_paths;
    FilePicker *m_picker = nullptr;
    GpuRenderer m_renderer;
    EffectDocument m_doc;
    QString m_cachedSnapKamGlsl;
    QList<EffectDocument> m_undoStack;
    QList<EffectDocument> m_redoStack;
    int m_selectedLayerIndex = 0;

    bool m_playing = true;
    double m_speed = 1.0;
    double m_strength = 0.85;
    int m_whereMode = 0;
    int m_backdropMode = 0; // 0 Portrait, 1 Grid, 2 Dark, 3 Custom Image, 4 Live Camera
    float m_seed = 1.0f;
    unsigned m_randomCounter = 104729;

    QImage m_customBackdrop;
    QImage m_cameraFrame;
    QImage m_frame;
    QVariantList m_cameras;
    int m_selectedCameraIndex = 0;
    QCamera *m_camera = nullptr;
    QMediaCaptureSession *m_captureSession = nullptr;
    QVideoSink *m_videoSink = nullptr;

    QTimer m_renderTimer;
    QElapsedTimer m_clock;
    qint64 m_lastTickNs = 0;
    double m_simTime = 0.0;
    int m_framesInWindow = 0;
    qint64 m_fpsWindowStartMs = 0;
    int m_fps = 60;

    QFileSystemWatcher m_snapkamWatcher;
    QVariantList m_snapkamEffects;

    QString m_shaderError;
    QString m_statusMessage;
    bool m_statusIsError = false;
    bool m_dirty = false;
};
