#include "shaderbuilder.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <random>

namespace {

QString f4(double v) {
    if (!std::isfinite(v))
        v = 0.0;
    return QString::number(v, 'f', 4);
}

int blendIndex(const QString &mode) {
    if (mode == QLatin1String("add")) return 1;
    if (mode == QLatin1String("screen")) return 2;
    if (mode == QLatin1String("multiply")) return 3;
    if (mode == QLatin1String("overlay")) return 4;
    if (mode == QLatin1String("difference")) return 5;
    if (mode == QLatin1String("lighten")) return 6;
    return 0;
}

const char *commonLumHelpers = R"(vec3 lum_palette(float t, vec3 a, vec3 b, vec3 c, vec3 d) {
    return a + b * cos(6.2831853 * (c * t + d));
}

mat2 lum_rot(float a) {
    float s = sin(a), c = cos(a);
    return mat2(c, -s, s, c);
}

float lum_fbm(vec2 p, int octaves) {
    float v = 0.0, amp = 0.5;
    for (int i = 0; i < 6; ++i) {
        if (i >= octaves) break;
        v += amp * noise(p);
        p = lum_rot(0.55) * p * 2.02 + vec2(17.1, 31.7);
        amp *= 0.52;
    }
    return v;
}

vec3 lum_voronoi(vec2 p, float t) {
    vec2 n = floor(p), f = fract(p);
    float d1 = 8.0, d2 = 8.0;
    vec2 cellId = vec2(0.0);
    for (int j = -1; j <= 1; ++j) {
        for (int i = -1; i <= 1; ++i) {
            vec2 g = vec2(float(i), float(j));
            vec2 id = n + g;
            vec2 o = vec2(hash(id), hash(id + vec2(19.3, 47.7)));
            o = 0.5 + 0.42 * sin(t * 0.9 + 6.2831853 * o);
            vec2 r = g + o - f;
            float d = dot(r, r);
            if (d < d1) {
                d2 = d1;
                d1 = d;
                cellId = id;
            } else if (d < d2) {
                d2 = d;
            }
        }
    }
    float s1 = sqrt(d1), s2 = sqrt(d2);
    return vec3(s1, s2 - s1, hash(cellId));
}

vec3 lum_samplePic(vec2 uv, float splitAmt) {
    if (splitAmt <= 0.0005) return pic(uv);
    vec2 dir = (uv - 0.5) * splitAmt;
    return vec3(pic(uv + dir).r, pic(uv).g, pic(uv - dir).b);
}

vec3 lum_blend(vec3 base, vec3 top, float alpha, int mode) {
    vec3 res = top;
    if (mode == 1) res = base + top;
    else if (mode == 2) res = 1.0 - (1.0 - base) * (1.0 - clamp(top, 0.0, 1.0));
    else if (mode == 3) res = base * top;
    else if (mode == 4) res = mix(2.0 * base * top, 1.0 - 2.0 * (1.0 - base) * (1.0 - top), step(0.5, base));
    else if (mode == 5) res = abs(base - top);
    else if (mode == 6) res = max(base, top);
    return mix(base, clamp(res, 0.0, 1.5), clamp(alpha, 0.0, 1.0));
}
)";

