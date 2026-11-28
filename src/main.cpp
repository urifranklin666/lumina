// Lumina — visual GLSL ES 3.0 shader studio for non-coders and SnapKam.

#include "backend.h"
#include "cli.h"
#include "previewitem.h"
#include "theme.h"
#include "translator.h"

#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>

int main(int argc, char *argv[]) {
    const bool headlessCli = Cli::isCliInvocation(argc, argv);
    if (headlessCli)
        qputenv("QT_QPA_PLATFORM", "offscreen");

    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("lumina"));
    app.setApplicationVersion(QStringLiteral("0.1.0"));

    if (headlessCli)
        return Cli::run(app.arguments());

    // Matches the Wayland app_id and launcher icon to lumina.desktop.
    app.setDesktopFileName(QStringLiteral("lumina"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("lumina")));

    QQuickStyle::setStyle(QStringLiteral("Material"));
    qmlRegisterType<PreviewItem>("Lumina", 1, 0, "PreviewItem");

    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Backend backend;

    // Optional file path passed directly (`lumina effect.glsl` or `lumina open effect.glsl`).
    const QStringList args = app.arguments();
    for (int i = 1; i < args.size(); ++i) {
        if (args.at(i) == QLatin1String("open"))
            continue;
        if (!args.at(i).startsWith('-')) {
            backend.openFileArgument(args.at(i));
            break;
        }
    }

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty(QStringLiteral("translator"), &translator);
    engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
    engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
    engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return 1;

    return app.exec();
}
