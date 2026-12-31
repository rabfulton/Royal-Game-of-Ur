#include "capture.h"

#include <QByteArrayView>
#include <QCoreApplication>
#include <QDebug>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QTimer>

int main(int argc, char *argv[])
{
    bool smokeTest = false;
    for (int i = 1; i < argc; ++i) {
        if (QByteArrayView(argv[i]) == "--smoke-test")
            smokeTest = true;
    }
    if (smokeTest) {
        qputenv("UR_NO_AUDIO", "1");
        qputenv("UR_NO_SETTINGS", "1");
        qputenv("UR_SMOKE_TEST", "1");
    }

    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("RoyalGameOfUr"));
    QCoreApplication::setOrganizationName(QStringLiteral("RoyalGameOfUr"));

    const auto arguments = app.arguments().mid(1);
    if (arguments.value(0) == "--capture" || arguments.value(0) == "--capture-grid")
        return captureScene(arguments);

    QQmlApplicationEngine engine;
    engine.loadFromModule("RoyalGameOfUr", "Main");
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    if (!window) {
        qCritical() << "Failed to load Main QML window";
        return 1;
    }

    if (smokeTest) {
        const auto api = window->rendererInterface()->graphicsApi();
        if (!QSGRendererInterface::isApiRhiBased(api)) {
            qCritical() << "Smoke test requires an RHI graphics backend, got" << api;
            return 3;
        }
        // Keep the smoke-test viewport compact for CPU software renderers (WARP / llvmpipe)
        // while still exercising deployed QML imports, embedded assets and the RHI pipeline.
        window->setMinimumSize(QSize(320, 200));
        window->resize(480, 300);
        QObject::connect(window, &QQuickWindow::frameSwapped, &app,
                         &QCoreApplication::quit, Qt::QueuedConnection);
        QTimer::singleShot(45000, &app, [] {
            qCritical() << "Smoke test timed out waiting for first rendered frame";
            QCoreApplication::exit(2);
        });
        window->update();
    }
    return app.exec();
}