QString generateLayerBlock(const LayerSpec &layer, int index, double rgbSplit) {
    const PaletteInfo pal = ShaderBuilder::paletteById(layer.paletteId);
    const bool useCameraColors = (layer.paletteId == QLatin1String("camera"));
    const int octaves = std::clamp(int(std::lround(layer.detail)), 1, 6);
    const int mode = blendIndex(layer.blendMode);

    QString patternCode;
    if (layer.kind == QLatin1String("camera")) {
        patternCode = QStringLiteral(R"(
        vec2 flow = (vec2(noise(lp * 2.5 + vec2(lt * 0.4, uSeed)), noise(lp * 2.5 - vec2(lt * 0.35, uSeed))) - 0.5) * %1 * 0.08 * amt;
        vec3 cam = lum_samplePic(wuv + flow, rgbOff);
        if (%2 > 1.35) {
            float steps = mix(18.0, 3.0, clamp((%2 - 1.35) / 1.65, 0.0, 1.0));
            cam = floor(cam * steps + 0.5) / steps;
        }
        val = luma(cam);
        directRgb = cam;
        hasDirectRgb = %3;
)")
            .arg(f4(layer.warp), f4(layer.sharpness), useCameraColors ? QStringLiteral("true") : QStringLiteral("false"));
    } else if (layer.kind == QLatin1String("trails")) {
        patternCode = QStringLiteral(R"(
        vec3 nowCol = lum_samplePic(wuv, rgbOff);
        vec2 c = wuv - 0.5;
        float drift = (0.010 + 0.024 * %1) * amt;
        float turn = 0.025 * %2 * sin(lt * 0.5 + uSeed) * amt;
        vec2 backUv = 0.5 + lum_rot(turn) * c * (1.0 - drift) + vec2(sin(lt * 0.7 + uSeed), cos(lt * 0.9)) * 0.003 * %3;
        vec3 ghost = hueShift(prev(backUv), (0.025 + 0.06 * %4 * 0.25) * amt);
        float keep = clamp(mix(0.55, 0.94, clamp(%5 / 2.5, 0.0, 1.0)) * amt, 0.0, 0.96);
        directRgb = max(nowCol, ghost * keep * %5 * 0.72);
        val = luma(directRgb);
        hasDirectRgb = %6;
)")
            .arg(f4(layer.scale * 0.35), f4(layer.warp), f4(layer.warp), f4(layer.colorCycles), f4(layer.glow),
                 useCameraColors ? QStringLiteral("true") : QStringLiteral("false"));
    } else if (layer.kind == QLatin1String("edge_aura")) {
        patternCode = QStringLiteral(R"(
        vec2 px = (1.2 + %1 * 0.5) / max(uResolution, vec2(1.0));
        float la = luma(pic(wuv - vec2(px.x, 0.0))), lb = luma(pic(wuv + vec2(px.x, 0.0)));
        float lc = luma(pic(wuv - vec2(0.0, px.y))), ld = luma(pic(wuv + vec2(0.0, px.y)));
        float edge = smoothstep(0.04, 0.32 / max(%2, 0.25), length(vec2(lb - la, ld - lc)) * 3.2);
        vec2 expandUv = 0.5 + (wuv - 0.5) * (1.0 - (0.012 + 0.018 * %3) * amt);
        vec3 echoGlow = max(prev(expandUv) - pic(expandUv), vec3(0.0)) * clamp(0.88 * amt, 0.0, 0.94);
        val = clamp(edge * 1.15 + luma(echoGlow) * 1.35, 0.0, 1.5);
        extraAdd = hueShift(echoGlow, 0.04);
)")
            .arg(f4(layer.scale * 0.4), f4(layer.sharpness), f4(layer.warp));
    } else if (layer.kind == QLatin1String("liquid_chrome")) {
        patternCode = QStringLiteral(R"(
        vec2 flow = vec2(noise(wuv * %1 + vec2(lt * 0.4, uSeed)), noise(wuv * %1 + vec2(uSeed + 7.1, -lt * 0.4))) - 0.5;
        flow += (vec2(noise(wuv * (%1 * 2.7) - lt * 0.5), noise(wuv * (%1 * 2.7) + lt * 0.5 + 3.1)) - 0.5) * 0.42;
        vec2 cuv = wuv + flow * (0.04 + 0.06 * %2) * amt;
        vec3 basePic = lum_samplePic(cuv, rgbOff);
        float lum = luma(basePic);
        vec2 stepPx = 2.0 / max(uResolution, vec2(1.0));
        float slope = luma(pic(cuv + vec2(stepPx.x, 0.0))) - luma(pic(cuv - vec2(0.0, stepPx.y)));
        val = lum + slope * (1.8 * %3);
        extraAdd = vec3(pow(max(0.0, 1.0 - abs(slope) * 12.0), 10.0) * 0.28 * lum);
)")
            .arg(f4(layer.scale), f4(layer.warp), f4(layer.sharpness));
    } else if (layer.kind == QLatin1String("voronoi_glass")) {
        patternCode = QStringLiteral(R"(
        vec3 v = lum_voronoi(lp * %1, lt + uSeed);
        float border = 1.0 - smoothstep(0.0, 0.14 / max(%2, 0.25), v.y);
        vec2 cellShift = (vec2(v.z, fract(v.z * 7.13)) - 0.5) * 0.045 * %3 * amt;
        vec3 refracted = lum_samplePic(wuv + cellShift, rgbOff);
        val = clamp(v.z * 0.65 + border * 0.9, 0.0, 1.4);
        if (%4) {
            directRgb = refracted * (1.0 - border * 0.55) + hueShift(vec3(0.9, 0.5, 1.0), v.z + lt * 0.08) * border * %5 * 0.65;
            hasDirectRgb = true;
        } else {
            extraAdd = refracted * 0.22;
        }
)")
            .arg(f4(layer.scale), f4(layer.sharpness), f4(layer.warp),
                 useCameraColors ? QStringLiteral("true") : QStringLiteral("false"), f4(layer.glow));
    } else if (layer.kind == QLatin1String("plasma")) {
        patternCode = QStringLiteral(R"(
        vec2 pp = lp * %1;
        float v1 = sin(pp.x * 3.0 + lt + uSeed);
        float v2 = sin(pp.y * 3.0 - lt * 1.15);
        float v3 = sin((pp.x + pp.y) * 2.4 + lt * 0.8);
        vec2 rc = pp + 0.45 * vec2(sin(lt * 0.5), cos(lt * 0.35));
        float v4 = sin(sqrt(dot(rc, rc) * 28.0 + 1.0) - lt * 1.4);
        val = pow(clamp((v1 + v2 + v3 + v4) * 0.125 + 0.5, 0.0, 1.0), %2);
)")
            .arg(f4(layer.scale), f4(std::max(0.2, layer.sharpness)));
    } else if (layer.kind == QLatin1String("gyroid_3d")) {
        patternCode = QStringLiteral(R"(
        vec3 ro = vec3(0.0, 0.0, -2.4);
        vec3 rd = normalize(vec3(lp, 1.25));
        mat2 rx = lum_rot(lt * 0.22 + uSeed * 0.1);
        mat2 ry = lum_rot(lt * 0.31);
        ro.yz = rx * ro.yz; rd.yz = rx * rd.yz;
        ro.xz = ry * ro.xz; rd.xz = ry * rd.xz;
        float td = 0.0;
        for (int i = 0; i < 36; ++i) {
            vec3 p3 = (ro + rd * td) * %1;
            float d = (abs(dot(sin(p3), cos(p3.zxy)) - 0.35) / max(%1, 0.2) - 0.02) * 0.55;
            td += d;
            if (d < 0.0025 || td > 6.0) break;
        }
        val = pow(smoothstep(6.0, 0.4, td) * (1.25 / (1.0 + td * 0.45)), %2);
)")
            .arg(f4(std::max(0.4, layer.scale)), f4(std::max(0.25, layer.sharpness)));
    } else if (layer.kind == QLatin1String("torus_3d")) {
        patternCode = QStringLiteral(R"(
        vec3 ro = vec3(0.0, 0.0, -2.9);
        vec3 rd = normalize(vec3(lp, 1.35));
        mat2 rx = lum_rot(lt * 0.45 + uSeed * 0.15);
        mat2 ry = lum_rot(lt * 0.62);
        ro.yz = rx * ro.yz; rd.yz = rx * rd.yz;
        ro.xz = ry * ro.xz; rd.xz = ry * rd.xz;
        float td = 0.0, closest = 99.0;
        float majorR = 0.95 + 0.12 * sin(lt * 1.3);
        float minorR = clamp(0.14 + 0.06 * %1, 0.08, 0.48);
        for (int i = 0; i < 40; ++i) {
            vec3 p3 = ro + rd * td;
            vec2 q = vec2(length(p3.xz) - majorR, p3.y);
            float d = length(q) - minorR;
            closest = min(closest, max(d, 0.0));
            td += d * 0.75;
            if (d < 0.003 || td > 7.5) break;
        }
        float surface = smoothstep(7.5, 0.3, td);
        float halo = 0.035 / (closest + 0.025);
        val = clamp(surface * 0.8 + halo * 0.45 * %2, 0.0, 1.6);
)")
            .arg(f4(layer.scale * 0.4), f4(layer.sharpness));
    } else if (layer.kind == QLatin1String("synthwave")) {
        patternCode = QStringLiteral(R"(
        float horizon = -0.04;
        float sunDist = length(lp - vec2(0.0, 0.22));
        float sun = smoothstep(0.36, 0.34, sunDist);
        if (lp.y < 0.22 && sun > 0.0) {
            float blinds = sin((lp.y - 0.22) * 85.0);
            if (blinds > 0.25) sun = 0.0;
        }
        float grid = 0.0;
        if (lp.y < horizon) {
            float depth = 1.0 / (abs(lp.y - horizon) + 0.004);
            vec2 guv = vec2(lp.x * depth * 0.45 * %1, depth * 0.55 + lt * 2.2);
            vec2 cell = abs(fract(guv - 0.5) - 0.5);
            float thick = clamp(0.035 * (1.0 + depth * 0.035) / max(%2, 0.35), 0.012, 0.14);
            float gx = smoothstep(thick, 0.0, cell.x);
            float gy = smoothstep(thick, 0.0, cell.y);
            grid = max(gx, gy) * smoothstep(0.0, 3.5, depth) * smoothstep(26.0, 3.0, depth);
        }
        val = sun * 1.15 + grid * 1.35;
)")
            .arg(f4(layer.scale * 0.4), f4(layer.sharpness));
    } else if (layer.kind == QLatin1String("caustics")) {
        patternCode = QStringLiteral(R"(
        vec2 cp = lp * %1;
        for (int i = 1; i < 4; ++i) {
            float fi = float(i);
            cp = vec2(
                cp.x + 0.62 / fi * sin(fi * cp.y + lt + 0.3 * fi + uSeed) + 1.0,
                cp.y + 0.62 / fi * cos(fi * cp.x + lt + 0.3 * fi) - 1.4
            );
        }
        val = pow(abs(sin(cp.x + cp.y + lt * 0.7)), %2) * 1.25;
)")
            .arg(f4(layer.scale), f4(std::max(0.25, layer.sharpness)));
    } else if (layer.kind == QLatin1String("star_tunnel")) {
        patternCode = QStringLiteral(R"(
        float acc = 0.0;
        for (int si = 1; si <= 4; ++si) {
            float fi = float(si);
            float z = fract(lt * 0.28 + fi * 0.25);
            float sc = mix(0.35, 7.5 * %1 * 0.4, z);
            vec2 sg = lp * sc;
            vec2 sid = floor(sg);
            vec2 scell = fract(sg) - 0.5;
            float h = hash(sid + vec2(fi * 17.3 + uSeed, fi * 9.1));
            if (h > 0.82) {
                float d = length(scell);
                acc += smoothstep(0.14 / max(%2, 0.3), 0.0, d) * (1.0 - z) * 2.2;
            }
        }
        float rad = length(lp);
        float ang = atan(lp.y, lp.x);
        float spiral = 0.07 / (abs(sin(rad * %1 * 4.0 - ang * %3 - lt * 2.4)) + 0.08);
        val = acc + spiral * smoothstep(1.4, 0.08, rad) * 0.45;
)")
            .arg(f4(layer.scale), f4(layer.sharpness), f4(double(octaves)));
    } else {
        // Default: aurora_fbm
        patternCode = QStringLiteral(R"(
        vec2 fp = lp * %1;
        float n1 = lum_fbm(fp + vec2(lt * 0.24, lt * 0.16 + uSeed * 0.2), %2);
        vec2 warpOff = vec2(n1 - 0.5, lum_fbm(fp + vec2(5.2, 1.3) - lt * 0.14, %2) - 0.5) * %3 * 1.8;
        float n2 = lum_fbm(fp + warpOff + vec2(lt * 0.09, -lt * 0.07), %2);
        val = pow(clamp(n2 * 1.25, 0.0, 1.5), %4);
)")
            .arg(f4(layer.scale), QString::number(octaves), f4(layer.warp), f4(std::max(0.2, layer.sharpness)));
    }

    const QString invertExpr = layer.invertPalette ? QStringLiteral("1.0 - pt") : QStringLiteral("pt");

    return QStringLiteral(R"(
    // Layer %1: %2 (%3)
    {
        float lt = uTime * %4;
        vec2 lp = spaceP;
        if (%5 > 0.005) {
            vec2 dw = vec2(noise(lp * 2.2 + lt * 0.25), noise(lp * 2.2 + vec2(4.7, 2.1) - lt * 0.2)) - 0.5;
            lp += dw * %5 * 0.35 * amt;
        }
        float val = 0.0;
        vec3 directRgb = vec3(0.0);
        vec3 extraAdd = vec3(0.0);
        bool hasDirectRgb = false;
%6
        vec3 layerCol = directRgb;
        if (!hasDirectRgb) {
            float pt = val * %7 + lt * 0.08;
            layerCol = lum_palette(%8, vec3(%9, %10, %11), vec3(%12, %13, %14), vec3(%15, %16, %17), vec3(%18, %19, %20));
            layerCol *= clamp(val * %21, 0.0, 3.0);
        } else {
            layerCol *= %21;
        }
        layerCol += extraAdd;
        float layerAlpha = %22 * (%23 == 0 ? 1.0 : amt);
        canvas = lum_blend(canvas, layerCol, layerAlpha, %24);
    }
)")
        .arg(QString::number(index + 1),
             layer.name.simplified(),
             layer.kind,
             f4(layer.speed),
             f4(layer.warp),
             patternCode,
             f4(layer.colorCycles),
             invertExpr,
             f4(pal.a[0]), f4(pal.a[1]), f4(pal.a[2]),
             f4(pal.b[0]), f4(pal.b[1]), f4(pal.b[2]),
             f4(pal.c[0]), f4(pal.c[1]), f4(pal.c[2]),
             f4(pal.d[0]), f4(pal.d[1]), f4(pal.d[2]))
        .arg(f4(layer.glow),
             f4(layer.opacity),
             QString::number(index),
             QString::number(mode));
    (void)rgbSplit;
}

} // namespace

