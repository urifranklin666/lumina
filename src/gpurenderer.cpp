#include "gpurenderer.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <QColor>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

// Exact shader wrapper used by SnapKam's EffectStage so any shader that compiles
// and runs in Lumina is guaranteed to compile and run identically in SnapKam.
const char *kVertexShader = R"(#version 300 es
in vec2 corner;
void main() { gl_Position = vec4(corner, 0.0, 1.0); }
)";

const char *kFragmentHead = R"(#version 300 es
precision highp float;
uniform sampler2D uImage, uPrevious, uMask;
uniform vec2 uResolution;
uniform float uTime, uAmount, uSeed;
uniform int uWhere;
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
    return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), f.x), mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), f.x), f.y);
}
vec3 hueShift(vec3 c, float turns) {
    float a = turns * 6.2831853;
    vec3 k = vec3(0.57735);
    return c * cos(a) + cross(k, c) * sin(a) + k * dot(k, c) * (1.0 - cos(a));
}
#line 1
)";

const char *kFragmentTail = R"(
void main() {
    vec2 uv = gl_FragCoord.xy / uResolution;
    vec3 plain = pic(uv);
    float weight = 1.0;
    if (uWhere != 0) {
        vec2 stepPx = 2.5 / uResolution;
        float person = (texture(uMask, uv).r * 2.0 +
                        texture(uMask, uv + vec2(stepPx.x, 0.0)).r +
                        texture(uMask, uv - vec2(stepPx.x, 0.0)).r +
                        texture(uMask, uv + vec2(0.0, stepPx.y)).r +
                        texture(uMask, uv - vec2(0.0, stepPx.y)).r) / 6.0;
        person = smoothstep(0.3, 0.7, person);
        weight = uWhere == 1 ? person : 1.0 - person;
    }
    weight *= smoothstep(0.0, 0.06, uAmount);
    fragColor = vec4(mix(plain, clamp(effect(uv), 0.0, 1.0), weight), 1.0);
}
)";

bool isSoftwareRenderer(const QString &name) {
    return name.contains(QStringLiteral("llvmpipe"), Qt::CaseInsensitive) ||
           name.contains(QStringLiteral("softpipe"), Qt::CaseInsensitive) ||
           name.contains(QStringLiteral("swrast"), Qt::CaseInsensitive);
}

