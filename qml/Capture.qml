pragma ComponentBehavior: Bound
import QtQuick
import RoyalGameOfUr

// Use the fixed preview pieces without starting or saving a match.
Window {
    flags: Qt.Tool | Qt.WindowDoesNotAcceptFocus | Qt.FramelessWindowHint
    // BoardScene follows the controller when settings change during a roll.
    property alias graphicsQuality: controller.graphicsQuality
    property alias setting: controller.environmentSetting
    property string preset: "table"
    onPresetChanged: board.setPreset(preset)

    MatchController {
        id: controller
        reducedMotion: true
    }

    BoardScene {
        id: board
        anchors.fill: parent
        match: controller
        enabled: false
    }
}
