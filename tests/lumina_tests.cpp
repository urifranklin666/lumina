#include <QDir>
#include <QFile>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "cli.h"
#include "filepicker.h"
#include "gpurenderer.h"
#include "previewitem.h"
#include "shaderbuilder.h"
#include "theme.h"
#include "translator.h"

namespace {

class FakeFilePicker : public FilePicker {
public:
    QString nextPath;
    QString nextError;

    void openFile(const QString &, const QString &, Callback done) override {
        done(nextPath, nextError);
    }
    void saveFile(const QString &, const QString &, const QString &, Callback done) override {
        done(nextPath, nextError);
    }
};

} // namespace

class LuminaTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        QQuickStyle::setStyle(QStringLiteral("Material"));
        qmlRegisterType<PreviewItem>("Lumina", 1, 0, "PreviewItem");
    }

    void allBuiltinPresetsCompileOnGpu() {
        GpuRenderer gpu;
        QString err;
        QVERIFY2(gpu.initialize(err), qPrintable(err));

        const auto presets = ShaderBuilder::builtinPresets();
        QVERIFY(presets.size() >= 10);
        for (const EffectDocument &doc : presets) {
            const QString glsl = ShaderBuilder::generate(doc, ShaderFormat::SnapKam, true);
            QVERIFY2(glsl.startsWith(QStringLiteral("// name: ")), qPrintable(doc.id));
            QVERIFY2(gpu.validateEffect(glsl, err), qPrintable(doc.id + ": " + err));
        }
    }

    void everyLayerKindAndBlendModeCompilesOnGpu() {
        GpuRenderer gpu;
        QString err;
        QVERIFY2(gpu.initialize(err), qPrintable(err));

        const QVariantList kinds = ShaderBuilder::layerKindsVariant();
        const QVariantList blends = ShaderBuilder::blendModesVariant();
        const auto pals = ShaderBuilder::palettes();

        for (int i = 0; i < kinds.size(); ++i) {
            const QString kind = kinds.at(i).toMap().value(QStringLiteral("id")).toString();
            const QString blend = blends.at(i % blends.size()).toMap().value(QStringLiteral("id")).toString();
            const QString palId = pals.at(i % pals.size()).id;

            EffectDocument doc = ShaderBuilder::builtinPresets().first();
            doc.warp.mirrorWedges = (i % 2 == 0) ? 6 : 0;
            doc.warp.swirl = 0.7;
            doc.warp.ripple = 0.25;
            doc.warp.fisheye = 0.2;
            doc.warp.pixelate = (i % 3 == 0) ? 64 : 0;
            doc.warp.tapeTear = 0.2;
            LayerSpec layer = ShaderBuilder::defaultLayer(kind, QStringLiteral("Test"));
            layer.blendMode = blend;
            layer.paletteId = palId;
            layer.invertPalette = (i % 2 == 1);
            doc.layers = {ShaderBuilder::defaultLayer(QStringLiteral("camera"), QStringLiteral("Cam")), layer};

            const QString glsl = ShaderBuilder::generate(doc, ShaderFormat::SnapKam, true);
            QVERIFY2(gpu.validateEffect(glsl, err), qPrintable(kind + "/" + blend + ": " + err));
        }
    }

    void randomAndMutatedShadersCompileUnderCommaLocale() {
        const QLocale prevLocale;
        QLocale::setDefault(QLocale(QStringLiteral("da_DK")));

        GpuRenderer gpu;
        QString err;
        QVERIFY2(gpu.initialize(err), qPrintable(err));

        for (unsigned s = 1; s <= 15; ++s) {
            const EffectDocument rnd = ShaderBuilder::randomDocument(s * 7919u);
            const QString glsl = ShaderBuilder::generate(rnd, ShaderFormat::SnapKam, true);
            QVERIFY2(gpu.validateEffect(glsl, err), qPrintable(err));

            const EffectDocument mut = ShaderBuilder::mutatedDocument(rnd, s * 131u);
            const QString mutGlsl = ShaderBuilder::generate(mut, ShaderFormat::SnapKam, true);
            QVERIFY2(gpu.validateEffect(mutGlsl, err), qPrintable(err));
        }

        QLocale::setDefault(prevLocale);
    }

    void snapkamSaveReloadAndFeedbackRenderWork() {
        QTemporaryDir dir;
        FakeFilePicker picker;
        Backend::Paths paths{dir.filePath(QStringLiteral("snapkam-effects")), dir.filePath(QStringLiteral("exports"))};
        Backend backend(paths, &picker, false);

        backend.setTitle(QStringLiteral("Neon Test Wave"));
        backend.setWarpField(QStringLiteral("mirrorWedges"), 8);
        backend.addLayer(QStringLiteral("aurora_fbm"));
        QVERIFY(backend.dirty());
        QVERIFY(backend.canUndo());

        QVERIFY(backend.saveToSnapKam());
        QVERIFY(!backend.dirty());
        QCOMPARE(backend.snapkamEffects().size(), 1);

        const QString savedPath = dir.filePath(QStringLiteral("snapkam-effects/neon-test-wave.glsl"));
        QVERIFY(QFileInfo::exists(savedPath));

        // Load another preset, then reload our saved SnapKam .glsl and verify visual layers round-trip.
        backend.loadPreset(QStringLiteral("synthwave-1984"));
        QCOMPARE(backend.warp().value(QStringLiteral("mirrorWedges")).toInt(), 0);

        QVERIFY(backend.loadGlslFile(savedPath));
        QVERIFY(!backend.customCodeMode());
        QCOMPARE(backend.title(), QStringLiteral("Neon Test Wave"));
        QCOMPARE(backend.warp().value(QStringLiteral("mirrorWedges")).toInt(), 8);

        // Render two frames (testing `prev(uv)` feedback + person mask) and verify non-null image.
        backend.setWhereMode(1);
        backend.renderOnce();
        backend.renderOnce();
        QVERIFY(!backend.frame().isNull());
        QVERIFY(backend.shaderError().isEmpty());

        // Also verify hand-written SnapKam shader without `// lumina:` loads in customCodeMode.
        const QString handPath = dir.filePath(QStringLiteral("handwritten.glsl"));
        QString writeErr;
        const QByteArray handSrc = "// name: Hand Swap\nvec3 effect(vec2 uv) {\n    return hueShift(pic(uv), uAmount * 0.5);\n}\n";
        QVERIFY(Backend::writeTextAtomically(handPath, handSrc, writeErr));
        QVERIFY(backend.loadGlslFile(handPath));
        QVERIFY(backend.customCodeMode());
        QCOMPARE(backend.title(), QStringLiteral("Hand Swap"));
        backend.renderOnce();
        QVERIFY(backend.shaderError().isEmpty());
    }

    void portalExportAndUndoRedoWork() {
        QTemporaryDir dir;
        FakeFilePicker picker;
        Backend::Paths paths{dir.filePath(QStringLiteral("snapkam")), dir.filePath(QStringLiteral("out"))};
        Backend backend(paths, &picker, false);

        const QString initialTitle = backend.title();
        backend.setTitle(QStringLiteral("Edited Title"));
        QCOMPARE(backend.title(), QStringLiteral("Edited Title"));
        backend.undo();
        QCOMPARE(backend.title(), initialTitle);
        backend.redo();
        QCOMPARE(backend.title(), QStringLiteral("Edited Title"));

        picker.nextPath = dir.filePath(QStringLiteral("out/standalone-test.glsl"));
        backend.exportGlslDialog(1);
        QVERIFY(QFileInfo::exists(picker.nextPath));
        QFile exported(picker.nextPath);
        QVERIFY(exported.open(QIODevice::ReadOnly));
        const QString content = QString::fromUtf8(exported.readAll());
        QVERIFY(content.startsWith(QStringLiteral("#version 300 es")));

        picker.nextPath = dir.filePath(QStringLiteral("out/snap.png"));
        backend.saveSnapshotDialog();
        QVERIFY(QFileInfo::exists(picker.nextPath));
        QImage snap(picker.nextPath);
        QCOMPARE(snap.size(), QSize(1920, 1080));
    }

    void cliCommandsProduceValidOutput() {
        QTemporaryDir dir;
        const QString snapDir = dir.filePath(QStringLiteral("snapkam"));
        const QString exportedGlsl = dir.filePath(QStringLiteral("exported.glsl"));
        const QString renderedPng = dir.filePath(QStringLiteral("preview.png"));

        QCOMPARE(Cli::run({QStringLiteral("lumina"), QStringLiteral("presets"), QStringLiteral("--json")}), 0);
        QCOMPARE(Cli::run({QStringLiteral("lumina"), QStringLiteral("export"), QStringLiteral("cosmic-aurora"),
                           QStringLiteral("-o"), exportedGlsl, QStringLiteral("--json")}), 0);
        QVERIFY(QFileInfo::exists(exportedGlsl));
        QCOMPARE(Cli::run({QStringLiteral("lumina"), QStringLiteral("check"), exportedGlsl, QStringLiteral("--json")}), 0);
        QCOMPARE(Cli::run({QStringLiteral("lumina"), QStringLiteral("install-snapkam"), exportedGlsl,
                           QStringLiteral("--name"), QStringLiteral("CLI Aurora"), QStringLiteral("--json")}, snapDir), 0);
        QVERIFY(QFileInfo::exists(QDir(snapDir).filePath(QStringLiteral("cli-aurora.glsl"))));
        QCOMPARE(Cli::run({QStringLiteral("lumina"), QStringLiteral("render"), QStringLiteral("cyber-prism-trails"),
                           QStringLiteral("-o"), renderedPng, QStringLiteral("--size"), QStringLiteral("640x360"), QStringLiteral("--json")}), 0);
        QVERIFY(!QImage(renderedPng).isNull());
    }

    void qmlWindowLoadsAndRendersOffscreen() {
        QTemporaryDir dir;
        FakeFilePicker picker;
        Backend::Paths paths{dir.filePath(QStringLiteral("snapkam")), dir.filePath(QStringLiteral("out"))};
        Theme theme(dir.path());
        Translator translator(dir.filePath(QStringLiteral("language")));
        Backend backend(paths, &picker, false);
        backend.renderOnce();

        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty(QStringLiteral("translator"), &translator);
        engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
        engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
        engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
        QVERIFY(!engine.rootObjects().isEmpty());

        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window != nullptr);
        QTest::qWait(80);
        const QImage grabbed = window->grabWindow();
        QVERIFY(!grabbed.isNull());
        QVERIFY(grabbed.width() >= 940);
    }

    void themeAndTranslatorBehaveProperly() {
        QTemporaryDir dir;
        Theme fallback(dir.path());
        QCOMPARE(fallback.accent(), QStringLiteral("#FFD60A"));
        QCOMPARE(fallback.accentForeground(), QStringLiteral("black"));

        QDir(dir.path()).mkpath(QStringLiteral("theme"));
        QFile colors(dir.filePath(QStringLiteral("theme/colors.toml")));
        QVERIFY(colors.open(QIODevice::WriteOnly));
        colors.write("accent = \"#112233\"\n");
        colors.close();
        Theme custom(dir.path());
        QCOMPARE(custom.accent(), QStringLiteral("#112233"));
        QCOMPARE(custom.accentForeground(), QStringLiteral("white"));

        QFile lang(dir.filePath(QStringLiteral("language")));
        QVERIFY(lang.open(QIODevice::WriteOnly));
        lang.write("da\n");
        lang.close();
        Translator trDa(dir.filePath(QStringLiteral("language")), QStringLiteral(":/i18n"));
        QCOMPARE(trDa.language(), QStringLiteral("da"));
        QCOMPARE(trDa.translate("Main", "Save to SnapKam"), QStringLiteral("Gem i SnapKam"));
    }
};

QTEST_MAIN(LuminaTests)
#include "lumina_tests.moc"