unsigned compileSingle(unsigned kind, const QByteArray &src, QString &errorOut) {
    const unsigned shader = glCreateShader(kind);
    const char *ptr = src.constData();
    glShaderSource(shader, 1, &ptr, nullptr);
    glCompileShader(shader);
    int ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[4096] = {0};
        glGetShaderInfoLog(shader, sizeof(log) - 1, nullptr, log);
        errorOut = QString::fromUtf8(log).trimmed();
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

void uploadTexture(unsigned tex, const QImage &img, bool gray) {
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, gray ? img.bytesPerLine() : img.bytesPerLine() / 4);
    glTexImage2D(GL_TEXTURE_2D, 0, gray ? GL_R8 : GL_RGBA8, img.width(), img.height(), 0,
                 gray ? GL_RED : GL_RGBA, GL_UNSIGNED_BYTE, img.constBits());
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void drawSubjectSilhouette(QPainter &p, const QSize &size, double t, bool maskOnly) {
    const double w = size.width();
    const double h = size.height();
    // Gentle swaying motion so motion-reactive trails (`prev(uv)`) animate live.
    const double swayX = std::sin(t * 1.15) * w * 0.045;
    const double bobY = std::cos(t * 2.3) * h * 0.012;
    const double cx = w * 0.5 + swayX;
    const double headCy = h * 0.37 + bobY;
    const double headRx = h * 0.135;
    const double headRy = h * 0.165;

    QPainterPath body;
    body.moveTo(cx - w * 0.27, h * 1.04);
    body.cubicTo(cx - w * 0.25, h * 0.68 + bobY, cx - w * 0.11, h * 0.58 + bobY, cx, h * 0.58 + bobY);
    body.cubicTo(cx + w * 0.11, h * 0.58 + bobY, cx + w * 0.25, h * 0.68 + bobY, cx + w * 0.27, h * 1.04);
    body.closeSubpath();

    if (maskOnly) {
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::white);
        p.drawPath(body);
        p.drawRect(QRectF(cx - headRx * 0.36, headCy + headRy * 0.65, headRx * 0.72, h * 0.12));
        p.drawEllipse(QPointF(cx, headCy), headRx, headRy);
        return;
    }

    // Jacket / shoulders
    QLinearGradient jacket(cx - w * 0.24, h * 0.6, cx + w * 0.24, h);
    jacket.setColorAt(0.0, QColor("#2563eb"));
    jacket.setColorAt(0.55, QColor("#7c3aed"));
    jacket.setColorAt(1.0, QColor("#db2777"));
    p.setPen(QPen(QColor(255, 255, 255, 55), 2.5));
    p.setBrush(jacket);
    p.drawPath(body);

    // Neck & face
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#e0a98b"));
    p.drawRoundedRect(QRectF(cx - headRx * 0.34, headCy + headRy * 0.6, headRx * 0.68, h * 0.12), 10, 10);

    QRadialGradient skin(cx - headRx * 0.2, headCy - headRy * 0.2, headRy * 1.3);
    skin.setColorAt(0.0, QColor("#f7cda8"));
    skin.setColorAt(1.0, QColor("#c98a6b"));
    p.setBrush(skin);
    p.drawEllipse(QPointF(cx, headCy), headRx, headRy);

    // Stylized cyber visor / sunglasses for crisp edge highlights
    QLinearGradient visor(cx - headRx * 0.78, headCy - headRy * 0.12, cx + headRx * 0.78, headCy + headRy * 0.12);
    visor.setColorAt(0.0, QColor("#06b6d4"));
    visor.setColorAt(0.5, QColor("#f43f5e"));
    visor.setColorAt(1.0, QColor("#fde047"));
    p.setPen(QPen(QColor("#0f172a"), 3.0));
    p.setBrush(visor);
    p.drawRoundedRect(QRectF(cx - headRx * 0.76, headCy - headRy * 0.16, headRx * 1.52, headRy * 0.34), 12, 12);

    // Hair arc
    QPainterPath hair;
    hair.arcMoveTo(QRectF(cx - headRx * 1.05, headCy - headRy * 1.08, headRx * 2.1, headRy * 1.8), 15);
    hair.arcTo(QRectF(cx - headRx * 1.05, headCy - headRy * 1.08, headRx * 2.1, headRy * 1.8), 15, 150);
    hair.closeSubpath();
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#1e1b4b"));
    p.drawPath(hair);
}

} // namespace

GpuRenderer::~GpuRenderer() {
    if (!m_display)
        return;
    if (makeCurrent()) {
        if (m_program) glDeleteProgram(m_program);
        if (m_inputTex) glDeleteTextures(1, &m_inputTex);
        if (m_maskTex) glDeleteTextures(1, &m_maskTex);
        if (m_pingPong[0]) glDeleteTextures(2, m_pingPong);
        if (m_fbo) glDeleteFramebuffers(1, &m_fbo);
        if (m_quadVbo) glDeleteBuffers(1, &m_quadVbo);
        if (m_vao) glDeleteVertexArrays(1, &m_vao);
        doneCurrent();
    }
    if (m_context)
        eglDestroyContext(m_display, m_context);
    if (m_surface)
        eglDestroySurface(m_display, m_surface);
}