QList<PaletteInfo> ShaderBuilder::palettes() {
    return {
        {QStringLiteral("camera"), QStringLiteral("Camera Colors"),
         {0.5f, 0.5f, 0.5f}, {0.5f, 0.5f, 0.5f}, {1.0f, 1.0f, 1.0f}, {0.0f, 0.33f, 0.67f},
         {QStringLiteral("#38bdf8"), QStringLiteral("#fbbf24"), QStringLiteral("#f472b6"), QStringLiteral("#34d399")}},
        {QStringLiteral("cyberpunk"), QStringLiteral("Cyberpunk Neon"),
         {0.5f, 0.5f, 0.5f}, {0.5f, 0.5f, 0.5f}, {1.0f, 1.0f, 1.0f}, {0.0f, 0.33f, 0.67f},
         {QStringLiteral("#ff007f"), QStringLiteral("#9d00ff"), QStringLiteral("#00e5ff"), QStringLiteral("#ffbe0b")}},
        {QStringLiteral("synthwave"), QStringLiteral("Synthwave Sunset"),
         {0.5f, 0.5f, 0.5f}, {0.5f, 0.5f, 0.5f}, {2.0f, 1.0f, 0.0f}, {0.5f, 0.2f, 0.25f},
         {QStringLiteral("#240046"), QStringLiteral("#9d4edd"), QStringLiteral("#ff006e"), QStringLiteral("#ffbe0b")}},
        {QStringLiteral("aurora"), QStringLiteral("Cosmic Aurora"),
         {0.5f, 0.5f, 0.5f}, {0.5f, 0.5f, 0.5f}, {1.0f, 1.0f, 0.5f}, {0.8f, 0.9f, 0.3f},
         {QStringLiteral("#051923"), QStringLiteral("#00a896"), QStringLiteral("#02c39a"), QStringLiteral("#9b5de5")}},
        {QStringLiteral("abyss"), QStringLiteral("Deep Abyss"),
         {0.45f, 0.55f, 0.65f}, {0.45f, 0.45f, 0.35f}, {1.0f, 1.0f, 1.0f}, {0.3f, 0.2f, 0.8f},
         {QStringLiteral("#03045e"), QStringLiteral("#0077b6"), QStringLiteral("#00b4d8"), QStringLiteral("#90e0ef")}},
        {QStringLiteral("acid"), QStringLiteral("Acid Matrix"),
         {0.5f, 0.65f, 0.25f}, {0.5f, 0.35f, 0.25f}, {2.0f, 1.0f, 1.0f}, {0.0f, 0.25f, 0.25f},
         {QStringLiteral("#081c15"), QStringLiteral("#39ff14"), QStringLiteral("#ccff00"), QStringLiteral("#52b788")}},
        {QStringLiteral("magma"), QStringLiteral("Molten Core"),
         {0.5f, 0.38f, 0.28f}, {0.5f, 0.38f, 0.28f}, {1.5f, 1.0f, 1.0f}, {0.0f, 0.1f, 0.2f},
         {QStringLiteral("#1a0500"), QStringLiteral("#ff3300"), QStringLiteral("#ff8800"), QStringLiteral("#ffee55")}},
        {QStringLiteral("opal"), QStringLiteral("Opal Hologram"),
         {0.78f, 0.78f, 0.82f}, {0.22f, 0.22f, 0.22f}, {1.0f, 1.0f, 1.0f}, {0.0f, 0.33f, 0.67f},
         {QStringLiteral("#e0f7fa"), QStringLiteral("#fce4ec"), QStringLiteral("#ede7f6"), QStringLiteral("#e8eaf6")}},
        {QStringLiteral("vaporwave"), QStringLiteral("Vaporwave Dream"),
         {0.62f, 0.6f, 0.72f}, {0.38f, 0.38f, 0.28f}, {1.0f, 1.0f, 1.0f}, {0.2f, 0.5f, 0.7f},
         {QStringLiteral("#b388ff"), QStringLiteral("#80d8ff"), QStringLiteral("#ff80ab"), QStringLiteral("#ffd180")}},
        {QStringLiteral("golden"), QStringLiteral("Golden Hour"),
         {0.68f, 0.5f, 0.32f}, {0.38f, 0.3f, 0.2f}, {1.0f, 1.0f, 0.5f}, {0.0f, 0.15f, 0.2f},
         {QStringLiteral("#2b1700"), QStringLiteral("#d4af37"), QStringLiteral("#ffda79"), QStringLiteral("#ff9f43")}},
        {QStringLiteral("infrared"), QStringLiteral("Infrared Thermal"),
         {0.5f, 0.5f, 0.5f}, {0.5f, 0.5f, 0.5f}, {2.0f, 1.0f, 0.5f}, {0.8f, 0.9f, 0.3f},
         {QStringLiteral("#000055"), QStringLiteral("#7f00ff"), QStringLiteral("#ff0040"), QStringLiteral("#ffee00")}},
        {QStringLiteral("monochrome"), QStringLiteral("Obsidian Silver"),
         {0.5f, 0.5f, 0.5f}, {0.5f, 0.5f, 0.5f}, {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f},
         {QStringLiteral("#09090b"), QStringLiteral("#52525b"), QStringLiteral("#a1a1aa"), QStringLiteral("#fafafa")}}
    };
}

