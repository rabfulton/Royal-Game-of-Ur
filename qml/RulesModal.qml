pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: modalRoot
    property bool open: false
    signal closed()

    visible: open
    anchors.fill: parent

    Rectangle {
        anchors.fill: parent
        color: "#b8120c08"
        MouseArea {
            anchors.fill: parent
            onClicked: modalRoot.closed()
        }
    }

    Rectangle {
        width: Math.min(620, parent.width - 48)
        height: Math.min(540, parent.height - 64)
        anchors.centerIn: parent
        radius: 10
        color: "#f2221812"
        border.color: "#c9a15a"
        border.width: 1

        MouseArea { anchors.fill: parent } // absorb clicks

        Column {
            anchors.fill: parent
            anchors.margins: 26
            spacing: 14

            Row {
                width: parent.width
                Text {
                    text: qsTr("How to Play · Finkel Rules")
                    color: "#f5e8cf"
                    font.pixelSize: 22
                    font.weight: Font.DemiBold
                    width: parent.width - 36
                }
                Rectangle {
                    width: 32; height: 32; radius: 6
                    color: closeMa.containsMouse ? "#453225" : "#2e221a"
                    border.color: "#6b5239"
                    Text {
                        anchors.centerIn: parent
                        text: "✕"
                        color: "#e8dac1"
                        font.pixelSize: 14
                    }
                    MouseArea {
                        id: closeMa
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: modalRoot.closed()
                    }
                }
            }

            // Route map diagram matching DESIGN.md
            Rectangle {
                width: parent.width
                height: 82
                radius: 6
                color: "#1a130e"
                border.color: "#4d3b2b"
                Text {
                    anchors.centerIn: parent
                    font.family: "monospace"
                    font.pixelSize: 13
                    color: "#e9d8b8"
                    horizontalAlignment: Text.AlignHCenter
                    text: "Dark Shale:   4★   3    2    1    ·    ·   14★  13\n"
                        + "Shared Row:   5    6    7    8★   9   10   11   12\n"
                        + "Light Shell:  4★   3    2    1    ·    ·   14★  13"
                }
            }

            Flickable {
                width: parent.width
                height: parent.height - 170
                contentHeight: rulesCol.implicitHeight
                clip: true

                Column {
                    id: rulesCol
                    width: parent.width
                    spacing: 10

                    RuleItem {
                        title: qsTr("1. The Dice")
                        body: qsTr("Cast four tetrahedral dice, each with two pale tips and two dark tips. Count how many pale tips point up (0 to 4). Rolling 0 passes your turn.")
                    }
                    RuleItem {
                        title: qsTr("2. The Race")
                        body: qsTr("Bring all seven of your counters along your 14-square route and off the board. Enter from reserve onto squares 1–4, battle across the shared middle row (5–12), then exit via 13 and 14.")
                    }
                    RuleItem {
                        title: qsTr("3. Captures & The Central Flower")
                        body: qsTr("You may never land on your own counter. Landing on an opponent in the shared row sends their counter back to reserve — except on square 8, the central rosette, which is completely safe.")
                    }
                    RuleItem {
                        title: qsTr("4. Rosettes (Flowers)")
                        body: qsTr("Landing on any of the five flower squares (steps 4, 8, or 14) immediately earns you another throw.")
                    }
                    RuleItem {
                        title: qsTr("5. Exact Exit & Controls")
                        body: qsTr("Leave the board by exact count (a counter on 14 needs a 1). Click any highlighted counter to preview its destination, then click again or press Space to confirm. Press H for tactical move advice.")
                    }
                }
            }

            Rectangle {
                width: 140; height: 36; radius: 6
                anchors.horizontalCenter: parent.horizontalCenter
                color: okMa.containsMouse ? "#345994" : "#24406e"
                border.color: "#c9a15a"
                Text {
                    anchors.centerIn: parent
                    text: qsTr("Got It")
                    color: "#f5ebd6"
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                }
                MouseArea {
                    id: okMa
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: modalRoot.closed()
                }
            }
        }
    }

    component RuleItem: Column {
        id: ruleItem
        property string title: ""
        property string body: ""
        width: parent.width
        spacing: 2
        Text {
            text: ruleItem.title
            color: "#d9b066"
            font.pixelSize: 13
            font.weight: Font.DemiBold
        }
        Text {
            width: parent.width
            wrapMode: Text.WordWrap
            text: ruleItem.body
            color: "#d6c8b4"
            font.pixelSize: 12
            lineHeight: 1.32
        }
    }
}