bool GpuRenderer::tryCreateOnDisplay(void *candidate) {
    if (candidate == EGL_NO_DISPLAY || !eglInitialize(candidate, nullptr, nullptr))
        return false;

    EGLConfig config = nullptr;
    EGLint count = 0;
    EGLSurface pbuffer = EGL_NO_SURFACE;
    EGLContext created = EGL_NO_CONTEXT;
    const EGLint ctxAttrs[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_NONE};
    const EGLint pbufCfg[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
                              EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE};

    if (eglBindAPI(EGL_OPENGL_ES_API) && eglChooseConfig(candidate, pbufCfg, &config, 1, &count) && count > 0) {
        const EGLint sz[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
        pbuffer = eglCreatePbufferSurface(candidate, config, sz);
        created = eglCreateContext(candidate, config, EGL_NO_CONTEXT, ctxAttrs);
    }
    if (created == EGL_NO_CONTEXT) {
        const EGLint anyCfg[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_NONE};
        if (pbuffer != EGL_NO_SURFACE)
            eglDestroySurface(candidate, pbuffer);
        pbuffer = EGL_NO_SURFACE;
        if (eglChooseConfig(candidate, anyCfg, &config, 1, &count) && count > 0)
            created = eglCreateContext(candidate, config, EGL_NO_CONTEXT, ctxAttrs);
    }
    if (created == EGL_NO_CONTEXT || !eglMakeCurrent(candidate, pbuffer, pbuffer, created)) {
        if (created != EGL_NO_CONTEXT) eglDestroyContext(candidate, created);
        if (pbuffer != EGL_NO_SURFACE) eglDestroySurface(candidate, pbuffer);
        return false;
    }

    m_display = candidate;
    m_context = created;
    m_surface = pbuffer;
    m_gpuName = QString::fromUtf8(reinterpret_cast<const char *>(glGetString(GL_RENDERER)));
    m_software = isSoftwareRenderer(m_gpuName);
    return true;
}

bool GpuRenderer::initialize(QString &error) {
    if (m_ready)
        return true;

    const char *exts = eglQueryString(EGL_NO_DISPLAY, EGL_EXTENSIONS);
    const bool hasDevEnum = exts && std::strstr(exts, "EGL_EXT_device_enumeration") &&
                            std::strstr(exts, "EGL_EXT_platform_device");
    if (hasDevEnum) {
        auto queryDevices = reinterpret_cast<PFNEGLQUERYDEVICESEXTPROC>(eglGetProcAddress("eglQueryDevicesEXT"));
        auto platformDisplay = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
        EGLDeviceEXT devs[16];
        EGLint found = 0;
        if (queryDevices && platformDisplay && queryDevices(16, devs, &found)) {
            for (EGLint i = 0; i < found; ++i) {
                if (!tryCreateOnDisplay(platformDisplay(EGL_PLATFORM_DEVICE_EXT, devs[i], nullptr)))
                    continue;
                if (!m_software)
                    break;
                eglMakeCurrent(m_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
                eglDestroyContext(m_display, m_context);
                if (m_surface) eglDestroySurface(m_display, m_surface);
                m_display = m_context = m_surface = nullptr;
            }
        }
    }

    if (!m_display && !tryCreateOnDisplay(eglGetDisplay(EGL_DEFAULT_DISPLAY))) {
        error = QStringLiteral("Could not create an OpenGL ES 3.0 GPU context (EGL error 0x%1).").arg(eglGetError(), 0, 16);
        return false;
    }

    const float corners[] = {-1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f};
    glGenVertexArrays(1, &m_vao);
    glBindVertexArray(m_vao);
    glGenBuffers(1, &m_quadVbo);
    glBindBuffer(GL_ARRAY_BUFFER, m_quadVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(corners), corners, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);

    glGenTextures(1, &m_inputTex);
    glGenTextures(1, &m_maskTex);
    glGenTextures(2, m_pingPong);
    glGenFramebuffers(1, &m_fbo);

    doneCurrent();
    m_ready = true;
    return true;
}

bool GpuRenderer::makeCurrent() {
    return m_display && eglMakeCurrent(m_display, m_surface, m_surface, m_context);
}

void GpuRenderer::doneCurrent() {
    if (m_display)
        eglMakeCurrent(m_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
}

unsigned GpuRenderer::compileProgram(const QString &effectSource, QString &errorOut) {
    const unsigned vs = compileSingle(GL_VERTEX_SHADER, QByteArray(kVertexShader), errorOut);
    if (!vs)
        return 0;
    const QByteArray fullFrag = QByteArray(kFragmentHead) + effectSource.toUtf8() + QByteArray(kFragmentTail);
    const unsigned fs = compileSingle(GL_FRAGMENT_SHADER, fullFrag, errorOut);
    if (!fs) {
        glDeleteShader(vs);
        return 0;
    }
    const unsigned prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glBindAttribLocation(prog, 0, "corner");
    glLinkProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);

    int linked = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[4096] = {0};
        glGetProgramInfoLog(prog, sizeof(log) - 1, nullptr, log);
        errorOut = QString::fromUtf8(log).trimmed();
        glDeleteProgram(prog);
        return 0;
    }
    return prog;
}

bool GpuRenderer::validateEffect(const QString &effectSource, QString &errorOut) {
    if (!m_ready && !initialize(errorOut))
        return false;
    if (!makeCurrent()) {
        errorOut = QStringLiteral("Could not bind the OpenGL ES 3.0 context.");
        return false;
    }
    const unsigned prog = compileProgram(effectSource, errorOut);
    if (prog)
        glDeleteProgram(prog);
    doneCurrent();
    return prog != 0;
}

void GpuRenderer::resetHistory() {
    m_havePrev = false;
}

void GpuRenderer::ensureTargets(const QSize &size) {
    if (m_targetSize == size)
        return;
    m_targetSize = size;
    m_havePrev = false;
    for (unsigned tex : m_pingPong) {
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size.width(), size.height(), 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
}

QImage GpuRenderer::renderFrame(const QString &effectSource,
                                const QImage &inputPicture,
                                const QImage &personMask,
                                double timeSeconds,
                                float amount,
                                float seed,
                                int whereMode,
                                QString &compileErrorOut) {
    if (inputPicture.isNull())
        return {};
    if (!m_ready && !initialize(compileErrorOut))
        return inputPicture;
    if (!makeCurrent())
        return inputPicture;

    if (m_compiledSource != effectSource) {
        m_compiledSource = effectSource;
        QString err;
        const unsigned nextProg = compileProgram(effectSource, err);
        if (nextProg) {
            if (m_program)
                glDeleteProgram(m_program);
            m_program = nextProg;
            m_lastCompileError.clear();
            m_havePrev = false;
        } else {
            m_lastCompileError = err;
        }
    }
    compileErrorOut = m_lastCompileError;
    if (!m_program) {
        doneCurrent();
        return inputPicture;
    }

    const QImage rgba = inputPicture.format() == QImage::Format_RGBA8888
                            ? inputPicture
                            : inputPicture.convertToFormat(QImage::Format_RGBA8888);
    const QSize sz = rgba.size();
    ensureTargets(sz);
    uploadTexture(m_inputTex, rgba, false);

    const bool useMask = (whereMode != 0) && !personMask.isNull();
    if (useMask) {
        const QImage gray = personMask.format() == QImage::Format_Grayscale8
                                ? personMask
                                : personMask.convertToFormat(QImage::Format_Grayscale8);
        uploadTexture(m_maskTex, gray, true);
    }

    const unsigned outTex = m_pingPong[m_turn];
    const unsigned prevTex = m_havePrev ? m_pingPong[1 - m_turn] : m_inputTex;

    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, outTex, 0);
    glViewport(0, 0, sz.width(), sz.height());
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glBindVertexArray(m_vao);
    glUseProgram(m_program);

    const unsigned units[3] = {m_inputTex, prevTex, m_maskTex};
    const char *names[3] = {"uImage", "uPrevious", "uMask"};
    for (int i = 0; i < 3; ++i) {
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, units[i]);
        glUniform1i(glGetUniformLocation(m_program, names[i]), i);
    }
    glUniform2f(glGetUniformLocation(m_program, "uResolution"), float(sz.width()), float(sz.height()));
    glUniform1f(glGetUniformLocation(m_program, "uTime"), float(std::fmod(timeSeconds, 3600.0)));
    glUniform1f(glGetUniformLocation(m_program, "uAmount"), std::clamp(amount, 0.0f, 1.0f));
    glUniform1f(glGetUniformLocation(m_program, "uSeed"), seed);
    glUniform1i(glGetUniformLocation(m_program, "uWhere"), useMask ? whereMode : 0);

    glDrawArrays(GL_TRIANGLES, 0, 3);
    m_turn = 1 - m_turn;
    m_havePrev = true;

    QImage out(sz, QImage::Format_RGBA8888);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, sz.width(), sz.height(), GL_RGBA, GL_UNSIGNED_BYTE, out.bits());

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glActiveTexture(GL_TEXTURE0);
    doneCurrent();
    return out;
}

