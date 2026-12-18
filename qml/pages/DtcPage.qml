import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../components"

PageBase {
    id: root
    scrollY: flick.contentY
    property string feedback: ""
    // false: сохранённые коды (03), true: ожидающие (07)
    property bool pendingMode: false
    readonly property var codeList: pendingMode ? storedDtcs.pending : storedDtcs.codes

    function addCode() {
        if (pendingMode ? storedDtcs.addPending(entry.text) : storedDtcs.add(entry.text)) {
            entry.text = ""
            feedback = ""
        } else if (codeList.indexOf(entry.text.trim().toUpperCase()) >= 0) {
            feedback = qsTr("This code is already in the list.")
        } else if (codeList.length >= 255) {
            feedback = qsTr("The ECU already stores 255 codes.")
        } else {
            feedback = qsTr("Use P, C, B or U, then 0–3 and three hexadecimal digits.")
        }
    }

    Flickable {
        id: flick
        anchors.fill: parent
        contentWidth: width
        contentHeight: column.y + column.implicitHeight + 150
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ThemedScrollBar {}

        ColumnLayout {
            id: column
            x: (flick.width - width) / 2
            y: 20
            width: Math.min(760, flick.width - Theme.pagePadding * 2)
            spacing: Theme.gap

            PageHeader {
                Layout.topMargin: 14
                scroll: flick.contentY
                title: qsTr("Stored codes")
                subtitle: qsTr("Manage the fault codes reported by the simulated ECU")
            }

            // Протокол машины: влияет на ATDPN и формат ответа на 03.
            // Номера как в ATDPN; 6–9 это CAN, 1–5 старые протоколы.
            ColumnLayout {
                id: protocolPicker
                Layout.fillWidth: true
                spacing: 8

                readonly property var names: [
                    "SAE J1850 PWM", "SAE J1850 VPW", "ISO 9141-2",
                    "ISO 14230-4 KWP (5 baud)", "ISO 14230-4 KWP (fast)",
                    "ISO 15765-4 CAN 11/500", "ISO 15765-4 CAN 29/500",
                    "ISO 15765-4 CAN 11/250", "ISO 15765-4 CAN 29/250"
                ]

                Text {
                    text: qsTr("Vehicle protocol")
                    color: Theme.label
                    font.family: Theme.fontFamily
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                }
                Segmented {
                    Layout.fillWidth: true
                    block: true
                    model: ["1", "2", "3", "4", "5", "6", "7", "8", "9"]
                    currentIndex: storedDtcs.protocol - 1
                    onPicked: function (i) { storedDtcs.protocol = i + 1 }
                }
                Text {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    color: Theme.label2
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    text: protocolPicker.names[storedDtcs.protocol - 1] + " · ATDPN → A"
                          + storedDtcs.protocol + " · "
                          + (storedDtcs.protocol >= 6
                             ? qsTr("03 replies with a code count (CAN)")
                             : qsTr("03 replies in rows of three codes, no count"))
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8
                Segmented {
                    Layout.fillWidth: true
                    block: true
                    model: [qsTr("Stored · 03 (%1)").arg(storedDtcs.codes.length),
                            qsTr("Pending · 07 (%1)").arg(storedDtcs.pending.length)]
                    currentIndex: root.pendingMode ? 1 : 0
                    onPicked: function (i) { root.pendingMode = i === 1; root.feedback = "" }
                }
                Text {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    color: Theme.label2
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    text: root.pendingMode
                          ? qsTr("Pending codes were seen once but not confirmed yet. They do not turn the MIL on. 04 clears both lists.")
                          : qsTr("Stored codes turn the MIL on (0101) and are cleared by 04.")
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                FloatField {
                    id: entry
                    Layout.fillWidth: true
                    label: qsTr("Fault code, e.g. P0133")
                    onEdited: root.feedback = ""
                    Keys.onReturnPressed: root.addCode()
                }
                AppButton {
                    text: qsTr("Add code")
                    kind: "filled"
                    onClicked: root.addCode()
                }
                AppButton {
                    text: qsTr("Random code")
                    iconName: "sparkle"
                    kind: "tinted"
                    onClicked: root.feedback = storedDtcs.addRandom(root.pendingMode)
                               ? "" : qsTr("The ECU already stores 255 codes.")
                }
            }

            Text {
                Layout.fillWidth: true
                visible: root.feedback.length > 0
                text: root.feedback
                color: Theme.red
                wrapMode: Text.WordWrap
            }

            Text {
                visible: root.codeList.length === 0
                text: root.pendingMode ? qsTr("No pending codes") : qsTr("No stored codes")
                color: Theme.label2
            }

            Repeater {
                model: root.codeList
                delegate: Rectangle {
                    required property string modelData
                    Layout.fillWidth: true
                    implicitHeight: 56
                    radius: 14
                    color: Theme.surface
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 18
                        anchors.rightMargin: 12
                        Text {
                            Layout.fillWidth: true
                            text: modelData
                            font.family: Theme.monoFamily
                            font.pixelSize: 18
                            color: Theme.label
                        }
                        AppButton {
                            text: qsTr("Remove")
                            kind: "danger"
                            size: "sm"
                            onClicked: root.pendingMode ? storedDtcs.removePending(modelData)
                                                        : storedDtcs.remove(modelData)
                        }
                    }
                }
            }
        }
    }
}