PaletteInfo ShaderBuilder::paletteById(const QString &id) {
    const auto all = palettes();
    for (const auto &p : all) {
        if (p.id == id)
            return p;
    }
    return all.at(1);
}

QVariantList ShaderBuilder::palettesVariant() {
    QVariantList out;
    for (const auto &p : palettes()) {
        QVariantMap m;
        m.insert(QStringLiteral("id"), p.id);
        m.insert(QStringLiteral("name"), p.name);
        m.insert(QStringLiteral("stops"), p.previewStops);
        out.append(m);
    }
    return out;
}

QVariantList ShaderBuilder::layerKindsVariant() {
    struct Entry { const char *id; const char *name; const char *role; const char *hint; };
    static const Entry entries[] = {
        {"camera", "Camera Picture", "Webcam FX", "Warps, posterizes, or color-maps your live camera"},
        {"trails", "Prism Trails", "Webcam FX", "Leaves drifting rainbow ghost echoes when you move"},
        {"edge_aura", "Neon Edge Aura", "Webcam FX", "Traces your outline & hands with glowing neon"},
        {"liquid_chrome", "Liquid Chrome", "Webcam FX", "Melts your webcam into iridescent liquid metal"},
        {"voronoi_glass", "Stained Crystal", "Webcam FX", "Refracts your webcam through Voronoi stained glass"},
        {"aurora_fbm", "Aurora Clouds", "Overlay / BG", "Silky cosmic ribbons (blend over cam or use On: Background)"},
        {"plasma", "Electric Plasma", "Overlay / BG", "Harmonic wave interference (great as Screen/Overlay or BG)"},
        {"gyroid_3d", "3D Quantum Gyroid", "Overlay / BG", "Raymarched 3D organic labyrinth"},
        {"torus_3d", "3D Neon Portal", "Overlay / BG", "Raymarched 3D glowing ring behind or around you"},
        {"synthwave", "Synthwave Grid", "Overlay / BG", "80s perspective grid & retro sun virtual background"},
        {"caustics", "Ocean Caustics", "Overlay / BG", "Bathes you or your background in underwater light beams"},
        {"star_tunnel", "Hyperspace Warp", "Overlay / BG", "Flying 3D starfield & spiral vortex"},
    };
    QVariantList out;
    for (const auto &e : entries) {
        QVariantMap m;
        m.insert(QStringLiteral("id"), QString::fromLatin1(e.id));
        m.insert(QStringLiteral("name"), QString::fromLatin1(e.name));
        m.insert(QStringLiteral("role"), QString::fromLatin1(e.role));
        m.insert(QStringLiteral("hint"), QString::fromLatin1(e.hint));
        out.append(m);
    }
    return out;
}

QVariantList ShaderBuilder::blendModesVariant() {
    struct Entry { const char *id; const char *name; };
    static const Entry modes[] = {
        {"normal", "Mix"},
        {"add", "Add (Glow)"},
        {"screen", "Screen"},
        {"overlay", "Overlay"},
        {"multiply", "Multiply"},
        {"difference", "Difference"},
        {"lighten", "Lighten"},
    };
    QVariantList out;
    for (const auto &m : modes) {
        QVariantMap map;
        map.insert(QStringLiteral("id"), QString::fromLatin1(m.id));
        map.insert(QStringLiteral("name"), QString::fromLatin1(m.name));
        out.append(map);
    }
    return out;
}

LayerSpec ShaderBuilder::defaultLayer(const QString &kind, const QString &name) {
    LayerSpec l;
    l.id = QStringLiteral("layer_%1").arg(qHash(kind + name) % 100000u);
    l.kind = kind;
    l.name = name.isEmpty() ? QStringLiteral("New Layer") : name;
    if (kind == QLatin1String("camera") || kind == QLatin1String("trails")) {
        l.paletteId = QStringLiteral("camera");
        l.glow = 1.0;
    } else if (kind == QLatin1String("edge_aura")) {
        l.paletteId = QStringLiteral("cyberpunk");
        l.blendMode = QStringLiteral("add");
        l.glow = 1.6;
    } else if (kind == QLatin1String("liquid_chrome")) {
        l.paletteId = QStringLiteral("cyberpunk");
        l.scale = 3.0;
        l.glow = 1.15;
    } else if (kind == QLatin1String("voronoi_glass")) {
        l.paletteId = QStringLiteral("camera");
        l.scale = 4.5;
        l.glow = 1.1;
    }
    return l;
}

