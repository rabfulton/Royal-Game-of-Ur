#include "capture.h"

#include <QByteArrayView>
#include <QCoreApplication>
#include <QDebug>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QTimer>

#include <cstdio>

#ifdef UR_INTEL_PROFILE
int profileIntel(const QStringList &arguments);
#endif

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
        std::fprintf(stderr, "[smoke-test] starting\n");
        std::fflush(stderr);
    }

    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("RoyalGameOfUr"));
    QCoreApplication::setOrganizationName(QStringLiteral("RoyalGameOfUr"));
    QGuiApplication::setDesktopFileName(QStringLiteral("royal-game-of-ur"));
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/royal-game-of-ur.png")));

    const auto arguments = app.arguments().mid(1);
#ifdef UR_INTEL_PROFILE
    if (arguments.value(0) == "--profile-intel")
        return profileIntel(arguments.mid(1));
#endif
    if (arguments.value(0) == "--capture" || arguments.value(0) == "--capture-grid"
        || arguments.value(0) == "--benchmark")
        return captureScene(arguments);

    QQmlApplicationEngine engine;
    engine.loadFromModule("RoyalGameOfUr", "Main");
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    if (!window) {
        std::fprintf(stderr, "[smoke-test] failed to load Main QML window\n");
        std::fflush(stderr);
        return 1;
    }

    if (smokeTest) {
        const auto api = window->rendererInterface()->graphicsApi();
        std::fprintf(stderr, "[smoke-test] loaded window, graphicsApi=%d\n", static_cast<int>(api));
        std::fflush(stderr);
        if (!QSGRendererInterface::isApiRhiBased(api)) {
            std::fprintf(stderr, "[smoke-test] non-RHI graphics backend\n");
            std::fflush(stderr);
            return 3;
        }
        // Keep the smoke-test viewport compact for CPU software renderers (WARP / llvmpipe)
        // while still exercising deployed QML imports, embedded assets and the RHI pipeline.
        window->setMinimumSize(QSize(320, 200));
        window->resize(480, 300);
        QObject::connect(window, &QQuickWindow::frameSwapped, &app, [&app] {
            std::fprintf(stderr, "[smoke-test] frameSwapped\n");
            std::fflush(stderr);
            app.quit();
        }, Qt::QueuedConnection);
        QTimer::singleShot(45000, &app, [] {
            std::fprintf(stderr, "[smoke-test] timed out waiting for first rendered frame\n");
            std::fflush(stderr);
            QCoreApplication::exit(2);
        });
        window->update();
    }
    return app.exec();
}
