#include "capture.h"

#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QPainter>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QTimer>

namespace {

// Order matches MatchController::EnvironmentSetting and the in-game camera buttons.
const QStringList settings{"courtyard", "terrace", "dusk", "lamplit", "museum"};
const QStringList qualities{"low", "medium", "high"};
const QStringList presets{"table", "overhead", "inspect"};

bool savePng(const QImage &image, const QString &path)
{
    if (image.isNull() || !QDir().mkpath(QFileInfo(path).absolutePath()) || !image.save(path, "PNG")) {
        qCritical() << "Cannot write capture to" << path;
        return false;
    }
    qInfo().noquote() << path;
    return true;
}

} // namespace

int captureScene(const QStringList &arguments)
{
    const bool grid = arguments.first() == "--capture-grid";
    const int qualityIndex = grid ? 2 : 4;
    const int quality = qualities.indexOf(arguments.value(qualityIndex, "medium"));
    const auto dimensions = arguments.value(qualityIndex + 1, "1920x1080").split('x');
    const QSize pixels(dimensions.value(0).toInt(), dimensions.value(1).toInt());
    if (quality < 0 || arguments.size() > qualityIndex + 2 || dimensions.size() != 2
        || pixels.isEmpty() || (!grid && (arguments.size() < 4 || !settings.contains(arguments[1])
                                          || !presets.contains(arguments[2])))) {
        qCritical().noquote() << "Usage: --capture <" + settings.join('|') + "> <"
                                  + presets.join('|') + "> <out.png> [low|medium|high] [WIDTHxHEIGHT]\n"
                                    "       --capture-grid [directory] [low|medium|high] [WIDTHxHEIGHT]";
        return 2;
    }

    qputenv("UR_NO_AUDIO", "1");
    qputenv("UR_NO_SETTINGS", "1");
    QQmlApplicationEngine engine;
    engine.loadFromModule("RoyalGameOfUr", "Capture");
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    if (!window)
        return 1;

    if (!QSGRendererInterface::isApiRhiBased(window->rendererInterface()->graphicsApi())) {
        qCritical() << "Capture requires a Qt Quick 3D rendering backend";
        return 3;
    }
    window->setProperty("graphicsQuality", quality);
    window->resize(pixels / window->devicePixelRatio());
    window->show();
    auto render = [window, pixels](int row, const QString &preset) {
        window->setProperty("setting", row);
        window->setProperty("preset", preset);
        // Wait for the scene graph to sync and present the new View3D texture.
        QEventLoop loop;
        int frames = 0;
        QObject::connect(window, &QQuickWindow::frameSwapped, &loop, [&] {
            if (++frames == 3)
                loop.quit();
            else
                window->update();
        }, Qt::QueuedConnection);
        QTimer::singleShot(15000, &loop, [&] { loop.exit(1); });
        window->update();
        if (loop.exec() != 0 || frames < 3) {
            qCritical() << "No completed frame for" << settings[row] << preset;
            return QImage{};
        }
        const QImage image = window->grabWindow();
        // Fractional desktop scaling can round the framebuffer by a pixel.
        if (image.isNull() || qAbs(image.width() - pixels.width()) > 2
            || qAbs(image.height() - pixels.height()) > 2) {
            qCritical() << "Requested" << pixels << "but the display produced" << image.size();
            return QImage{};
        }
        return image.scaled(pixels, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    };
    if (!grid)
        return savePng(render(settings.indexOf(arguments[1]), arguments[2]), arguments[3]) ? 0 : 1;

    const QDir output(arguments.value(1, "screenshots"));
    constexpr int width = 640;
    const int height = qBound(1, qRound(double(width) * pixels.height() / pixels.width()), 1280);
    constexpr int caption = 30;
    QImage sheet(width * presets.size(), (height + caption) * settings.size(), QImage::Format_RGB32);
    sheet.fill(QColor("#201711"));
    QPainter painter(&sheet);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.setPen(QColor("#f2e4ca"));
    QFont font = painter.font();
    font.setPixelSize(16);
    painter.setFont(font);
    for (int row = 0; row < settings.size(); ++row) {
        for (int col = 0; col < presets.size(); ++col) {
            const auto image = render(row, presets[col]);
            const auto name = settings[row] + "-" + presets[col] + ".png";
            if (!savePng(image, output.filePath(name)))
                return 1;
            const int x = col * width;
            const int y = row * (height + caption);
            painter.drawText(x + 12, y + 21, settings[row] + "  /  " + presets[col]);
            const QRect cell(x, y + caption, width, height);
            QRect target(QPoint(), image.size().scaled(cell.size(), Qt::KeepAspectRatio));
            target.moveCenter(cell.center());
            painter.drawImage(target, image);
        }
    }
    painter.end();
    return savePng(sheet, output.filePath("grid.png")) ? 0 : 1;
}