QList<EffectDocument> ShaderBuilder::builtinPresets() {
    QList<EffectDocument> list;

    // 1. Cyber Prism Trails (Camera + Feedback + Edge Glow)
    {
        EffectDocument d;
        d.id = QStringLiteral("cyber-prism-trails");
        d.title = QStringLiteral("Cyber Prism Trails");
        d.category = QStringLiteral("Camera");
        d.summary = QStringLiteral("Rainbow motion trails with glowing neon outlines.");
        LayerSpec base = defaultLayer(QStringLiteral("trails"), QStringLiteral("Prism Echo"));
        base.glow = 1.0;
        base.warp = 0.85;
        base.colorCycles = 2.5;
        LayerSpec aura = defaultLayer(QStringLiteral("edge_aura"), QStringLiteral("Neon Rim"));
        aura.blendMode = QStringLiteral("add");
        aura.opacity = 0.85;
        aura.paletteId = QStringLiteral("cyberpunk");
        aura.glow = 1.65;
        d.layers = {base, aura};
        d.polish.rgbSplit = 0.24;
        d.polish.bloom = 0.22;
        list.append(d);
    }

    // 2. Liquid Chrome Portrait
    {
        EffectDocument d;
        d.id = QStringLiteral("liquid-chrome-flow");
        d.title = QStringLiteral("Liquid Hologram");
        d.category = QStringLiteral("Camera");
        d.summary = QStringLiteral("Turns light and shadow into flowing iridescent metal.");
        LayerSpec cam = defaultLayer(QStringLiteral("camera"), QStringLiteral("Camera Base"));
        LayerSpec chrome = defaultLayer(QStringLiteral("liquid_chrome"), QStringLiteral("Chrome Bands"));
        chrome.paletteId = QStringLiteral("opal");
        chrome.opacity = 0.82;
        chrome.scale = 3.2;
        chrome.warp = 1.0;
        chrome.colorCycles = 3.0;
        chrome.glow = 1.35;
        d.layers = {cam, chrome};
        d.polish.contrast = 1.15;
        d.polish.bloom = 0.3;
        list.append(d);
    }

    // 3. Kaleidoscope Mandala
    {
        EffectDocument d;
        d.id = QStringLiteral("mirror-mandala");
        d.title = QStringLiteral("Kaleidoscope Wheel");
        d.category = QStringLiteral("Camera");
        d.summary = QStringLiteral("Folds the camera into six spinning crystalline wedges.");
        d.warp.mirrorWedges = 6;
        d.warp.spinSpeed = 0.25;
        d.warp.zoom = 1.1;
        LayerSpec cam = defaultLayer(QStringLiteral("camera"), QStringLiteral("Mirrored Camera"));
        LayerSpec aurora = defaultLayer(QStringLiteral("aurora_fbm"), QStringLiteral("Prism Tint"));
        aurora.blendMode = QStringLiteral("screen");
        aurora.opacity = 0.35;
        aurora.paletteId = QStringLiteral("vaporwave");
        d.layers = {cam, aurora};
        d.polish.rgbSplit = 0.22;
        list.append(d);
    }

    // 4. Stained Crystal Mosaic
    {
        EffectDocument d;
        d.id = QStringLiteral("stained-crystal");
        d.title = QStringLiteral("Stained Crystal");
        d.category = QStringLiteral("Camera");
        d.summary = QStringLiteral("Refracts the camera through living Voronoi glass cells.");
        LayerSpec glass = defaultLayer(QStringLiteral("voronoi_glass"), QStringLiteral("Crystal Cells"));
        glass.paletteId = QStringLiteral("camera");
        glass.scale = 5.5;
        glass.sharpness = 1.3;
        glass.warp = 1.2;
        glass.glow = 1.15;
        d.layers = {glass};
        d.polish.contrast = 1.12;
        d.polish.saturation = 1.2;
        list.append(d);
    }

    // 5. VHS Tape Glitch
    {
        EffectDocument d;
        d.id = QStringLiteral("vhs-tape-glitch");
        d.title = QStringLiteral("VHS Tape Glitch");
        d.category = QStringLiteral("Camera");
        d.summary = QStringLiteral("Analog tape tears, CRT scanlines, and heavy RGB split.");
        d.warp.tapeTear = 0.65;
        d.warp.ripple = 0.15;
        LayerSpec cam = defaultLayer(QStringLiteral("camera"), QStringLiteral("VHS Picture"));
        cam.warp = 0.25;
        d.layers = {cam};
        d.polish.rgbSplit = 0.65;
        d.polish.scanlines = 0.55;
        d.polish.grain = 0.14;
        d.polish.vignette = 0.45;
        d.polish.contrast = 1.18;
        list.append(d);
    }

    // 5b. Thermal Predator Vision (Camera mapped through Infrared palette)
    {
        EffectDocument d;
        d.id = QStringLiteral("thermal-vision");
        d.title = QStringLiteral("Infrared Thermal Cam");
        d.category = QStringLiteral("Camera");
        d.summary = QStringLiteral("Maps live webcam brightness into FLIR thermal heat colors.");
        LayerSpec cam = defaultLayer(QStringLiteral("camera"), QStringLiteral("Thermal Sensor"));
        cam.paletteId = QStringLiteral("infrared");
        cam.colorCycles = 1.15;
        cam.glow = 1.15;
        cam.warp = 0.0;
        LayerSpec edges = defaultLayer(QStringLiteral("edge_aura"), QStringLiteral("Heat Contours"));
        edges.blendMode = QStringLiteral("add");
        edges.opacity = 0.45;
        edges.paletteId = QStringLiteral("golden");
        d.layers = {cam, edges};
        d.polish.scanlines = 0.25;
        d.polish.vignette = 0.35;
        list.append(d);
    }

    // 6. Cosmic Aurora (Generative / Background)
    {
        EffectDocument d;
        d.id = QStringLiteral("cosmic-aurora");
        d.title = QStringLiteral("Cosmic Aurora");
        d.category = QStringLiteral("Generative");
        d.summary = QStringLiteral("Silky northern-light ribbons for SnapKam Background mode.");
        d.warp.swirl = 0.45;
        LayerSpec fbm = defaultLayer(QStringLiteral("aurora_fbm"), QStringLiteral("Aurora Ribbons"));
        fbm.paletteId = QStringLiteral("aurora");
        fbm.scale = 2.8;
        fbm.detail = 5.0;
        fbm.warp = 1.35;
        fbm.glow = 1.45;
        fbm.colorCycles = 2.2;
        d.layers = {fbm};
        d.polish.bloom = 0.4;
        d.polish.vignette = 0.3;
        list.append(d);
    }

    // 7. Synthwave 1984
    {
        EffectDocument d;
        d.id = QStringLiteral("synthwave-1984");
        d.title = QStringLiteral("Synthwave 1984");
        d.category = QStringLiteral("Generative");
        d.summary = QStringLiteral("Glowing 3D perspective horizon grid and retro sunset.");
        LayerSpec grid = defaultLayer(QStringLiteral("synthwave"), QStringLiteral("Horizon Grid"));
        grid.paletteId = QStringLiteral("synthwave");
        grid.scale = 2.6;
        grid.glow = 1.55;
        grid.sharpness = 1.25;
        grid.colorCycles = 1.6;
        d.layers = {grid};
        d.polish.bloom = 0.5;
        d.polish.scanlines = 0.3;
        d.polish.rgbSplit = 0.25;
        list.append(d);
    }

    // 8. Quantum Gyroid 3D
    {
        EffectDocument d;
        d.id = QStringLiteral("quantum-gyroid");
        d.title = QStringLiteral("Quantum Gyroid 3D");
        d.category = QStringLiteral("Generative");
        d.summary = QStringLiteral("Raymarched 3D organic lattice with pearl highlights.");
        LayerSpec gyr = defaultLayer(QStringLiteral("gyroid_3d"), QStringLiteral("3D Gyroid"));
        gyr.paletteId = QStringLiteral("opal");
        gyr.scale = 2.2;
        gyr.glow = 1.45;
        gyr.colorCycles = 2.0;
        d.layers = {gyr};
        d.polish.bloom = 0.35;
        d.polish.vignette = 0.4;
        list.append(d);
    }

    // 9. Hyper Torus Portal
    {
        EffectDocument d;
        d.id = QStringLiteral("hyper-torus");
        d.title = QStringLiteral("Hyper Torus Portal");
        d.category = QStringLiteral("Generative");
        d.summary = QStringLiteral("Glowing 3D neon ring floating behind or over the camera.");
        LayerSpec cam = defaultLayer(QStringLiteral("camera"), QStringLiteral("Darkened Camera"));
        cam.glow = 0.55;
        LayerSpec tor = defaultLayer(QStringLiteral("torus_3d"), QStringLiteral("3D Neon Ring"));
        tor.blendMode = QStringLiteral("add");
        tor.paletteId = QStringLiteral("cyberpunk");
        tor.glow = 1.65;
        tor.scale = 2.2;
        d.layers = {cam, tor};
        d.polish.bloom = 0.55;
        d.polish.rgbSplit = 0.3;
        list.append(d);
    }

    // 10. Deep Abyss Caustics
    {
        EffectDocument d;
        d.id = QStringLiteral("abyss-caustics");
        d.title = QStringLiteral("Bioluminescent Sea");
        d.category = QStringLiteral("Camera");
        d.summary = QStringLiteral("Bathes the camera in shimmering underwater sunbeams.");
        d.warp.ripple = 0.32;
        LayerSpec cam = defaultLayer(QStringLiteral("camera"), QStringLiteral("Underwater View"));
        LayerSpec water = defaultLayer(QStringLiteral("caustics"), QStringLiteral("Light Rays"));
        water.blendMode = QStringLiteral("screen");
        water.opacity = 0.72;
        water.paletteId = QStringLiteral("abyss");
        water.scale = 3.2;
        water.sharpness = 1.35;
        water.glow = 1.4;
        d.layers = {cam, water};
        d.polish.bloom = 0.35;
        list.append(d);
    }

    // 11. Interstellar Warp
    {
        EffectDocument d;
        d.id = QStringLiteral("interstellar-warp");
        d.title = QStringLiteral("Interstellar Warp");
        d.category = QStringLiteral("Generative");
        d.summary = QStringLiteral("Hyperspace starfield streaks and spiral vortex.");
        LayerSpec stars = defaultLayer(QStringLiteral("star_tunnel"), QStringLiteral("Warp Stars"));
        stars.paletteId = QStringLiteral("cyberpunk");
        stars.scale = 2.6;
        stars.speed = 1.35;
        stars.glow = 1.6;
        d.layers = {stars};
        d.polish.bloom = 0.6;
        d.polish.rgbSplit = 0.35;
        list.append(d);
    }

    // 12. Acid Plasma Arcade
    {
        EffectDocument d;
        d.id = QStringLiteral("acid-arcade");
        d.title = QStringLiteral("Acid Pixel Plasma");
        d.category = QStringLiteral("Generative");
        d.summary = QStringLiteral("Mosaic pixel blocks over electric acid wave interference.");
        d.warp.pixelate = 72;
        d.warp.fisheye = 0.25;
        LayerSpec pl = defaultLayer(QStringLiteral("plasma"), QStringLiteral("Acid Waves"));
        pl.paletteId = QStringLiteral("acid");
        pl.scale = 2.4;
        pl.glow = 1.35;
        pl.sharpness = 1.3;
        d.layers = {pl};
        d.polish.scanlines = 0.45;
        d.polish.contrast = 1.25;
        list.append(d);
    }

    return list;
}

