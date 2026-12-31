pragma ComponentBehavior: Bound
import QtQuick
import RoyalGameOfUr

Window {
    id: root
    width: 1280
    height: 760
    minimumWidth: 900
    minimumHeight: 600
    visible: true
    title: qsTr("The Royal Game of Ur")
    color: "#201711"

    MatchController {
        id: controller
    }

    Item {
        id: keyRoot
        anchors.fill: parent
        focus: true

        BoardScene {
            id: boardScene
            anchors.fill: parent
            match: controller
        }

        HudOverlay {
            id: hud
            match: controller
            cameraPreset: boardScene.cameraPreset
            onPresetRequested: function(preset) { boardScene.setPreset(preset) }
            onOpenRules: rulesModal.open = true
        }

        TitleOverlay {
            id: titleOverlay
            anchors.fill: parent
            match: controller
            onOpenRules: rulesModal.open = true
            onInspectSet: {
                boardScene.setPreset("inspect")
                controller.enterInspectFromTitle()
            }
        }

        RulesModal {
            id: rulesModal
            onClosed: open = false
        }

        Keys.onPressed: function(event) {
            if (rulesModal.open) {
                if (event.key === Qt.Key_Escape || event.key === Qt.Key_Return || event.key === Qt.Key_Space) {
                    rulesModal.open = false
                    event.accepted = true
                }
                return
            }

            if (boardScene.openingIntroActive) {
                boardScene.skipOpening()
            }

            if (controller.isRolling) {
                if (event.key === Qt.Key_Space || event.key === Qt.Key_Return
                    || event.key === Qt.Key_Enter || event.key === Qt.Key_Escape) {
                    controller.skipDiceAnimation()
                    event.accepted = true
                }
                return
            }

            if (controller.inTitleScreen)
                return

            if (event.key === Qt.Key_Space || event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                if (controller.canRoll) {
                    controller.rollDice()
                } else if (controller.selectedFrom >= 0) {
                    controller.confirmSelectedMove()
                } else if (controller.phase === 2 && controller.humanTurn) {
                    controller.cycleSelection(1)
                }
                event.accepted = true
            } else if (event.key === Qt.Key_Tab || event.key === Qt.Key_Right) {
                controller.cycleSelection(1)
                event.accepted = true
            } else if (event.key === Qt.Key_Backtab || event.key === Qt.Key_Left) {
                controller.cycleSelection(-1)
                event.accepted = true
            } else if (event.key === Qt.Key_H) {
                controller.requestHint()
                event.accepted = true
            } else if (event.key === Qt.Key_V) {
                if (boardScene.cameraPreset === "table")
                    boardScene.setPreset("overhead")
                else if (boardScene.cameraPreset === "overhead")
                    boardScene.setPreset("inspect")
                else
                    boardScene.setPreset("table")
                event.accepted = true
            } else if (event.key === Qt.Key_Escape) {
                if (controller.selectedFrom >= 0) {
                    controller.clearSelection()
                } else if (hud.settingsOpen) {
                    hud.settingsOpen = false
                } else {
                    controller.returnToTitle()
                }
                event.accepted = true
            } else if (event.key >= Qt.Key_1 && event.key <= Qt.Key_7) {
                controller.selectLegalMoveIndex(event.key - Qt.Key_1)
                event.accepted = true
            }
        }
    }
}
