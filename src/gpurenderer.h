#pragma once

#include <QImage>
#include <QMutex>
#include <QSize>
#include <QString>

// Headless EGL + OpenGL ES 3.0 renderer using the exact shader wrapper
// (`fragmentHead` + effect source + `fragmentTail`) as SnapKam's EffectStage,
// including ping-pong previous-frame feedback (`prev(uv)`) and person masks.
class GpuRenderer {
public:
    enum BackdropKind {
        StudioPortrait = 0,
        ColorGrid = 1,
        DarkCanvas = 2,
        CustomPicture = 3
    };

    GpuRenderer() = default;
    ~GpuRenderer();
    GpuRenderer(const GpuRenderer &) = delete;
    GpuRenderer &operator=(const GpuRenderer &) = delete;

    bool initialize(QString &error);
    bool isReady() const { return m_ready; }
    QString gpuName() const { return m_gpuName; }

    // Compiles a SnapKam-format effect (`vec3 effect(vec2 uv)`) and returns true when valid.
    bool validateEffect(const QString &effectSource, QString &errorOut);

    void resetHistory();
    QImage renderFrame(const QString &effectSource,
                       const QImage &inputPicture,
                       const QImage &personMask,
                       double timeSeconds,
                       float amount,
                       float seed,
                       int whereMode,
                       QString &compileErrorOut);

    // Built-in backdrop & synthetic person-mask generators so effects can be
    // previewed with trails, warps, and Person/Background masking without a camera.
    static QImage makeBackdrop(BackdropKind kind, const QSize &size, double timeSeconds);
    static QImage makePortraitMask(const QSize &size, double timeSeconds);

private:
    bool tryCreateOnDisplay(void *eglDisplay);
    bool makeCurrent();
    void doneCurrent();
    unsigned compileProgram(const QString &effectSource, QString &errorOut);
    void ensureTargets(const QSize &size);

    void *m_display = nullptr;
    void *m_context = nullptr;
    void *m_surface = nullptr;
    QString m_gpuName;
    bool m_software = false;
    bool m_ready = false;

    unsigned m_vao = 0;
    unsigned m_quadVbo = 0;
    unsigned m_fbo = 0;
    unsigned m_inputTex = 0;
    unsigned m_maskTex = 0;
    unsigned m_pingPong[2] = {0, 0};
    int m_turn = 0;
    bool m_havePrev = false;
    QSize m_targetSize;

    QString m_compiledSource;
    unsigned m_program = 0;
    QString m_lastCompileError;
};
