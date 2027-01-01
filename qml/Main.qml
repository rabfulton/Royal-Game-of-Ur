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

    readonly property bool fullscreen: visibility === Window.FullScreen
    property bool wasMaximized: false
    function toggleFullscreen() {
        if (fullscreen) {
            if (wasMaximized)
                showMaximized()
            else
                showNormal()
        } else {
            wasMaximized = visibility === Window.Maximized
            showFullScreen()
        }
    }

    Shortcut {
        sequence: "F11"
        autoRepeat: false
        onActivated: root.toggleFullscreen()
    }

    MatchController {
        id: controller
    }

    Item {
        id: keyRoot
        anchors.fill: parent
        focus: true

        BoardScene {
            id: boardScene
            enabled: !rulesModal.open && !hud.settingsOpen && !boardScene.finished
            onFinishedChanged: {
                if (finished) {
                    hud.settingsOpen = false
                    rulesModal.open = false
                }
            }
            uiScale: interfaceLayer.scale
            anchors.fill: parent
            match: controller
        }

        // Scale text, panel geometry and hit areas together in Qt logical pixels.
        Item {
            id: interfaceLayer
            transformOrigin: Item.TopLeft
            scale: Math.max(0.95, Math.min(keyRoot.width / 1280, keyRoot.height / 760))
            width: keyRoot.width / scale
            height: keyRoot.height / scale

            HudOverlay {
                id: hud
                fullscreen: root.fullscreen
                onToggleFullscreen: root.toggleFullscreen()
                victoryOpacity: boardScene.victoryOpacity
                victoryCloseup: boardScene.victoryProgress > 0
                enabled: !boardScene.victoryRunning
                match: controller
                cameraPreset: boardScene.cameraPreset
                onPresetRequested: function(preset) { boardScene.setPreset(preset) }
                onOpenRules: rulesModal.open = true
            }

            TitleOverlay {
                id: titleOverlay
                fullscreen: root.fullscreen
                onToggleFullscreen: root.toggleFullscreen()
                anchors.fill: parent
                match: controller
                onOpenRules: rulesModal.open = true
                onInspectSet: {
                    boardScene.setPreset("inspect")
                    controller.enterInspectFromTitle()
                }
                onQuitRequested: root.close()
            }

            RulesModal {
                id: rulesModal
                defaultMasters: controller.mastersRules
                onClosed: open = false
            }

            Shortcut {
                sequence: "F3"
                onActivated: stats.visible = !stats.visible
            }

            Rectangle {
                id: stats
                visible: false
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.leftMargin: 14
                anchors.topMargin: controller.inTitleScreen ? 14 : 78
                width: timing.implicitWidth + 22
                height: timing.implicitHeight + 12
                radius: 5
                color: "#ed211812"
                border.color: "#8a6b45"

                Text {
                    id: timing
                    anchors.centerIn: parent
                    color: "#f2e4ca"
                    font.pixelSize: 14
                    text: stats.visible ? boardScene.renderStats.fps + " FPS   ·   "
                                          + boardScene.renderStats.frameTime.toFixed(2) + " ms" : ""
                }
            }
        }

        MouseArea {
            anchors.fill: parent
            visible: boardScene.victoryRunning
            onClicked: boardScene.skipVictory()
        }

        Keys.onPressed: function(event) {
            if (boardScene.victoryRunning) {
                boardScene.skipVictory()
                event.accepted = true
                return
            }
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

            if (controller.isRolling || controller.moveAnimating) {
                if (event.key === Qt.Key_Space || event.key === Qt.Key_Return
                    || event.key === Qt.Key_Enter || event.key === Qt.Key_Escape) {
                    if (controller.moveAnimating)
                        controller.skipMoveAnimation()
                    else
                        controller.skipDiceAnimation()
                    event.accepted = true
                }
                return
            }

            if (controller.inTitleScreen) {
                if (event.key === Qt.Key_Escape) {
                    root.close()
                    event.accepted = true
                }
                return
            }

            if (event.key === Qt.Key_Escape && boardScene.cameraMoving) {
                boardScene.finishCameraMotion()
                event.accepted = true
                return
            }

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