QImage GpuRenderer::makeBackdrop(BackdropKind kind, const QSize &size, double timeSeconds) {
    QImage img(size, QImage::Format_RGBA8888);
    if (kind == DarkCanvas) {
        img.fill(QColor("#050507"));
        return img;
    }

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    if (kind == ColorGrid) {
        img.fill(QColor("#11131a"));
        const int cols = 12, rows = 8;
        const double cw = double(size.width()) / cols;
        const double ch = double(size.height()) / rows;
        for (int r = 0; r < rows; ++r) {
            for (int c = 0; c < cols; ++c) {
                const QColor tile = QColor::fromHsvF(std::fmod(double(c) / cols + double(r) * 0.04, 1.0), 0.55,
                                                     ((r + c) % 2 == 0) ? 0.34 : 0.20);
                p.fillRect(QRectF(c * cw, r * ch, cw, ch), tile);
            }
        }
        p.setPen(QPen(QColor(255, 255, 255, 90), 1.5));
        for (int c = 0; c <= cols; ++c)
            p.drawLine(QPointF(c * cw, 0), QPointF(c * cw, size.height()));
        for (int r = 0; r <= rows; ++r)
            p.drawLine(QPointF(0, r * ch), QPointF(size.width(), r * ch));

        const QPointF center(size.width() * 0.5, size.height() * 0.5);
        for (int ring = 1; ring <= 3; ++ring) {
            p.setPen(QPen(QColor(255, 255, 255, 160), 2.0));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(center, size.height() * 0.11 * ring, size.height() * 0.11 * ring);
        }
        return img;
    }

    // StudioPortrait: animated twilight studio room + moving subject
    QLinearGradient bg(0, 0, size.width(), size.height());
    bg.setColorAt(0.0, QColor("#0f172a"));
    bg.setColorAt(0.5, QColor("#1e1b4b"));
    bg.setColorAt(1.0, QColor("#311042"));
    p.fillRect(img.rect(), bg);

    // Soft floating studio lights behind subject
    for (int i = 0; i < 3; ++i) {
        const double phase = timeSeconds * (0.45 + i * 0.2) + i * 2.1;
        const QPointF orb(size.width() * (0.25 + 0.25 * i) + std::sin(phase) * size.width() * 0.08,
                          size.height() * (0.28 + 0.14 * (i % 2)) + std::cos(phase * 0.8) * size.height() * 0.06);
        const double rad = size.height() * 0.28;
        QRadialGradient glow(orb, rad);
        const QColor c = (i == 0) ? QColor(56, 189, 248, 95)
                       : (i == 1) ? QColor(244, 114, 182, 95)
                                  : QColor(250, 204, 21, 80);
        glow.setColorAt(0.0, c);
        glow.setColorAt(1.0, QColor(0, 0, 0, 0));
        p.setPen(Qt::NoPen);
        p.setBrush(glow);
        p.drawEllipse(orb, rad, rad);
    }

    drawSubjectSilhouette(p, size, timeSeconds, false);
    return img;
}

QImage GpuRenderer::makePortraitMask(const QSize &size, double timeSeconds) {
    QImage mask(size, QImage::Format_Grayscale8);
    mask.fill(0);
    QPainter p(&mask);
    p.setRenderHint(QPainter::Antialiasing, true);
    drawSubjectSilhouette(p, size, timeSeconds, true);
    return mask;
}
