#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

struct PaletteInfo {
    QString id;
    QString name;
    float a[3];
    float b[3];
    float c[3];
    float d[3];
    QStringList previewStops;
};

struct LensWarpSpec {
    int mirrorWedges = 0;     // 0 = off, 2..12 = radial kaleidoscope wedges
    double swirl = 0.0;       // -3..3
    double ripple = 0.0;      // 0..1
    double fisheye = 0.0;     // -0.8..0.8
    int pixelate = 0;         // 0 = off, 16..160 blocks across
    double tapeTear = 0.0;    // 0..1 VHS horizontal slice tear
    double zoom = 1.0;        // 0.5..2.5
    double spinSpeed = 0.0;   // -1.5..1.5
};

struct LayerSpec {
    QString id;
    QString name;
    QString kind = QStringLiteral("aurora_fbm");
    bool enabled = true;
    QString blendMode = QStringLiteral("normal");
    double opacity = 1.0;
    QString paletteId = QStringLiteral("cyberpunk");
    bool invertPalette = false;
    double colorCycles = 2.0;
    double scale = 2.5;
    double speed = 1.0;
    double detail = 4.0;
    double glow = 1.2;
    double sharpness = 1.0;
    double warp = 0.6;
};

struct PolishSpec {
    double rgbSplit = 0.15;
    double bloom = 0.25;
    double vignette = 0.25;
    double scanlines = 0.0;
    double grain = 0.03;
    double contrast = 1.05;
    double saturation = 1.1;
    double hueTurn = 0.0;
};

struct EffectDocument {
    QString id;
    QString title = QStringLiteral("Cosmic Aurora");
    QString category = QStringLiteral("Camera");
    QString summary;
    LensWarpSpec warp;
    QList<LayerSpec> layers;
    PolishSpec polish;
    bool customCodeMode = false;
    QString customCode;
};

enum class ShaderFormat {
    SnapKam = 0,
    StandaloneGLES3 = 1,
    Shadertoy = 2
};

class ShaderBuilder {
public:
    static QList<PaletteInfo> palettes();
    static PaletteInfo paletteById(const QString &id);
    static QVariantList palettesVariant();
    static QVariantList layerKindsVariant();
    static QVariantList blendModesVariant();

    static QList<EffectDocument> builtinPresets();
    static LayerSpec defaultLayer(const QString &kind, const QString &name = {});
    static EffectDocument randomDocument(unsigned seed);
    static EffectDocument mutatedDocument(const EffectDocument &source, unsigned seed);

    static QString generate(const EffectDocument &doc, ShaderFormat format = ShaderFormat::SnapKam, bool embedRecipe = true);
    static QString slugify(const QString &title);
    static QString extractName(const QString &glslSource, const QString &fallback);

    static QJsonObject toJson(const EffectDocument &doc);
    static EffectDocument fromJson(const QJsonObject &obj);
    static bool tryLoadFromGlsl(const QString &glslSource, const QString &fallbackTitle, EffectDocument &outDoc);
};
