pragma ComponentBehavior: Bound
import QtQuick
import RoyalGameOfUr

Item {
    id: titleRoot

    required property MatchController match
    required property bool fullscreen
    signal toggleFullscreen()
    signal openRules()
    signal inspectSet()
    signal quitRequested()

    property int selectedDifficulty: match.difficulty

    visible: match.inTitleScreen
    opacity: visible ? 1.0 : 0.0
    Behavior on opacity { NumberAnimation { duration: 280 } }

    // Warm translucent vignette letting the sunlit board breathe behind the menu.
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#cc19120d" }
            GradientStop { position: 0.48; color: "#7a1a120d" }
            GradientStop { position: 1.0; color: "#d817100b" }
        }
    }

    Row {
        spacing: 8
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 20
        SmallActionBtn {
            width: 150
            label: titleRoot.fullscreen ? qsTr("Windowed (F11)") : qsTr("Fullscreen (F11)")
            onClicked: titleRoot.toggleFullscreen()
        }
        SmallActionBtn {
            width: 116
            label: titleRoot.match.musicVolume > 0 ? qsTr("Music on") : qsTr("Music off")
            onClicked: titleRoot.match.musicVolume = titleRoot.match.musicVolume > 0 ? 0 : 0.45
        }
        SmallActionBtn {
            width: 82
            label: qsTr("Quit")
            onClicked: titleRoot.quitRequested()
        }
    }

    // Centered Mesopotamian walnut & gold menu card on the left-center so the board glows beside it.
    Rectangle {
        id: card
        width: Math.min(440, parent.width - 48)
        height: contentCol.implicitHeight + 52
        anchors.left: parent.left
        anchors.leftMargin: Math.max(24, parent.width * 0.06)
        anchors.verticalCenter: parent.verticalCenter
        radius: 10
        color: "#e6211812"
        border.color: "#7a5e3d"
        border.width: 1

        // Subtle inner lapis & gold hairline.
        Rectangle {
            anchors.fill: parent
            anchors.margins: 5
            radius: 7
            color: "transparent"
            border.color: "#38c9a15a"
            border.width: 1
        }

        Column {
            id: contentCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 28
            spacing: 16

            Column {
                width: parent.width
                spacing: 4

                Text {
                    text: qsTr("MESOPOTAMIA · c. 2600 BCE")
                    color: "#c9a15a"
                    font.pixelSize: 11
                    font.letterSpacing: 2.2
                    font.bold: true
                }
                Text {
                    text: qsTr("The Royal Game of Ur")
                    color: "#f4e7cf"
                    font.pixelSize: 30
                    font.weight: Font.DemiBold
                }
                Text {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: titleRoot.match.mastersRules
                          ? qsTr("Cast three tetrahedral dice (all blank counts as 4) and race seven counters along the 16-square Masters track.")
                          : qsTr("Cast four tetrahedral dice and race seven inlaid counters across the board from the Royal Cemetery at Ur.")
                    color: "#bfb09b"
                    font.pixelSize: 13
                    lineHeight: 1.35
                }
            }

            Rectangle {
                width: parent.width
                height: 1
                color: "#44c9a15a"
            }

            // Ruleset selector: Finkel (standard) vs Masters (3 dice, 16 squares, unsafe flowers).
            Column {
                width: parent.width
                spacing: 6

                Text {
                    text: qsTr("RULESET")
                    color: "#b09a7e"
                    font.pixelSize: 10
                    font.letterSpacing: 1.8
                    font.bold: true
                }
                Row {
                    width: parent.width
                    spacing: 8
                    Repeater {
                        model: [
                            { title: qsTr("Finkel Rules"), detail: qsTr("4 dice · 14 squares · safe center") },
                            { title: qsTr("Masters Rules"), detail: qsTr("3 dice (0=4) · 16 sq · unsafe flowers") }
                        ]
                        delegate: Rectangle {
                            id: ruleChip
                            required property var modelData
                            required property int index
                            readonly property bool selected: titleRoot.match.ruleset === index
                            width: (parent.width - 8) / 2
                            height: 44
                            radius: 6
                            color: selected ? "#27477a" : "#241b14"
                            border.color: selected ? "#c9a15a" : "#4a3829"
                            border.width: 1

                            Column {
                                anchors.centerIn: parent
                                spacing: 1
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: ruleChip.modelData.title
                                    color: ruleChip.selected ? "#f6ebd4" : "#cbbba5"
                                    font.pixelSize: 12
                                    font.weight: ruleChip.selected ? Font.DemiBold : Font.Normal
                                }
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: ruleChip.modelData.detail
                                    color: ruleChip.selected ? "#d8c9a8" : "#8f7f6b"
                                    font.pixelSize: 10
                                }
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: titleRoot.match.ruleset = ruleChip.index
                            }
                        }
                    }
                }
            }

            // Resume button (shown only when a match for the selected ruleset is in progress).
            MenuButton {
                visible: titleRoot.match.hasSavedMatch
                width: parent.width
                label: qsTr("Resume Match")
                subtitle: qsTr("Continue your saved %1 table").arg(titleRoot.match.rulesetName)
                accent: true
                onClicked: titleRoot.match.resumeSavedMatch()
            }

            // Play the Computer + difficulty strip.
            Column {
                width: parent.width
                spacing: 8

                MenuButton {
                    width: parent.width
                    label: qsTr("Play the Computer")
                    subtitle: qsTr("Light Shell vs Dark Shale · %1").arg(
                                  ["Novice", "Apprentice", "Scribe", "Master"][titleRoot.selectedDifficulty])
                    accent: !titleRoot.match.hasSavedMatch
                    onClicked: titleRoot.match.startVsComputer(titleRoot.selectedDifficulty)
                }

                Row {
                    width: parent.width
                    spacing: 6
                    Repeater {
                        model: ["Novice", "Apprentice", "Scribe", "Master"]
                        delegate: Rectangle {
                            id: diffChip
                            required property string modelData
                            required property int index
                            width: (parent.width - 18) / 4
                            height: 30
                            radius: 5
                            color: titleRoot.selectedDifficulty === index ? "#27477a" : "#2b2019"
                            border.color: titleRoot.selectedDifficulty === index ? "#82b4f5" : "#4a3829"
                            border.width: 1

                            Text {
                                anchors.centerIn: parent
                                text: diffChip.modelData
                                color: titleRoot.selectedDifficulty === diffChip.index ? "#f4e9d3" : "#b8a690"
                                font.pixelSize: 12
                                font.weight: titleRoot.selectedDifficulty === diffChip.index ? Font.DemiBold : Font.Normal
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: titleRoot.selectedDifficulty = diffChip.index
                            }
                        }
                    }
                }
            }

            // Two Local Players.
            MenuButton {
                width: parent.width
                label: qsTr("Two Players")
                subtitle: qsTr("Share the table locally")
                onClicked: titleRoot.match.startTwoPlayers()
            }

            // Secondary row: How to Play + Inspect Set.
            Row {
                width: parent.width
                spacing: 10

                SmallActionBtn {
                    width: (parent.width - 10) / 2
                    label: qsTr("How to Play")
                    onClicked: titleRoot.openRules()
                }
                SmallActionBtn {
                    width: (parent.width - 10) / 2
                    label: qsTr("Inspect the Set")
                    onClicked: titleRoot.inspectSet()
                }
            }

            // Environment selector right on the opening table.
            Column {
                width: parent.width
                spacing: 6

                Text {
                    text: qsTr("SETTING")
                    color: "#b09a7e"
                    font.pixelSize: 10
                    font.letterSpacing: 1.8
                    font.bold: true
                }
                Row {
                    width: parent.width
                    spacing: 5
                    Repeater {
                        model: [qsTr("Courtyard"), qsTr("Terrace"), qsTr("Dusk"), qsTr("Lamplit"), qsTr("Museum")]
                        delegate: Rectangle {
                            id: envChip
                            required property string modelData
                            required property int index
                            width: (parent.width - 20) / 5
                            height: 28
                            radius: 5
                            color: titleRoot.match.environmentSetting === index ? "#3c2d1f" : "#241b14"
                            border.color: titleRoot.match.environmentSetting === index ? "#c9a15a" : "#4a3829"
                            border.width: 1

                            Text {
                                anchors.centerIn: parent
                                text: envChip.modelData
                                color: titleRoot.match.environmentSetting === envChip.index ? "#f5e9d3" : "#a89782"
                                font.pixelSize: 11
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: titleRoot.match.environmentSetting = envChip.index
                            }
                        }
                    }
                }
            }
        }
    }

    component MenuButton: Rectangle {
        id: btn
        property string label: ""
        property string subtitle: ""
        property bool accent: false
        signal clicked()

        height: 54
        radius: 7
        color: area.containsMouse
               ? (accent ? "#345994" : "#3a2a1f")
               : (accent ? "#24406e" : "#2d2119")
        border.color: accent ? "#c9a15a" : "#5e4934"
        border.width: 1

        Column {
            anchors.left: parent.left
            anchors.leftMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2
            Text {
                text: btn.label
                color: "#f6ebd6"
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }
            Text {
                visible: btn.subtitle.length > 0
                text: btn.subtitle
                color: btn.accent ? "#d8c9a8" : "#a89782"
                font.pixelSize: 11
            }
        }

        Text {
            anchors.right: parent.right
            anchors.rightMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            text: "›"
            color: "#c9a15a"
            font.pixelSize: 22
        }

        MouseArea {
            id: area
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: btn.clicked()
        }
    }

    component SmallActionBtn: Rectangle {
        id: sbtn
        property string label: ""
        signal clicked()

        height: 36
        radius: 6
        color: sarea.containsMouse ? "#38291f" : "#261c15"
        border.color: "#574331"
        border.width: 1

        Text {
            anchors.centerIn: parent
            text: sbtn.label
            color: "#e6d8be"
            font.pixelSize: 13
        }
        MouseArea {
            id: sarea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: sbtn.clicked()
        }
    }
}
