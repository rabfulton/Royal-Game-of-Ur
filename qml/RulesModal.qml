pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: modalRoot
    property bool open: false
    property int activeTab: 0 // 0 = Rules, 1 = Strategy
    signal closed()

    visible: open
    anchors.fill: parent
    onOpenChanged: {
        if (open)
            flick.contentY = 0
    }

    Rectangle {
        anchors.fill: parent
        color: "#b8120c08"
        MouseArea {
            anchors.fill: parent
            onClicked: modalRoot.closed()
        }
    }

    Rectangle {
        width: Math.min(640, parent.width - 48)
        height: Math.min(590, parent.height - 56)
        anchors.centerIn: parent
        radius: 10
        color: "#f2221812"
        border.color: "#c9a15a"
        border.width: 1

        MouseArea { anchors.fill: parent } // absorb clicks

        Column {
            anchors.fill: parent
            anchors.margins: 24
            spacing: 12

            Row {
                width: parent.width
                Text {
                    text: modalRoot.activeTab === 0
                          ? qsTr("How to Play · Finkel Rules")
                          : qsTr("Strategy & Tactics")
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

            // Tab selector: Rules vs Strategy
            Row {
                width: parent.width
                spacing: 8
                Repeater {
                    model: [qsTr("Rules"), qsTr("Advanced Strategy")]
                    delegate: Rectangle {
                        id: tabBtn
                        required property string modelData
                        required property int index
                        readonly property bool selected: modalRoot.activeTab === index
                        width: (parent.width - 8) / 2
                        height: 32
                        radius: 6
                        color: selected ? "#2a4978" : (tabMa.containsMouse ? "#382a20" : "#261c15")
                        border.color: selected ? "#c9a15a" : "#5c4632"
                        border.width: 1

                        Text {
                            anchors.centerIn: parent
                            text: tabBtn.modelData
                            color: tabBtn.selected ? "#f6ebd4" : "#cbbba5"
                            font.pixelSize: 13
                            font.weight: tabBtn.selected ? Font.DemiBold : Font.Normal
                        }
                        MouseArea {
                            id: tabMa
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                modalRoot.activeTab = tabBtn.index
                                flick.contentY = 0
                            }
                        }
                    }
                }
            }

            // Route map diagram matching DESIGN.md (useful reference for both rules and strategy)
            Rectangle {
                width: parent.width
                height: 78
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
                id: flick
                width: parent.width
                height: parent.height - 208
                contentHeight: modalRoot.activeTab === 0 ? rulesCol.implicitHeight : stratCol.implicitHeight
                clip: true

                Column {
                    id: rulesCol
                    visible: modalRoot.activeTab === 0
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
                        body: qsTr("Leave the board by exact count (a counter on 14 needs a 1). Click a highlighted counter to preview its destination, then click the destination or press Space to confirm — click the counter again to cancel. Press H for tactical move advice.")
                    }
                }

                Column {
                    id: stratCol
                    visible: modalRoot.activeTab === 1
                    width: parent.width
                    spacing: 10

                    // Dice probability strip
                    Rectangle {
                        width: parent.width
                        height: 36
                        radius: 6
                        color: "#1a130e"
                        border.color: "#4d3b2b"
                        Text {
                            anchors.centerIn: parent
                            font.family: "monospace"
                            font.pixelSize: 12
                            color: "#d9b066"
                            text: qsTr("Roll Odds:   0 (6%)  ·  1 (25%)  ·  2 (38%)  ·  3 (25%)  ·  4 (6%)")
                        }
                    }

                    RuleItem {
                        title: qsTr("1. Play the Bell Curve (2 Is King)")
                        body: qsTr("A roll of 2 occurs 37.5% of the time (6 in 16), 1 and 3 occur 25% each, while 0 and 4 are rare (6.25%). Avoid parking valuable counters 2 squares ahead of an opponent; conversely, trailing an enemy by 2 squares applies maximum pressure, and sitting on squares 2 or 6 gives the best odds of hitting flowers 4 and 8.")
                    }
                    RuleItem {
                        title: qsTr("2. Control the Central Flower (Square 8)")
                        body: qsTr("Square 8 is the strongest space on the board: immune to capture, worth an extra throw, and a roadblock against your opponent. Hold it while enemy counters are still behind it (squares 4–7) to deny them safety and threaten anyone who passes onto 9–11. Leave it for a high-value capture, a safe escape into 13–14, or once no enemy pieces remain behind you.")
                    }
                    RuleItem {
                        title: qsTr("3. Stage Counters in Your Safe Lane (1–4)")
                        body: qsTr("Counters on squares 1–4 cannot be captured. Rather than rushing every piece into the shared row, keep 1–2 counters staged on 2–4: they absorb awkward rolls safely, threaten enemy pieces entering squares 5–7, and wait for a clean jump onto square 4 or 8.")
                    }
                    RuleItem {
                        title: qsTr("4. Hunt Advanced Pieces, Protect Front-Runners")
                        body: qsTr("Not all captures are equal. Knocking an enemy off square 11 or 12 erases nearly a full lap, whereas capturing a newly entered counter on square 5 barely sets them back — and can even give them a fresh hunter behind your leaders. Prioritise escaping past square 12 into the safe exit lane with your furthest pieces.")
                    }
                    RuleItem {
                        title: qsTr("5. Balance Your Active Pieces")
                        body: qsTr("Too few pieces on the board leads to wasted turns when rolls are blocked; too many crowded into squares 5–12 block your own escapes and hand out easy captures. Aim for 2–3 active pieces in play while pushing one leader home at a time.")
                    }
                    RuleItem {
                        title: qsTr("6. Endgame & Exact-Exit Traps (13–14)")
                        body: qsTr("A lone counter on square 14 only exits on a 1 (25%), turning three-quarters of your rolls into dead passes. Keep a flexible trailing piece to absorb 2s and 3s while you wait, and avoid clogging square 14 when a piece on 12 or 13 could otherwise bear off cleanly on a 2 or 3.")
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
