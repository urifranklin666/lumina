#include "cli.h"
#include "backend.h"
#include "gpurenderer.h"
#include "shaderbuilder.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <cstdio>

namespace {

void writeStdout(const QString &text) {
    std::fprintf(stdout, "%s\n", text.toUtf8().constData());
}

void writeStderr(const QString &text) {
    std::fprintf(stderr, "%s\n", text.toUtf8().constData());
}

bool resolveEffectSource(const QString &spec, QString &titleOut, EffectDocument &docOut, QString &rawGlslOut, QString &errorOut) {
    for (const EffectDocument &p : ShaderBuilder::builtinPresets()) {
        if (p.id == spec) {
            docOut = p;
            titleOut = p.title;
            rawGlslOut = ShaderBuilder::generate(p, ShaderFormat::SnapKam, true);
            return true;
        }
    }

    if (QFileInfo::exists(spec)) {
        QFile f(spec);
        if (!f.open(QIODevice::ReadOnly)) {
            errorOut = QStringLiteral("Could not read %1: %2").arg(spec, f.errorString());
            return false;
        }
        const QString src = QString::fromUtf8(f.readAll());
        ShaderBuilder::tryLoadFromGlsl(src, QFileInfo(spec).completeBaseName(), docOut);
        titleOut = docOut.title;
        rawGlslOut = docOut.customCodeMode ? src : ShaderBuilder::generate(docOut, ShaderFormat::SnapKam, true);
        return true;
    }

    errorOut = QStringLiteral("Unknown preset or missing file: %1").arg(spec);
    return false;
}

const char *kAgentSkillMarkdown = R"(---
name: lumina
description: Generate, validate, preview, and install GLSL ES 3.0 shaders for SnapKam and standalone projects using the lumina CLI.
---

# Lumina CLI

Lumina builds and validates GLSL ES 3.0 shaders compatible with SnapKam (`~/.config/snapkam/effects/*.glsl`) without needing a display.

## Commands

- `lumina presets --json` — list built-in visual presets.
- `lumina check <file.glsl> --json` — compile a SnapKam `.glsl` shader on the OpenGL ES 3.0 GPU and report any compiler errors.
- `lumina export <preset-id|file.glsl> -o <out.glsl> [--format snapkam|gles3|shadertoy] --json` — export `.glsl` atomically.
- `lumina install-snapkam <preset-id|file.glsl> [--name "My Effect"] --json` — validate and install into `~/.config/snapkam/effects/`.
- `lumina render <preset-id|file.glsl> -o <out.png> [--in <photo.png>] [--time 2.0] [--amount 0.85] [--where all|person|background] --json` — render a PNG preview offscreen.
- `lumina open [file.glsl]` — open the interactive desktop studio.
)";

} // namespace

