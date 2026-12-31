#include "presentation/match_controller.h"
#include <QQuickGraphicsConfiguration>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickRenderControl>
#include <QQuickRenderTarget>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QVulkanInstance>
#include <rhi/qrhi.h>
#include <memory>

// Render to a texture, never to a swapchain. Mesa INTEL_MEASURE records draws
// in command-buffer batches even when no frames are presented.
int profileIntel(const QStringList &arguments)
{
    const QStringList qualities{"low", "medium"};
    const int quality = qualities.indexOf(arguments.value(0));
    const QString camera = arguments.value(1);
    const bool dynamicOnly = arguments.value(2) == "--dynamic-only";
    if (quality < 0 || (camera != "table" && camera != "cinematic") ||
        arguments.size() != (dynamicOnly ? 3 : 2)) {
        qCritical() << "Usage: --profile-intel low|medium table|cinematic [--dynamic-only]";
        return 1;
    }
    qputenv("UR_NO_AUDIO", "1");
    qputenv("UR_NO_SETTINGS", "1");
    QTemporaryDir saves;
    if (!saves.isValid())
        return 1;
    const QSize size(1920, 1080);
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Vulkan);
    QVulkanInstance vk;
    vk.setApiVersion(QVersionNumber(1, 2));
    if (!vk.create())
        return 2;
    QQuickRenderControl control;
    QQuickWindow window(&control);
    window.setVulkanInstance(&vk);
    QQuickGraphicsConfiguration graphics;
    graphics.setAutomaticPipelineCache(false);
    window.setGraphicsConfiguration(graphics);
    window.resize(size);
    if (!control.initialize())
        return 3;
    QRhi *rhi = control.rhi();
    const auto info = rhi->driverInfo();
    qInfo() << info.deviceName << info.vendorId << info.deviceId;
    if (rhi->backend() != QRhi::Vulkan || info.vendorId != 0x8086 || info.deviceId != 0x9bc6) {
        qCritical() << "Expected Intel UHD P630 on Vulkan";
        return 4;
    }
    std::unique_ptr<QRhiTexture> tex(
        rhi->newTexture(QRhiTexture::RGBA8, size, 1, QRhiTexture::RenderTarget));
    std::unique_ptr<QRhiRenderBuffer> depth(rhi->newRenderBuffer(QRhiRenderBuffer::DepthStencil, size));
    if (!tex->create() || !depth->create())
        return 5;
    QRhiTextureRenderTargetDescription desc(QRhiColorAttachment(tex.get()), depth.get());
    std::unique_ptr<QRhiTextureRenderTarget> rt(rhi->newTextureRenderTarget(desc));
    std::unique_ptr<QRhiRenderPassDescriptor> pass(rt->newCompatibleRenderPassDescriptor());
    rt->setRenderPassDescriptor(pass.get());
    if (!rt->create())
        return 6;
    window.setRenderTarget(QQuickRenderTarget::fromRhiRenderTarget(rt.get()));
    QQmlEngine engine;
    MatchController match;
    match.setSaveDirectory(saves.path());
    match.setGraphicsQuality(quality);
    match.setFlipBoardTwoPlayer(false);
    match.setReducedMotion(false);
    match.setDiceCameraMode(camera == "cinematic" ? MatchController::DiceCamEveryRoll
                                                  : MatchController::DiceCamOff);
    match.startTwoPlayers();
    QQmlComponent component(&engine);
    component.loadFromModule("RoyalGameOfUr", "BoardScene");
    std::unique_ptr<QObject> scene(
        component.createWithInitialProperties({{"match", QVariant::fromValue(&match)},
                                               {"openingIntroActive", false},
                                               {"width", size.width()},
                                               {"height", size.height()}}));
    auto *board = qobject_cast<QQuickItem *>(scene.get());
    if (!board) {
        qWarning() << component.errors();
        return 7;
    }
    board->setParentItem(window.contentItem());
    // Model the geometry savings only. No lightmap is sampled in this experiment.
    if (dynamicOnly) {
        for (auto *object : board->findChildren<QObject *>()) {
            if (!object->property("castsShadows").toBool())
                continue;
            auto *geometry = object->property("geometry").value<QObject *>();
            if (!geometry)
                continue;
            const QString asset = geometry->property("asset").toString();
            if (asset != "Die" && asset != "Counter" && !asset.isEmpty()) {
                qInfo() << "Omitting static caster" << asset;
                object->setProperty("castsShadows", false);
            }
        }
    }
    // Keep time deterministic without a window animation driver. The first
    // six frames warm the resource caches, then trace a second of rolling.
    match.rollDice();
    for (int frame = 0; frame < 66; ++frame) {
        match.stepDiceFrame(1.0f / 60);
        if (!match.isRolling() || board->property("graphicsQuality").toInt() != quality) {
            qCritical() << "Unexpected benchmark state at frame" << frame;
            return 8;
        }
        control.polishItems();
        control.beginFrame();
        control.sync();
        control.render();
        control.endFrame();
    }
    control.invalidate();
    window.setRenderTarget({});
    rt.reset();
    return 0;
}