EffectDocument ShaderBuilder::randomDocument(unsigned seed) {
    std::mt19937 rng(seed);
    auto pickDouble = [&](double lo, double hi) {
        std::uniform_real_distribution<double> dist(lo, hi);
        return std::round(dist(rng) * 100.0) / 100.0;
    };

    const QStringList allPals = {
        QStringLiteral("cyberpunk"), QStringLiteral("synthwave"), QStringLiteral("aurora"),
        QStringLiteral("abyss"), QStringLiteral("acid"), QStringLiteral("magma"),
        QStringLiteral("opal"), QStringLiteral("vaporwave"), QStringLiteral("golden"),
        QStringLiteral("infrared")
    };
    const QStringList genKinds = {
        QStringLiteral("trails"), QStringLiteral("edge_aura"), QStringLiteral("liquid_chrome"),
        QStringLiteral("voronoi_glass"), QStringLiteral("aurora_fbm"), QStringLiteral("plasma"),
        QStringLiteral("gyroid_3d"), QStringLiteral("torus_3d"), QStringLiteral("synthwave"),
        QStringLiteral("caustics"), QStringLiteral("star_tunnel")
    };
    static const int wedgeChoices[] = {0, 0, 0, 4, 6, 8};

    EffectDocument doc;
    doc.id = QStringLiteral("surprise-%1").arg(seed % 10000);
    doc.title = QStringLiteral("Surprise %1").arg(100 + int(seed % 900));
    doc.category = (rng() % 2 == 0) ? QStringLiteral("Camera") : QStringLiteral("Generative");

    doc.warp.mirrorWedges = wedgeChoices[rng() % 6];
    doc.warp.swirl = (rng() % 3 == 0) ? pickDouble(-1.4, 1.4) : 0.0;
    doc.warp.ripple = (rng() % 3 == 0) ? pickDouble(0.08, 0.45) : 0.0;
    doc.warp.fisheye = (rng() % 4 == 0) ? pickDouble(-0.25, 0.35) : 0.0;
    doc.warp.tapeTear = (rng() % 5 == 0) ? pickDouble(0.15, 0.55) : 0.0;
    doc.warp.zoom = pickDouble(0.85, 1.35);

    const QString pal = allPals.at(int(rng() % unsigned(allPals.size())));
    if (doc.category == QLatin1String("Camera")) {
        LayerSpec base = defaultLayer(QStringLiteral("camera"), QStringLiteral("Camera Feed"));
        base.warp = pickDouble(0.0, 0.5);
        LayerSpec top = defaultLayer(genKinds.at(int(rng() % unsigned(genKinds.size()))), QStringLiteral("Accent FX"));
        top.paletteId = pal;
        top.blendMode = (rng() % 2 == 0) ? QStringLiteral("screen") : QStringLiteral("add");
        top.opacity = pickDouble(0.45, 0.85);
        top.scale = pickDouble(1.6, 4.8);
        top.speed = pickDouble(0.5, 1.6);
        top.glow = pickDouble(1.0, 1.7);
        doc.layers = {base, top};
    } else {
        LayerSpec mainLayer = defaultLayer(genKinds.at(int(rng() % unsigned(genKinds.size()))), QStringLiteral("Generator"));
        mainLayer.paletteId = pal;
        mainLayer.scale = pickDouble(1.5, 4.5);
        mainLayer.speed = pickDouble(0.5, 1.6);
        mainLayer.glow = pickDouble(1.1, 1.8);
        mainLayer.warp = pickDouble(0.2, 1.5);
        mainLayer.colorCycles = pickDouble(1.2, 3.8);
        doc.layers = {mainLayer};
    }

    doc.polish.rgbSplit = pickDouble(0.05, 0.4);
    doc.polish.bloom = pickDouble(0.15, 0.55);
    doc.polish.vignette = pickDouble(0.15, 0.45);
    doc.polish.scanlines = (rng() % 5 == 0) ? pickDouble(0.2, 0.45) : 0.0;
    return doc;
}

EffectDocument ShaderBuilder::mutatedDocument(const EffectDocument &source, unsigned seed) {
    std::mt19937 rng(seed);
    auto jitter = [&](double val, double span, double lo, double hi) {
        std::uniform_real_distribution<double> dist(-span, span);
        return std::round(std::clamp(val + dist(rng), lo, hi) * 100.0) / 100.0;
    };

    EffectDocument d = source;
    d.customCodeMode = false;
    d.warp.swirl = jitter(d.warp.swirl, 0.25, -3.0, 3.0);
    d.warp.ripple = jitter(d.warp.ripple, 0.08, 0.0, 1.0);
    d.warp.zoom = jitter(d.warp.zoom, 0.1, 0.5, 2.5);
    for (LayerSpec &l : d.layers) {
        l.scale = jitter(l.scale, 0.45, 0.3, 8.0);
        l.speed = jitter(l.speed, 0.2, 0.0, 3.0);
        l.glow = jitter(l.glow, 0.22, 0.3, 3.0);
        l.sharpness = jitter(l.sharpness, 0.2, 0.2, 3.0);
        l.warp = jitter(l.warp, 0.25, 0.0, 2.5);
        l.colorCycles = jitter(l.colorCycles, 0.35, 0.5, 6.0);
    }
    d.polish.rgbSplit = jitter(d.polish.rgbSplit, 0.08, 0.0, 1.0);
    d.polish.bloom = jitter(d.polish.bloom, 0.08, 0.0, 1.5);
    return d;
}

QString ShaderBuilder::slugify(const QString &title) {
    QString s = title.trimmed().toLower();
    s.replace(QRegularExpression(QStringLiteral("[^a-z0-9]+")), QStringLiteral("-"));
    s.remove(QRegularExpression(QStringLiteral("^-+|-+$")));
    return s.isEmpty() ? QStringLiteral("lumina-effect") : s.left(48);
}

QString ShaderBuilder::extractName(const QString &glslSource, const QString &fallback) {
    static const QRegularExpression re(QStringLiteral("^\\s*//\\s*name:\\s*(\\S.{0,60}?)\\s*$"),
                                       QRegularExpression::MultilineOption);
    const auto match = re.match(glslSource.left(800));
    return match.hasMatch() ? match.captured(1) : fallback;
}