namespace Cli {

bool isCliInvocation(int argc, char *argv[]) {
    if (argc < 2)
        return false;
    const QString sub = QString::fromUtf8(argv[1]);
    if (sub == QLatin1String("open"))
        return false;
    return sub == QLatin1String("presets") ||
           sub == QLatin1String("check") ||
           sub == QLatin1String("export") ||
           sub == QLatin1String("install-snapkam") ||
           sub == QLatin1String("render") ||
           sub == QLatin1String("skill") ||
           sub == QLatin1String("--help") ||
           sub == QLatin1String("-h") ||
           sub == QLatin1String("--version") ||
           sub == QLatin1String("-v");
}

int run(const QStringList &args, const QString &snapkamDirOverride) {
    const bool json = args.contains(QStringLiteral("--json"));
    const QString cmd = args.value(1);

    if (cmd == QLatin1String("--version") || cmd == QLatin1String("-v")) {
        if (json)
            writeStdout(QString::fromUtf8(QJsonDocument(QJsonObject{{QStringLiteral("version"), QStringLiteral("0.1.0")}}).toJson(QJsonDocument::Compact)));
        else
            writeStdout(QStringLiteral("lumina 0.1.0"));
        return 0;
    }

    if (cmd == QLatin1String("--help") || cmd == QLatin1String("-h") || cmd.isEmpty()) {
        writeStdout(QStringLiteral(
            "Usage:\n"
            "  lumina [open] [file.glsl|image.png]      Open the interactive shader studio\n"
            "  lumina presets [--json]                  List built-in shader presets\n"
            "  lumina check <file.glsl> [--json]        Compile & validate a SnapKam .glsl shader\n"
            "  lumina export <id|file> -o <out.glsl> [--format snapkam|gles3|shadertoy] [--json]\n"
            "  lumina install-snapkam <id|file> [--name \"Title\"] [--json]\n"
            "  lumina render <id|file> -o <out.png> [--in <pic.png>] [--time 2.0] [--amount 0.85] [--where all|person|background] [--json]\n"
            "  lumina skill install [--json]            Install the Lumina agent skill"));
        return 0;
    }

    if (cmd == QLatin1String("presets")) {
        QJsonArray arr;
        for (const EffectDocument &p : ShaderBuilder::builtinPresets()) {
            arr.append(QJsonObject{
                {QStringLiteral("id"), p.id},
                {QStringLiteral("title"), p.title},
                {QStringLiteral("category"), p.category},
                {QStringLiteral("summary"), p.summary},
            });
            if (!json)
                writeStdout(QStringLiteral("%1\t[%2]\t%3 — %4").arg(p.id, p.category, p.title, p.summary));
        }
        if (json)
            writeStdout(QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)));
        return 0;
    }

    if (cmd == QLatin1String("check")) {
        QString target;
        for (int i = 2; i < args.size(); ++i) {
            if (!args.at(i).startsWith(QLatin1String("--"))) {
                target = args.at(i);
                break;
            }
        }
        if (target.isEmpty()) {
            writeStderr(QStringLiteral("lumina check requires a .glsl file path."));
            return 1;
        }
        QFile f(target);
        if (!f.open(QIODevice::ReadOnly)) {
            writeStderr(QStringLiteral("Could not open %1: %2").arg(target, f.errorString()));
            return 1;
        }
        const QString src = QString::fromUtf8(f.readAll());
        GpuRenderer gpu;
        QString err;
        const bool ok = gpu.validateEffect(src, err);
        if (json) {
            writeStdout(QString::fromUtf8(QJsonDocument(QJsonObject{
                {QStringLiteral("ok"), ok},
                {QStringLiteral("file"), target},
                {QStringLiteral("name"), ShaderBuilder::extractName(src, QFileInfo(target).completeBaseName())},
                {QStringLiteral("gpu"), gpu.gpuName()},
                {QStringLiteral("error"), err}
            }).toJson(QJsonDocument::Compact)));
        } else if (ok) {
            writeStdout(QStringLiteral("OK: %1 (%2)").arg(target, gpu.gpuName()));
        }
        if (!ok) {
            writeStderr(err);
            return 1;
        }
        return 0;
    }

    if (cmd == QLatin1String("export")) {
        QString spec, outPath, fmtStr = QStringLiteral("snapkam");
        for (int i = 2; i < args.size(); ++i) {
            const QString a = args.at(i);
            if (a == QLatin1String("-o") && i + 1 < args.size()) outPath = args.at(++i);
            else if (a == QLatin1String("--format") && i + 1 < args.size()) fmtStr = args.at(++i);
            else if (!a.startsWith('-')) spec = a;
        }
        if (spec.isEmpty() || outPath.isEmpty()) {
            writeStderr(QStringLiteral("Usage: lumina export <preset-id|file.glsl> -o <out.glsl> [--format snapkam|gles3|shadertoy]"));
            return 1;
        }
        QString title, snapGlsl, err;
        EffectDocument doc;
        if (!resolveEffectSource(spec, title, doc, snapGlsl, err)) {
            writeStderr(err);
            return 1;
        }
        ShaderFormat fmt = ShaderFormat::SnapKam;
        if (fmtStr == QLatin1String("gles3")) fmt = ShaderFormat::StandaloneGLES3;
        else if (fmtStr == QLatin1String("shadertoy")) fmt = ShaderFormat::Shadertoy;

        const QString generated = (doc.customCodeMode && fmt == ShaderFormat::SnapKam)
                                      ? snapGlsl
                                      : ShaderBuilder::generate(doc, fmt, fmt == ShaderFormat::SnapKam);
        if (fmt == ShaderFormat::SnapKam) {
            GpuRenderer gpu;
            if (!gpu.validateEffect(generated, err)) {
                writeStderr(QStringLiteral("Generated shader failed validation: %1").arg(err));
                return 1;
            }
        }
        if (!Backend::writeTextAtomically(outPath, generated.toUtf8(), err)) {
            writeStderr(err);
            return 1;
        }
        if (json) {
            writeStdout(QString::fromUtf8(QJsonDocument(QJsonObject{
                {QStringLiteral("ok"), true},
                {QStringLiteral("path"), QFileInfo(outPath).absoluteFilePath()},
                {QStringLiteral("format"), fmtStr},
                {QStringLiteral("name"), doc.title}
            }).toJson(QJsonDocument::Compact)));
        } else {
            writeStdout(QFileInfo(outPath).absoluteFilePath());
        }
        return 0;
    }

    if (cmd == QLatin1String("install-snapkam")) {
        QString spec, customName;
        for (int i = 2; i < args.size(); ++i) {
            const QString a = args.at(i);
            if (a == QLatin1String("--name") && i + 1 < args.size()) customName = args.at(++i);
            else if (!a.startsWith('-')) spec = a;
        }
        if (spec.isEmpty()) {
            writeStderr(QStringLiteral("Usage: lumina install-snapkam <preset-id|file.glsl> [--name \"Title\"]"));
            return 1;
        }
        QString title, snapGlsl, err;
        EffectDocument doc;
        if (!resolveEffectSource(spec, title, doc, snapGlsl, err)) {
            writeStderr(err);
            return 1;
        }
        if (!customName.isEmpty()) {
            doc.title = customName;
            if (!doc.customCodeMode)
                snapGlsl = ShaderBuilder::generate(doc, ShaderFormat::SnapKam, true);
        }
        GpuRenderer gpu;
        if (!gpu.validateEffect(snapGlsl, err)) {
            writeStderr(err);
            return 1;
        }
        const QString snapDir = !snapkamDirOverride.isEmpty()
                                    ? snapkamDirOverride
                                    : qEnvironmentVariable("XDG_CONFIG_HOME", QDir::homePath() + QStringLiteral("/.config")) + QStringLiteral("/snapkam/effects");
        const QString dest = QDir(snapDir).filePath(ShaderBuilder::slugify(doc.title) + QStringLiteral(".glsl"));
        if (!Backend::writeTextAtomically(dest, snapGlsl.toUtf8(), err)) {
            writeStderr(err);
            return 1;
        }
        if (json) {
            writeStdout(QString::fromUtf8(QJsonDocument(QJsonObject{
                {QStringLiteral("ok"), true},
                {QStringLiteral("path"), dest},
                {QStringLiteral("name"), doc.title}
            }).toJson(QJsonDocument::Compact)));
        } else {
            writeStdout(dest);
        }
        return 0;
    }

    if (cmd == QLatin1String("render")) {
        QString spec, outPng, inPic, whereStr = QStringLiteral("all");
        double t = 2.0;
        float amount = 0.85f;
        QSize sz(960, 540);
        for (int i = 2; i < args.size(); ++i) {
            const QString a = args.at(i);
            if (a == QLatin1String("-o") && i + 1 < args.size()) outPng = args.at(++i);
            else if (a == QLatin1String("--in") && i + 1 < args.size()) inPic = args.at(++i);
            else if (a == QLatin1String("--time") && i + 1 < args.size()) t = args.at(++i).toDouble();
            else if (a == QLatin1String("--amount") && i + 1 < args.size()) amount = args.at(++i).toFloat();
            else if (a == QLatin1String("--where") && i + 1 < args.size()) whereStr = args.at(++i);
            else if (a == QLatin1String("--size") && i + 1 < args.size()) {
                const QStringList parts = args.at(++i).split('x');
                if (parts.size() == 2)
                    sz = QSize(std::clamp(parts[0].toInt(), 64, 3840), std::clamp(parts[1].toInt(), 64, 2160));
            } else if (!a.startsWith('-')) spec = a;
        }
        if (spec.isEmpty() || outPng.isEmpty()) {
            writeStderr(QStringLiteral("Usage: lumina render <preset-id|file.glsl> -o <out.png>"));
            return 1;
        }
        QString title, snapGlsl, err;
        EffectDocument doc;
        if (!resolveEffectSource(spec, title, doc, snapGlsl, err)) {
            writeStderr(err);
            return 1;
        }
        QImage input;
        if (!inPic.isEmpty()) {
            input = QImage(inPic);
            if (input.isNull()) {
                writeStderr(QStringLiteral("Could not load input picture: %1").arg(inPic));
                return 1;
            }
            sz = input.size();
        } else {
            input = GpuRenderer::makeBackdrop(GpuRenderer::StudioPortrait, sz, t);
        }
        int whereMode = 0;
        if (whereStr == QLatin1String("person")) whereMode = 1;
        else if (whereStr == QLatin1String("background")) whereMode = 2;
        const QImage mask = GpuRenderer::makePortraitMask(sz, t);

        GpuRenderer gpu;
        QImage frame = gpu.renderFrame(snapGlsl, input, mask, t, amount, 1.0f, whereMode, err);
        if (!err.isEmpty()) {
            writeStderr(err);
            return 1;
        }
        // Step a second frame when `prev(uv)` is used so trails appear immediately in single-shot renders.
        frame = gpu.renderFrame(snapGlsl, input, mask, t + 0.04, amount, 1.0f, whereMode, err);

        QFileInfo outInfo(outPng);
        outInfo.dir().mkpath(QStringLiteral("."));
        QSaveFile sf(outPng);
        if (!sf.open(QIODevice::WriteOnly) || !frame.save(&sf, "PNG") || !sf.commit()) {
            writeStderr(QStringLiteral("Could not save PNG to %1").arg(outPng));
            return 1;
        }
        if (json) {
            writeStdout(QString::fromUtf8(QJsonDocument(QJsonObject{
                {QStringLiteral("ok"), true},
                {QStringLiteral("path"), outInfo.absoluteFilePath()},
                {QStringLiteral("width"), frame.width()},
                {QStringLiteral("height"), frame.height()}
            }).toJson(QJsonDocument::Compact)));
        } else {
            writeStdout(outInfo.absoluteFilePath());
        }
        return 0;
    }

    if (cmd == QLatin1String("skill") && args.value(2) == QLatin1String("install")) {
        const QString skillPath = QDir::homePath() + QStringLiteral("/.agents/skills/lumina/SKILL.md");
        QString err;
        if (!Backend::writeTextAtomically(skillPath, QByteArray(kAgentSkillMarkdown), err)) {
            writeStderr(err);
            return 1;
        }
        if (json) {
            writeStdout(QString::fromUtf8(QJsonDocument(QJsonObject{
                {QStringLiteral("ok"), true},
                {QStringLiteral("path"), skillPath}
            }).toJson(QJsonDocument::Compact)));
        } else {
            writeStdout(skillPath);
        }
        return 0;
    }

    writeStderr(QStringLiteral("Unknown command: %1").arg(cmd));
    return 1;
}

} // namespace Cli
