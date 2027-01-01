pragma ComponentBehavior: Bound
import QtQuick
import RoyalGameOfUr

Item {
    id: hudRoot

    required property MatchController match
    required property string cameraPreset
    required property bool fullscreen
    required property real victoryOpacity
    required property bool victoryCloseup
    signal toggleFullscreen()
    signal presetRequested(string preset)
    signal openRules()

    property bool settingsOpen: false

    visible: !match.inTitleScreen
    anchors.fill: parent

    // --- Top Bar: Scoreboard + Turn + Camera & Menu ---
    Rectangle {
        id: topBar
        visible: hudRoot.match.phase !== 3
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 14
        height: 54
        radius: 9
        color: "#d81f1610"
        border.color: "#5c4632"
        border.width: 1

        Row {
            anchors.left: parent.left
            anchors.leftMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            spacing: 14

            // Light Shell (Lower) tally
            PlayerBadge {
                label: hudRoot.match.vsComputer ? qsTr("You · Light Shell") : qsTr("Light Shell")
                isLight: true
                active: hudRoot.match.activeSide === 1 && hudRoot.match.phase !== 3
                homeCount: hudRoot.match.lowerFinished
                reserveCount: hudRoot.match.lowerReserve
            }

            Rectangle { width: 1; height: 28; color: "#44c9a15a"; anchors.verticalCenter: parent.verticalCenter }

            // Dark Shale (Upper) tally
            PlayerBadge {
                label: hudRoot.match.vsComputer
                       ? qsTr("%1 · Dark Shale").arg(["Novice", "Apprentice", "Scribe", "Master"][hudRoot.match.difficulty])
                       : qsTr("Dark Shale")
                isLight: false
                active: hudRoot.match.activeSide === 0 && hudRoot.match.phase !== 3
                homeCount: hudRoot.match.upperFinished
                reserveCount: hudRoot.match.upperReserve
            }
        }

        // Right-side controls: Camera presets + Rules + Settings + Menu
        Row {
            anchors.right: parent.right
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            spacing: 6

            Repeater {
                model: [
                    { key: "table", label: qsTr("Table") },
                    { key: "overhead", label: qsTr("Overhead") },
                    { key: "inspect", label: qsTr("Inspect") }
                ]
                delegate: HudChip {
                    required property var modelData
                    label: modelData.label
                    selected: hudRoot.cameraPreset === modelData.key
                    onClicked: hudRoot.presetRequested(modelData.key)
                }
            }

            Rectangle { width: 1; height: 22; color: "#44c9a15a"; anchors.verticalCenter: parent.verticalCenter }

            HudChip {
                label: qsTr("Rules")
                onClicked: hudRoot.openRules()
            }
            HudChip {
                label: qsTr("Settings")
                selected: hudRoot.settingsOpen
                onClicked: hudRoot.settingsOpen = !hudRoot.settingsOpen
            }
            HudChip {
                label: qsTr("Menu")
                onClicked: {
                    hudRoot.settingsOpen = false
                    hudRoot.match.returnToTitle()
                }
            }
        }
    }

    // Click-outside backdrop to dismiss Settings cleanly.
    MouseArea {
        visible: hudRoot.settingsOpen
        anchors.fill: parent
        onClicked: hudRoot.settingsOpen = false
    }

    // --- Settings Popover ---
    Rectangle {
        z: 1
        visible: hudRoot.settingsOpen
        anchors.top: topBar.bottom
        anchors.topMargin: 8
        anchors.right: topBar.right
        width: 310
        height: settingsCol.implicitHeight + 28
        radius: 8
        color: "#ee211812"
        border.color: "#8a6b45"
        border.width: 1

        MouseArea { anchors.fill: parent }

        Column {
            id: settingsCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 14
            spacing: 8

            Text {
                text: qsTr("Table & Surroundings")
                color: "#f2e4ca"
                font.pixelSize: 14
                font.weight: Font.DemiBold
            }

            // Surroundings selector (4 Nano Banana 360° backdrops + Museum)
            Column {
                width: parent.width
                spacing: 5
                Text { text: qsTr("Surroundings"); color: "#bda991"; font.pixelSize: 12 }
                Grid {
                    width: parent.width
                    columns: 3
                    spacing: 5
                    Repeater {
                        model: [qsTr("Courtyard"), qsTr("Terrace"), qsTr("Dusk"), qsTr("Lamplit"), qsTr("Museum")]
                        delegate: HudChip {
                            required property string modelData
                            required property int index
                            width: (parent.width - 10) / 3
                            label: modelData
                            selected: hudRoot.match.environmentSetting === index
                            onClicked: hudRoot.match.environmentSetting = index
                        }
                    }
                }
            }

            Row {
                width: parent.width
                spacing: 5
                Text {
                    width: 65
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Graphics")
                    color: "#dfd1bc"
                    font.pixelSize: 12
                }
                Repeater {
                    model: [qsTr("Low"), qsTr("Medium"), qsTr("High")]
                    delegate: HudChip {
                        required property string modelData
                        required property int index
                        width: (parent.width - 80) / 3
                        label: modelData
                        selected: hudRoot.match.graphicsQuality === index
                        onClicked: hudRoot.match.graphicsQuality = index
                    }
                }
            }

            ToggleRow {
                width: parent.width
                label: qsTr("Carved 3D board mesh")
                checked: hudRoot.match.detailedBoardMesh
                onToggled: hudRoot.match.detailedBoardMesh = !hudRoot.match.detailedBoardMesh
            }

            ToggleRow {
                width: parent.width
                label: qsTr("Fullscreen (F11)")
                checked: hudRoot.fullscreen
                onToggled: hudRoot.toggleFullscreen()
            }

            // Board finish: Well-Played (weathered patina) vs Royal Workshop (fresh inlay)
            Column {
                width: parent.width
                spacing: 5
                Text { text: qsTr("Board Finish"); color: "#bda991"; font.pixelSize: 12 }
                Row {
                    width: parent.width
                    spacing: 6
                    HudChip {
                        width: (parent.width - 6) / 2
                        label: qsTr("Well-Played")
                        selected: hudRoot.match.weatheredBoard
                        onClicked: hudRoot.match.weatheredBoard = true
                    }
                    HudChip {
                        width: (parent.width - 6) / 2
                        label: qsTr("Royal Workshop")
                        selected: !hudRoot.match.weatheredBoard
                        onClicked: hudRoot.match.weatheredBoard = false
                    }
                }
            }

            // Dice camera mode
            Column {
                width: parent.width
                spacing: 5
                Text { text: qsTr("Dice Camera"); color: "#bda991"; font.pixelSize: 12 }
                Row {
                    width: parent.width
                    spacing: 5
                    Repeater {
                        model: [qsTr("Every Roll"), qsTr("First Roll"), qsTr("Off")]
                        delegate: HudChip {
                            required property string modelData
                            required property int index
                            width: (parent.width - 10) / 3
                            label: modelData
                            selected: hudRoot.match.diceCameraMode === index
                            onClicked: hudRoot.match.diceCameraMode = index
                        }
                    }
                }
            }

            Row {
                width: parent.width
                spacing: 5
                Text {
                    width: 65
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Music")
                    color: "#dfd1bc"
                    font.pixelSize: 12
                }
                Repeater {
                    model: [qsTr("Off"), qsTr("Soft"), qsTr("Full")]
                    delegate: HudChip {
                        required property string modelData
                        required property int index
                        readonly property real gain: [0, 0.45, 0.85][index]
                        width: (parent.width - 80) / 3
                        label: modelData
                        selected: Math.abs(hudRoot.match.musicVolume - gain) < 0.01
                        onClicked: hudRoot.match.musicVolume = gain
                    }
                }
            }

            ToggleRow {
                width: parent.width
                label: qsTr("Board & dice sound effects")
                checked: !hudRoot.match.soundMuted
                onToggled: hudRoot.match.soundMuted = !hudRoot.match.soundMuted
            }

            ToggleRow {
                width: parent.width
                label: qsTr("Show route stepping-stones")
                checked: hudRoot.match.showRouteHints
                onToggled: hudRoot.match.showRouteHints = !hudRoot.match.showRouteHints
            }

            ToggleRow {
                width: parent.width
                label: qsTr("Fast counter moves")
                checked: hudRoot.match.fastMoves
                onToggled: hudRoot.match.fastMoves = !hudRoot.match.fastMoves
            }

            ToggleRow {
                width: parent.width
                label: qsTr("Reduced motion (fixed camera)")
                checked: hudRoot.match.reducedMotion
                onToggled: hudRoot.match.reducedMotion = !hudRoot.match.reducedMotion
            }

            ToggleRow {
                visible: !hudRoot.match.vsComputer
                width: parent.width
                label: qsTr("Rotate board between players")
                checked: hudRoot.match.flipBoardTwoPlayer
                onToggled: hudRoot.match.flipBoardTwoPlayer = !hudRoot.match.flipBoardTwoPlayer
            }

            Column {
                visible: hudRoot.match.vsComputer
                width: parent.width
                spacing: 5
                Text { text: qsTr("Computer Strength"); color: "#bda991"; font.pixelSize: 12 }
                Row {
                    width: parent.width
                    spacing: 4
                    Repeater {
                        model: ["Novice", "Apprentice", "Scribe", "Master"]
                        delegate: HudChip {
                            required property string modelData
                            required property int index
                            width: (parent.width - 12) / 4
                            label: modelData
                            selected: hudRoot.match.difficulty === index
                            onClicked: hudRoot.match.difficulty = index
                        }
                    }
                }
            }
        }
    }

    // --- Explain Move Tactical Hint Card ---
    Rectangle {
        visible: hudRoot.match.hintMessage.length > 0 && !hudRoot.match.isRolling
        anchors.bottom: bottomDock.top
        anchors.bottomMargin: 10
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.min(580, parent.width - 48)
        height: hintCol.implicitHeight + 22
        radius: 8
        color: "#eb1b2620"
        border.color: "#67b888"
        border.width: 1

        Column {
            id: hintCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 12
            spacing: 3
            Text {
                text: qsTr("EXPLAIN MOVE")
                color: "#80dfa7"
                font.pixelSize: 11
                font.letterSpacing: 1.4
                font.bold: true
            }
            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: hudRoot.match.hintMessage
                color: "#eef5ef"
                font.pixelSize: 13
                lineHeight: 1.32
            }
        }
    }

    // --- Bottom Dock: Dice Readout + Action Buttons + Status Line ---
    Rectangle {
        id: bottomDock
        visible: hudRoot.match.phase !== 3
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottomMargin: 14
        width: Math.min(760, parent.width - 28)
        height: 74
        radius: 10
        color: "#de1f1610"
        border.color: "#6b5239"
        border.width: 1

        Row {
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            spacing: 16

            // Four tetrahedral dice pip readout + total
            Row {
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8

                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 5
                    Repeater {
                        model: hudRoot.match.diceCount
                        delegate: Canvas {
                            id: pipCanvas
                            required property int index
                            width: 18; height: 18
                            property bool marked: hudRoot.match.diceSettled
                                                  && hudRoot.match.lastRollDice.length > index
                                                  ? Boolean(hudRoot.match.lastRollDice[index])
                                                  : false
                            onMarkedChanged: requestPaint()
                            Component.onCompleted: requestPaint()
                            onPaint: {
                                var ctx = getContext("2d")
                                ctx.clearRect(0, 0, width, height)
                                ctx.beginPath()
                                ctx.moveTo(width / 2, 2)
                                ctx.lineTo(width - 2, height - 2)
                                ctx.lineTo(2, height - 2)
                                ctx.closePath()
                                ctx.fillStyle = marked ? "#f6e5bc" : "#3a3538"
                                ctx.fill()
                                ctx.strokeStyle = marked ? "#d6b064" : "#6b6260"
                                ctx.lineWidth = 1.2
                                ctx.stroke()
                            }
                        }
                    }
                }

                Rectangle {
                    width: 34; height: 34; radius: 17
                    color: "#2a1f18"
                    border.color: hudRoot.match.hasCurrentRoll ? "#c9a15a" : "#4f3e2e"
                    Text {
                        anchors.centerIn: parent
                        text: (hudRoot.match.hasCurrentRoll && hudRoot.match.diceSettled)
                              ? String(hudRoot.match.lastRollTotal) : "–"
                        color: "#f7ecd5"
                        font.pixelSize: 16
                        font.bold: true
                    }
                }
            }

            // Status headline & feedback
            Column {
                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(120, parent.width - 375)
                spacing: 2

                Text {
                    width: parent.width
                    elide: Text.ElideRight
                    text: hudRoot.match.statusHeadline
                    color: "#f2e4c9"
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }
                Text {
                    width: parent.width
                    elide: Text.ElideRight
                    text: hudRoot.match.feedbackMessage
                    color: "#c2b29c"
                    font.pixelSize: 12
                }
            }

            // Action buttons
            Row {
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8

                // Explain Move button (when human is choosing a move)
                HudActionBtn {
                    visible: hudRoot.match.humanTurn && hudRoot.match.phase === 2
                             && !hudRoot.match.isRolling && !hudRoot.match.moveAnimating
                    label: qsTr("Explain (H)")
                    primary: false
                    onClicked: hudRoot.match.requestHint()
                }

                HudActionBtn {
                    visible: hudRoot.match.isRolling || hudRoot.match.moveAnimating
                    label: qsTr("Skip (Space)")
                    primary: false
                    onClicked: {
                        if (hudRoot.match.moveAnimating)
                            hudRoot.match.skipMoveAnimation()
                        else
                            hudRoot.match.skipDiceAnimation()
                    }
                }

                // Primary action: Cast Dice OR Confirm Selected Move
                HudActionBtn {
                    visible: hudRoot.match.canRoll
                    label: qsTr("Cast Dice")
                    primary: true
                    onClicked: hudRoot.match.rollDice()
                }

                HudActionBtn {
                    visible: hudRoot.match.humanTurn && hudRoot.match.phase === 2
                             && hudRoot.match.selectedFrom >= 0 && !hudRoot.match.isRolling
                    label: qsTr("Confirm Move")
                    primary: true
                    onClicked: hudRoot.match.confirmSelectedMove()
                }
            }
        }
    }

    // --- Victory Modal ---
    Rectangle {
        visible: opacity > 0
        opacity: hudRoot.victoryOpacity
        anchors.centerIn: parent
        anchors.horizontalCenterOffset: hudRoot.victoryCloseup ? -parent.width * 0.21 : 0
        width: 390
        height: victoryCol.implicitHeight + 48
        radius: 10
        color: "#f0211711"
        border.color: "#d4ab5c"
        border.width: 2

        Column {
            id: victoryCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 24
            spacing: 14

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("MATCH COMPLETE")
                color: "#c9a15a"
                font.pixelSize: 11
                font.letterSpacing: 2.2
                font.bold: true
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: hudRoot.match.statusHeadline
                color: "#f7ecd5"
                font.pixelSize: 26
                font.weight: Font.DemiBold
            }
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: hudRoot.match.feedbackMessage
                color: "#cbbca5"
                font.pixelSize: 13
            }

            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 10
                HudActionBtn {
                    label: qsTr("Play Again")
                    primary: true
                    onClicked: {
                        if (hudRoot.match.vsComputer)
                            hudRoot.match.startVsComputer(hudRoot.match.difficulty)
                        else
                            hudRoot.match.startTwoPlayers()
                    }
                }
                HudActionBtn {
                    label: qsTr("Main Menu")
                    primary: false
                    onClicked: hudRoot.match.returnToTitle()
                }
            }
        }
    }

    // --- Reusable HUD subcomponents ---
    component PlayerBadge: Row {
        id: badge
        property string label: ""
        property bool isLight: true
        property bool active: false
        property int homeCount: 0
        property int reserveCount: 7
        spacing: 8
        anchors.verticalCenter: parent.verticalCenter

        Rectangle {
            width: 22; height: 22; radius: 11
            anchors.verticalCenter: parent.verticalCenter
            color: badge.isLight ? "#e5d2ac" : "#3a383e"
            border.color: badge.active ? "#f0c467" : "#705941"
            border.width: badge.active ? 2 : 1

            // Five tiny dots representing the Ur counter motif
            Rectangle {
                width: 4; height: 4; radius: 2
                anchors.centerIn: parent
                color: badge.isLight ? "#1b3a73" : "#f5e4bc"
            }
        }

        Column {
            anchors.verticalCenter: parent.verticalCenter
            spacing: 1
            Text {
                text: badge.label
                color: badge.active ? "#f7ecd5" : "#a89882"
                font.pixelSize: 13
                font.weight: badge.active ? Font.DemiBold : Font.Normal
            }
            Text {
                text: qsTr("Home %1/7 · Reserve %2").arg(badge.homeCount).arg(badge.reserveCount)
                color: badge.active ? "#d9b468" : "#877765"
                font.pixelSize: 11
            }
        }
    }

    component HudChip: Rectangle {
        id: chip
        property string label: ""
        property bool selected: false
        signal clicked()

        width: chipText.implicitWidth + 18
        height: 28
        radius: 5
        color: selected ? "#28477a" : (chipArea.containsMouse ? "#38291e" : "#271d16")
        border.color: selected ? "#8cb8f5" : "#54402e"
        border.width: 1

        Text {
            id: chipText
            anchors.centerIn: parent
            text: chip.label
            color: chip.selected ? "#f5ebd6" : "#d4c5ae"
            font.pixelSize: 12
        }
        MouseArea {
            id: chipArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: chip.clicked()
        }
    }

    component HudActionBtn: Rectangle {
        id: abtn
        property string label: ""
        property bool primary: false
        signal clicked()

        width: abtnText.implicitWidth + 28
        height: 38
        radius: 6
        color: abtnArea.containsMouse
               ? (primary ? "#355c99" : "#3d2d22")
               : (primary ? "#244273" : "#2c2018")
        border.color: primary ? "#d4ab5c" : "#664e38"
        border.width: 1

        Text {
            id: abtnText
            anchors.centerIn: parent
            text: abtn.label
            color: "#f7ecd5"
            font.pixelSize: 13
            font.weight: abtn.primary ? Font.DemiBold : Font.Normal
        }
        MouseArea {
            id: abtnArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: abtn.clicked()
        }
    }

    component ToggleRow: Row {
        id: trow
        property string label: ""
        property bool checked: false
        signal toggled()
        height: 24

        Text {
            width: parent.width - 42
            anchors.verticalCenter: parent.verticalCenter
            text: trow.label
            color: "#dfd1bc"
            font.pixelSize: 12
        }
        Rectangle {
            width: 38; height: 20; radius: 10
            anchors.verticalCenter: parent.verticalCenter
            color: trow.checked ? "#2b528c" : "#33261d"
            border.color: trow.checked ? "#8ab8f5" : "#5e4835"
            Rectangle {
                width: 14; height: 14; radius: 7
                y: 3
                x: trow.checked ? 21 : 3
                color: trow.checked ? "#f5e6c4" : "#9c8b78"
                Behavior on x { NumberAnimation { duration: 140 } }
            }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: trow.toggled()
            }
        }
    }
}
