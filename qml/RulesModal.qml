pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: modalRoot
    property bool open: false
    property bool defaultMasters: false
    property bool viewingMasters: false
    property int activeTab: 0 // 0 = Rules, 1 = Strategy
    signal closed()

    visible: open
    anchors.fill: parent
    onOpenChanged: {
        if (open) {
            viewingMasters = defaultMasters
            flick.contentY = 0
        }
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
        height: Math.min(610, parent.height - 52)
        anchors.centerIn: parent
        radius: 10
        color: "#f2221812"
        border.color: "#c9a15a"
        border.width: 1

        MouseArea { anchors.fill: parent } // absorb clicks

        Column {
            anchors.fill: parent
            anchors.margins: 24
            spacing: 11

            Row {
                width: parent.width
                Text {
                    text: modalRoot.activeTab === 0
                          ? (modalRoot.viewingMasters
                             ? qsTr("How to Play · Masters Rules")
                             : qsTr("How to Play · Finkel Rules"))
                          : (modalRoot.viewingMasters
                             ? qsTr("Strategy & Tactics · Masters")
                             : qsTr("Strategy & Tactics · Finkel"))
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

            // Ruleset toggle + Rules/Strategy tab selector
            Row {
                width: parent.width
                spacing: 8

                Repeater {
                    model: [qsTr("Finkel"), qsTr("Masters")]
                    delegate: Rectangle {
                        id: rulesetTab
                        required property string modelData
                        required property int index
                        readonly property bool selected: modalRoot.viewingMasters === (index === 1)
                        width: 96
                        height: 32
                        radius: 6
                        color: selected ? "#3c2d1f" : (rTabMa.containsMouse ? "#382a20" : "#261c15")
                        border.color: selected ? "#c9a15a" : "#5c4632"
                        border.width: 1

                        Text {
                            anchors.centerIn: parent
                            text: rulesetTab.modelData
                            color: rulesetTab.selected ? "#f6ebd4" : "#b8a690"
                            font.pixelSize: 12
                            font.weight: rulesetTab.selected ? Font.DemiBold : Font.Normal
                        }
                        MouseArea {
                            id: rTabMa
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                modalRoot.viewingMasters = (rulesetTab.index === 1)
                                flick.contentY = 0
                            }
                        }
                    }
                }

                Item { width: 4; height: 1 }

                Repeater {
                    model: [qsTr("Rules"), qsTr("Advanced Strategy")]
                    delegate: Rectangle {
                        id: tabBtn
                        required property string modelData
                        required property int index
                        readonly property bool selected: modalRoot.activeTab === index
                        width: (parent.width - 220) / 2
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

            // Route map diagram for the selected ruleset
            Rectangle {
                width: parent.width
                height: modalRoot.viewingMasters ? 92 : 78
                radius: 6
                color: "#1a130e"
                border.color: "#4d3b2b"
                Column {
                    anchors.centerIn: parent
                    spacing: 4
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        font.family: "monospace"
                        font.pixelSize: 13
                        color: "#e9d8b8"
                        horizontalAlignment: Text.AlignHCenter
                        text: modalRoot.viewingMasters
                              ? ("Dark Shale:   4★   3    2    1    ·    ·  16/12★ 15/13\n"
                               + "Shared Row:   5    6    7    8★   9   10   11    14  \n"
                               + "Light Shell:  4★   3    2    1    ·    ·  16/12★ 15/13")
                              : ("Dark Shale:   4★   3    2    1    ·    ·   14★  13\n"
                               + "Shared Row:   5    6    7    8★   9   10   11   12\n"
                               + "Light Shell:  4★   3    2    1    ·    ·   14★  13")
                    }
                    Text {
                        visible: modalRoot.viewingMasters
                        anchors.horizontalCenter: parent.horizontalCenter
                        font.pixelSize: 11
                        color: "#bfa882"
                        text: qsTr("End loop (12–16): cross to opponent's flower (12★), round 13–15, finish on your own flower (16★).")
                    }
                }
            }

            Flickable {
                id: flick
                width: parent.width
                height: parent.height - (modalRoot.viewingMasters ? 222 : 208)
                contentHeight: modalRoot.activeTab === 0
                               ? (modalRoot.viewingMasters ? mastersRulesCol.implicitHeight : finkelRulesCol.implicitHeight)
                               : (modalRoot.viewingMasters ? mastersStratCol.implicitHeight : finkelStratCol.implicitHeight)
                clip: true

                // --- FINKEL RULES ---
                Column {
                    id: finkelRulesCol
                    visible: modalRoot.activeTab === 0 && !modalRoot.viewingMasters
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

                // --- MASTERS RULES ---
                Column {
                    id: mastersRulesCol
                    visible: modalRoot.activeTab === 0 && modalRoot.viewingMasters
                    width: parent.width
                    spacing: 10

                    RuleItem {
                        title: qsTr("1. The Dice (Three Dice · All Blank = 4)")
                        body: qsTr("Cast three tetrahedral dice, each with two pale tips and two dark tips. Count the pale tips pointing up (1, 2, or 3). If all three tips are dark (0), the throw counts as 4 — you never lose a turn to a zero roll.")
                    }
                    RuleItem {
                        title: qsTr("2. The 16-Square Track")
                        body: qsTr("Race all seven counters along your 16-square route. Enter from reserve onto squares 1–4, march down the central row (5–11), then loop around the 2×3 end block: cross to your opponent's flower (12), round squares 13–15, and finish on your own flower (16).")
                    }
                    RuleItem {
                        title: qsTr("3. Head-to-Head Captures & No Safe Squares")
                        body: qsTr("You may never land on your own counter. Every square from 5 to 16 is shared, with both players looping through squares 12–16 in opposite directions. Unlike Finkel's rules, no rosette is safe — counters on flowers 8, 12, and 16 can all be captured back to reserve.")
                    }
                    RuleItem {
                        title: qsTr("4. Flowers Every Four Squares")
                        body: qsTr("Rosettes fall evenly on steps 4, 8, 12, and 16. Landing on any flower immediately grants another throw, allowing chains of 4s or rapid tempo swings across the board.")
                    }
                    RuleItem {
                        title: qsTr("5. Exact Exit & Controls")
                        body: qsTr("Leave the board by exact count (step 17: a counter on 16 needs a 1, on 15 needs a 2, and so on). Click a highlighted counter to preview its destination, then click the destination or press Space to confirm — click the counter again to cancel. Press H for tactical move advice.")
                    }
                }

                // --- FINKEL STRATEGY ---
                Column {
                    id: finkelStratCol
                    visible: modalRoot.activeTab === 1 && !modalRoot.viewingMasters
                    width: parent.width
                    spacing: 10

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

                // --- MASTERS STRATEGY ---
                Column {
                    id: mastersStratCol
                    visible: modalRoot.activeTab === 1 && modalRoot.viewingMasters
                    width: parent.width
                    spacing: 10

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
                            text: qsTr("Roll Odds:   1 (38%)  ·  2 (38%)  ·  3 (13%)  ·  4 (13%)   ·   No 0s")
                        }
                    }

                    RuleItem {
                        title: qsTr("1. 1s and 2s Dominate (75% of All Throws)")
                        body: qsTr("With three dice (all blank = 4), rolls of 1 and 2 each happen 37.5% of the time (3 in 8), while 3 and 4 happen 12.5% each (1 in 8). Danger is highest 1–2 squares ahead of an opponent, and staging 1 or 2 squares behind a flower gives you a 75% chance to land on it.")
                    }
                    RuleItem {
                        title: qsTr("2. Flowers Are Tempo Weapons, Not Bunkers")
                        body: qsTr("Because squares 8, 12, and 16 are all open to capture, never park a leader on a shared flower expecting safety. Use flowers to claim bonus rolls and immediately chain into a capture, an escape, or another flower.")
                    }
                    RuleItem {
                        title: qsTr("3. Watch the Head-to-Head End Loop (12–16)")
                        body: qsTr("Both sides travel the final 2×3 block in opposite directions. Your final flower (16) is your opponent's flower (12) — an opponent sitting on 10 or 11 threatens to capture your almost-finished counter and earn a bonus throw at the same time.")
                    }
                    RuleItem {
                        title: qsTr("4. Every Throw Moves — Stage Reserve Waiting Pieces")
                        body: qsTr("Since rolling 0 counts as 4, neither side ever gets a free pass. Keep 1–2 counters staged in your private start lane (1–4) so you can absorb awkward 1s and 2s without breaking up strong central positions or walking into captures.")
                    }
                    RuleItem {
                        title: qsTr("5. Hunt Late Leaders, Bear Off Promptly")
                        body: qsTr("With twelve shared squares and no safe exit lane, knocking an opponent off squares 12–16 wipes out almost a full lap. When your own front-runner reaches 13–16, look to bear it off cleanly before an enemy counter enters the end loop.")
                    }
                    RuleItem {
                        title: qsTr("6. Clean Endgames (15 & 16 Exit Easily)")
                        body: qsTr("Unlike Finkel's cramped square 14, both 15 (exits on a 2 = 37.5%) and 16 (exits on a 1 = 37.5%) leave the board quickly. Check for enemies on squares 10–11 before pausing on 16, and use 3s and 4s to leap straight home from 13 or 14.")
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