QString ShaderBuilder::generate(const EffectDocument &doc, ShaderFormat format, bool embedRecipe) {
    const QString cleanTitle = doc.title.simplified().isEmpty() ? QStringLiteral("Lumina Effect") : doc.title.simplified();

    if (doc.customCodeMode && !doc.customCode.trimmed().isEmpty()) {
        if (format == ShaderFormat::SnapKam)
            return doc.customCode;
    }

    QString layersGlsl;
    int activeIndex = 0;
    for (const LayerSpec &l : doc.layers) {
        if (!l.enabled)
            continue;
        layersGlsl += generateLayerBlock(l, activeIndex++, doc.polish.rgbSplit);
    }
    if (activeIndex == 0) {
        layersGlsl = QStringLiteral("    canvas = pic(wuv);\n");
    }

    const LensWarpSpec &w = doc.warp;
    const PolishSpec &p = doc.polish;

    const QString effectBody = QStringLiteral(R"(%1
vec3 effect(vec2 uv) {
    float amt = clamp(uAmount, 0.0, 1.0);
    float aspect = uResolution.x / max(uResolution.y, 1.0);

    // Centered space where +y points up; converted back to top-left (0..1) for pic() & prev().
    vec2 spaceP = vec2((uv.x - 0.5) * aspect, 0.5 - uv.y);
    spaceP /= mix(1.0, %2, amt);

    if (abs(%3) > 0.001) {
        spaceP = lum_rot(%3 * uTime * amt) * spaceP;
    }
    if (abs(%4) > 0.001) {
        float r2 = dot(spaceP, spaceP);
        spaceP *= (1.0 + %4 * r2 * amt);
    }
    if (abs(%5) > 0.001) {
        float r = length(spaceP);
        spaceP = lum_rot(%5 * r * amt) * spaceP;
    }
    if (%6 >= 2) {
        float wedges = float(%6);
        float halfSeg = 3.14159265 / wedges;
        float ang = atan(spaceP.y, spaceP.x);
        ang = abs(mod(ang + 3.14159265, 2.0 * halfSeg) - halfSeg);
        spaceP = vec2(cos(ang), sin(ang)) * length(spaceP);
    }
    if (%7 > 0.001) {
        spaceP.x += sin(spaceP.y * 14.0 + uTime * 3.2 + uSeed) * 0.035 * %7 * amt;
        spaceP.y += cos(spaceP.x * 12.0 - uTime * 2.7) * 0.035 * %7 * amt;
    }
    if (%8 >= 8) {
        float blocks = mix(512.0, float(%8), amt);
        spaceP = floor(spaceP * blocks + 0.5) / blocks;
    }

    vec2 wuv = vec2(spaceP.x / aspect + 0.5, 0.5 - spaceP.y);
    if (%9 > 0.001) {
        float band = floor(wuv.y * 26.0 + uTime * 3.5);
        float tear = step(0.86, hash(vec2(band, floor(uTime * 8.0) + uSeed)));
        wuv.x += (hash(vec2(band, uSeed)) - 0.5) * 0.14 * %9 * tear * amt;
    }

    float rgbOff = %10 * 0.035 * amt;
    vec3 canvas = lum_samplePic(wuv, rgbOff);
%11
    // Master optical polish
    if (%12 > 0.005) {
        vec3 bright = max(canvas - vec3(0.48), vec3(0.0));
        canvas += bright * %12 * 1.35 * amt;
    }
    if (%13 > 0.005) {
        float scan = 0.5 + 0.5 * sin(uv.y * uResolution.y * 1.35);
        canvas *= mix(1.0, 0.68 + 0.32 * scan, %13 * amt);
    }
    if (%14 > 0.002) {
        canvas += (hash(uv * uResolution + fract(uTime * 37.0)) - 0.5) * %14 * amt;
    }
    if (%15 > 0.005) {
        float vd = length(uv - 0.5);
        canvas *= mix(1.0, smoothstep(0.82, 0.18, vd * (1.0 + %15)), %15 * amt);
    }
    canvas = (canvas - 0.5) * mix(1.0, %16, amt) + 0.5;
    float lum = luma(canvas);
    canvas = mix(vec3(lum), canvas, mix(1.0, %17, amt));
    if (abs(%18) > 0.001) {
        canvas = hueShift(canvas, %18 * amt);
    }
    return clamp(canvas, 0.0, 1.0);
}
)")
        .arg(QString::fromLatin1(commonLumHelpers),
             f4(std::max(0.2, w.zoom)),
             f4(w.spinSpeed),
             f4(w.fisheye),
             f4(w.swirl),
             QString::number(w.mirrorWedges),
             f4(w.ripple),
             QString::number(w.pixelate),
             f4(w.tapeTear),
             f4(p.rgbSplit),
             layersGlsl,
             f4(p.bloom),
             f4(p.scanlines),
             f4(p.grain),
             f4(p.vignette),
             f4(p.contrast),
             f4(p.saturation),
             f4(p.hueTurn));

    if (format == ShaderFormat::SnapKam) {
        QString out = QStringLiteral("// name: %1\n// Built with Lumina Shader Studio — drop into ~/.config/snapkam/effects/\n\n%2")
                          .arg(cleanTitle, effectBody);
        if (embedRecipe) {
            const QByteArray compact = QJsonDocument(toJson(doc)).toJson(QJsonDocument::Compact);
            out += QStringLiteral("\n// lumina: %1\n").arg(QString::fromUtf8(compact));
        }
        return out;
    }

    if (format == ShaderFormat::StandaloneGLES3) {
        return QStringLiteral(R"(#version 300 es
// name: %1
// Standalone GLSL ES 3.0 fragment shader exported by Lumina
precision highp float;

uniform sampler2D uImage;
uniform sampler2D uPrevious;
uniform vec2 uResolution;
uniform float uTime;
uniform float uAmount;
uniform float uSeed;
out vec4 fragColor;

vec3 pic(vec2 uv) { return texture(uImage, clamp(uv, 0.0, 1.0)).rgb; }
vec3 prev(vec2 uv) { return texture(uPrevious, clamp(uv, 0.0, 1.0)).rgb; }
float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
float hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}
float noise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), f.x),
               mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), f.x), f.y);
}
vec3 hueShift(vec3 c, float turns) {
    float a = turns * 6.2831853;
    vec3 k = vec3(0.57735);
    return c * cos(a) + cross(k, c) * sin(a) + k * dot(k, c) * (1.0 - cos(a));
}

%2
void main() {
    vec2 uv = vec2(gl_FragCoord.x / max(uResolution.x, 1.0), 1.0 - gl_FragCoord.y / max(uResolution.y, 1.0));
    fragColor = vec4(effect(uv), 1.0);
}
)")
            .arg(cleanTitle, effectBody);
    }

    // Shadertoy format
    return QStringLiteral(R"(// %1 — exported from Lumina Shader Studio for Shadertoy
// Bind a webcam or image to iChannel0 for camera-reactive layers.

#define uResolution iResolution.xy
#define uTime iTime
#define uAmount 1.0
#define uSeed (iMouse.z > 0.0 ? iMouse.x * 0.05 : 1.0)

vec3 pic(vec2 uv) { return texture(iChannel0, clamp(vec2(uv.x, 1.0 - uv.y), 0.0, 1.0)).rgb; }
vec3 prev(vec2 uv) { return pic(uv); }
float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
float hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}
float noise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), f.x),
               mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), f.x), f.y);
}
vec3 hueShift(vec3 c, float turns) {
    float a = turns * 6.2831853;
    vec3 k = vec3(0.57735);
    return c * cos(a) + cross(k, c) * sin(a) + k * dot(k, c) * (1.0 - cos(a));
}

%2
void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 uv = vec2(fragCoord.x / iResolution.x, 1.0 - fragCoord.y / iResolution.y);
    fragColor = vec4(effect(uv), 1.0);
}
)")
        .arg(cleanTitle, effectBody);
}

