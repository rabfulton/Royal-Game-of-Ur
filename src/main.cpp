#include "capture.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QTimer>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("RoyalGameOfUr"));
    QCoreApplication::setOrganizationName(QStringLiteral("RoyalGameOfUr"));

    const auto arguments = app.arguments().mid(1);
    if (arguments.value(0) == "--capture" || arguments.value(0) == "--capture-grid")
        return captureScene(arguments);

    QQmlApplicationEngine engine;
    engine.loadFromModule("RoyalGameOfUr", "Main");
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    if (!window)
        return 1;

    if (app.arguments().contains("--smoke-test")) {
        if (!QSGRendererInterface::isApiRhiBased(window->rendererInterface()->graphicsApi()))
            return 3;
        // Exercise the graphics backend and deployed QML imports on the runner.
        QObject::connect(window, &QQuickWindow::frameSwapped, &app,
                         &QCoreApplication::quit, Qt::QueuedConnection);
        QTimer::singleShot(15000, &app, [] { QCoreApplication::exit(2); });
        window->update();
    }
    return app.exec();
}
