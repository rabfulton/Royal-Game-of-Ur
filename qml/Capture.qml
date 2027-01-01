pragma ComponentBehavior: Bound
import QtQuick
import RoyalGameOfUr

// Use the fixed preview pieces without starting or saving a match.
Window {
    id: captureWindow
    flags: Qt.Tool | Qt.WindowDoesNotAcceptFocus | Qt.FramelessWindowHint
    // BoardScene follows the controller when settings change during a roll.
    property alias graphicsQuality: controller.graphicsQuality
    property alias setting: controller.environmentSetting
    property string preset: "table"
    property bool staticCapture: true
    onPresetChanged: board.setPreset(preset)

    MatchController {
        id: controller
    }

    BoardScene {
        id: board
        anchors.fill: parent
        match: controller
        staticCapture: captureWindow.staticCapture
        enabled: false
    }
}