QJsonObject ShaderBuilder::toJson(const EffectDocument &doc) {
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("id"), doc.id);
    root.insert(QStringLiteral("title"), doc.title);
    root.insert(QStringLiteral("category"), doc.category);
    root.insert(QStringLiteral("summary"), doc.summary);

    QJsonObject warp;
    warp.insert(QStringLiteral("mirrorWedges"), doc.warp.mirrorWedges);
    warp.insert(QStringLiteral("swirl"), doc.warp.swirl);
    warp.insert(QStringLiteral("ripple"), doc.warp.ripple);
    warp.insert(QStringLiteral("fisheye"), doc.warp.fisheye);
    warp.insert(QStringLiteral("pixelate"), doc.warp.pixelate);
    warp.insert(QStringLiteral("tapeTear"), doc.warp.tapeTear);
    warp.insert(QStringLiteral("zoom"), doc.warp.zoom);
    warp.insert(QStringLiteral("spinSpeed"), doc.warp.spinSpeed);
    root.insert(QStringLiteral("warp"), warp);

    QJsonArray layersArr;
    for (const LayerSpec &l : doc.layers) {
        QJsonObject lo;
        lo.insert(QStringLiteral("id"), l.id);
        lo.insert(QStringLiteral("name"), l.name);
        lo.insert(QStringLiteral("kind"), l.kind);
        lo.insert(QStringLiteral("enabled"), l.enabled);
        lo.insert(QStringLiteral("blendMode"), l.blendMode);
        lo.insert(QStringLiteral("opacity"), l.opacity);
        lo.insert(QStringLiteral("paletteId"), l.paletteId);
        lo.insert(QStringLiteral("invertPalette"), l.invertPalette);
        lo.insert(QStringLiteral("colorCycles"), l.colorCycles);
        lo.insert(QStringLiteral("scale"), l.scale);
        lo.insert(QStringLiteral("speed"), l.speed);
        lo.insert(QStringLiteral("detail"), l.detail);
        lo.insert(QStringLiteral("glow"), l.glow);
        lo.insert(QStringLiteral("sharpness"), l.sharpness);
        lo.insert(QStringLiteral("warp"), l.warp);
        layersArr.append(lo);
    }
    root.insert(QStringLiteral("layers"), layersArr);

    QJsonObject pol;
    pol.insert(QStringLiteral("rgbSplit"), doc.polish.rgbSplit);
    pol.insert(QStringLiteral("bloom"), doc.polish.bloom);
    pol.insert(QStringLiteral("vignette"), doc.polish.vignette);
    pol.insert(QStringLiteral("scanlines"), doc.polish.scanlines);
    pol.insert(QStringLiteral("grain"), doc.polish.grain);
    pol.insert(QStringLiteral("contrast"), doc.polish.contrast);
    pol.insert(QStringLiteral("saturation"), doc.polish.saturation);
    pol.insert(QStringLiteral("hueTurn"), doc.polish.hueTurn);
    root.insert(QStringLiteral("polish"), pol);

    return root;
}

EffectDocument ShaderBuilder::fromJson(const QJsonObject &obj) {
    EffectDocument d;
    d.id = obj.value(QStringLiteral("id")).toString(QStringLiteral("custom"));
    d.title = obj.value(QStringLiteral("title")).toString(QStringLiteral("Custom Effect"));
    d.category = obj.value(QStringLiteral("category")).toString(QStringLiteral("Camera"));
    d.summary = obj.value(QStringLiteral("summary")).toString();

    const QJsonObject warp = obj.value(QStringLiteral("warp")).toObject();
    d.warp.mirrorWedges = warp.value(QStringLiteral("mirrorWedges")).toInt(0);
    d.warp.swirl = warp.value(QStringLiteral("swirl")).toDouble(0.0);
    d.warp.ripple = warp.value(QStringLiteral("ripple")).toDouble(0.0);
    d.warp.fisheye = warp.value(QStringLiteral("fisheye")).toDouble(0.0);
    d.warp.pixelate = warp.value(QStringLiteral("pixelate")).toInt(0);
    d.warp.tapeTear = warp.value(QStringLiteral("tapeTear")).toDouble(0.0);
    d.warp.zoom = warp.value(QStringLiteral("zoom")).toDouble(1.0);
    d.warp.spinSpeed = warp.value(QStringLiteral("spinSpeed")).toDouble(0.0);

    const QJsonArray layersArr = obj.value(QStringLiteral("layers")).toArray();
    for (const QJsonValue &val : layersArr) {
        const QJsonObject lo = val.toObject();
        LayerSpec l = defaultLayer(lo.value(QStringLiteral("kind")).toString(QStringLiteral("aurora_fbm")),
                                   lo.value(QStringLiteral("name")).toString(QStringLiteral("Layer")));
        l.id = lo.value(QStringLiteral("id")).toString(l.id);
        l.enabled = lo.value(QStringLiteral("enabled")).toBool(true);
        l.blendMode = lo.value(QStringLiteral("blendMode")).toString(QStringLiteral("normal"));
        l.opacity = lo.value(QStringLiteral("opacity")).toDouble(1.0);
        l.paletteId = lo.value(QStringLiteral("paletteId")).toString(QStringLiteral("cyberpunk"));
        l.invertPalette = lo.value(QStringLiteral("invertPalette")).toBool(false);
        l.colorCycles = lo.value(QStringLiteral("colorCycles")).toDouble(2.0);
        l.scale = lo.value(QStringLiteral("scale")).toDouble(2.5);
        l.speed = lo.value(QStringLiteral("speed")).toDouble(1.0);
        l.detail = lo.value(QStringLiteral("detail")).toDouble(4.0);
        l.glow = lo.value(QStringLiteral("glow")).toDouble(1.2);
        l.sharpness = lo.value(QStringLiteral("sharpness")).toDouble(1.0);
        l.warp = lo.value(QStringLiteral("warp")).toDouble(0.6);
        d.layers.append(l);
    }
    if (d.layers.isEmpty())
        d.layers.append(defaultLayer(QStringLiteral("aurora_fbm"), QStringLiteral("Base Layer")));

    const QJsonObject pol = obj.value(QStringLiteral("polish")).toObject();
    d.polish.rgbSplit = pol.value(QStringLiteral("rgbSplit")).toDouble(0.15);
    d.polish.bloom = pol.value(QStringLiteral("bloom")).toDouble(0.25);
    d.polish.vignette = pol.value(QStringLiteral("vignette")).toDouble(0.25);
    d.polish.scanlines = pol.value(QStringLiteral("scanlines")).toDouble(0.0);
    d.polish.grain = pol.value(QStringLiteral("grain")).toDouble(0.03);
    d.polish.contrast = pol.value(QStringLiteral("contrast")).toDouble(1.05);
    d.polish.saturation = pol.value(QStringLiteral("saturation")).toDouble(1.1);
    d.polish.hueTurn = pol.value(QStringLiteral("hueTurn")).toDouble(0.0);
    return d;
}

bool ShaderBuilder::tryLoadFromGlsl(const QString &glslSource, const QString &fallbackTitle, EffectDocument &outDoc) {
    static const QRegularExpression recipeRe(QStringLiteral("^\\s*//\\s*lumina:\\s*(\\{.*\\})\\s*$"),
                                             QRegularExpression::MultilineOption);
    const auto match = recipeRe.match(glslSource);
    if (match.hasMatch()) {
        QJsonParseError err{};
        const QJsonDocument jdoc = QJsonDocument::fromJson(match.captured(1).toUtf8(), &err);
        if (err.error == QJsonParseError::NoError && jdoc.isObject()) {
            outDoc = fromJson(jdoc.object());
            outDoc.title = extractName(glslSource, outDoc.title);
            outDoc.customCodeMode = false;
            return true;
        }
    }

    // Hand-written SnapKam shader without a Lumina recipe: load in live custom-code preview mode.
    outDoc = builtinPresets().first();
    outDoc.title = extractName(glslSource, fallbackTitle);
    outDoc.customCodeMode = true;
    outDoc.customCode = glslSource;
    return true;
}
