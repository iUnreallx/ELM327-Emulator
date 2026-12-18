import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import "../components"

/// Профиль машины: протокол, блоки, VIN и значения всех PID из профиля.
PageBase {
    id: root
    scrollY: flick.contentY
    property string error: ""
    /// растёт при каждом изменении значения PID, чтобы обновить привязки
    property int rev: 0
    /// то же для пределов
    property int rangeRev: 0
    property bool editRanges: false
    required property var app

    Connections {
        target: valueSim
        function onRangesChanged() { root.rangeRev++ }
    }

    Connections {
        target: ecuModel
        function onPidValueChanged(pid) { root.rev++ }
        function onProfileChanged() { root.rev++ }
    }

    FileDialog {
        id: picker
        title: qsTr("Choose a vehicle profile")
        nameFilters: [qsTr("Vehicle profile (*.json)")]
        onAccepted: root.error = ecuModel.loadProfile(selectedFile)
    }

    readonly property var protocolNames: [
        "", "SAE J1850 PWM", "SAE J1850 VPW", "ISO 9141-2",
        "ISO 14230-4 KWP (5 baud)", "ISO 14230-4 KWP (fast)",
        "ISO 15765-4 CAN 11/500", "ISO 15765-4 CAN 29/500",
        "ISO 15765-4 CAN 11/250", "ISO 15765-4 CAN 29/250"
    ]

    function decimals(step) { return step < 1 ? 1 : 0 }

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
                title: qsTr("Vehicle")
                subtitle: qsTr("Make the emulator answer like a specific car")
            }

            // ── профиль ──
            Panel {
                Layout.fillWidth: true
                spacing: 14

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        Text {
                            Layout.fillWidth: true
                            text: ecuModel.profileName
                            color: Theme.label
                            font.family: Theme.fontFamily
                            font.pixelSize: 22
                            font.weight: Font.Bold
                            elide: Text.ElideRight
                        }
                        Text {
                            Layout.fillWidth: true
                            text: ecuModel.profilePath !== "" ? ecuModel.profilePath : qsTr("Built-in profile")
                            color: Theme.label2
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                            elide: Text.ElideMiddle
                        }
                    }
                    AppButton {
                        text: qsTr("Load profile…")
                        iconName: "download"
                        kind: "filled"
                        onClicked: picker.open()
                    }
                    AppButton {
                        visible: ecuModel.profilePath !== ""
                        text: qsTr("Reset")
                        iconName: "reset"
                        onClicked: { root.error = ""; ecuModel.resetProfile() }
                    }
                }

                Text {
                    Layout.fillWidth: true
                    visible: root.error !== ""
                    text: root.error
                    color: Theme.red
                    wrapMode: Text.WordWrap
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                }

                Group {
                    Layout.fillWidth: true
                    Cell {
                        first: true
                        title: qsTr("Protocol")
                        valueText: "ATDPN A" + storedDtcs.protocol + " · " + root.protocolNames[storedDtcs.protocol]
                    }
                    Cell { title: "VIN"; mono: true; valueText: ecuModel.vin !== "" ? ecuModel.vin : "—" }
                    Cell { title: qsTr("Adapter"); valueText: ecuModel.elmVersion }
                    Cell { title: qsTr("Stored codes"); valueText: storedDtcs.codes.length > 0 ? storedDtcs.codes.join(", ") : qsTr("none") }
                }
            }

            // ── блоки управления ──
            Caption { text: qsTr("Control modules"); Layout.leftMargin: 16 }
            Group {
                Layout.fillWidth: true
                Repeater {
                    model: ecuModel.ecus
                    delegate: Cell {
                        required property var modelData
                        required property int index
                        first: index === 0
                        implicitHeight: 64
                        title: modelData.name + "  ·  " + modelData.header
                        Text {
                            Layout.maximumWidth: 360
                            text: modelData.pids
                            color: Theme.label2
                            font.family: Theme.monoFamily
                            font.pixelSize: 13
                            wrapMode: Text.WordWrap
                            horizontalAlignment: Text.AlignRight
                        }
                    }
                }
            }

            // ── режим значений ──
            Panel {
                Layout.fillWidth: true
                ValueModeBar {
                    Layout.fillWidth: true
                    app: root.app
                }
            }

            // ── значения PID ──
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Caption { text: qsTr("Mode 01 data"); Layout.fillWidth: true }
                Text {
                    text: qsTr("Ranges")
                    color: Theme.label2
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                }
                IosSwitch {
                    small: true
                    checked: root.editRanges
                    onToggled: function (c) { root.editRanges = c }
                }
                AppButton {
                    visible: valueSim.hasCustomRanges
                    text: qsTr("Reset ranges")
                    size: "sm"
                    onClicked: valueSim.resetRanges()
                }
            }
            Group {
                Layout.fillWidth: true
                Repeater {
                    model: ecuModel.profilePids
                    delegate: Item {
                        id: pidRow
                        required property var modelData
                        required property int index
                        readonly property real current: { root.rev; return ecuModel.pidValue(modelData.pid) }
                        readonly property int dec: root.decimals(modelData.step)
                        readonly property var range: { root.rangeRev; return valueSim.range(modelData.pid) }
                        readonly property bool showRange: root.editRanges && modelData.editable

                        Layout.fillWidth: true
                        implicitHeight: !modelData.editable ? 50 : (showRange ? 112 : 78)

                        Rectangle {
                            visible: pidRow.index !== 0
                            x: 16
                            width: parent.width - 16
                            height: 1
                            color: Theme.separator
                            opacity: 0.6
                        }

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 16
                            anchors.rightMargin: 16
                            anchors.topMargin: 10
                            anchors.bottomMargin: 8
                            spacing: 2

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10
                                Text {
                                    text: pidRow.modelData.hex
                                    color: Theme.label2
                                    font.family: Theme.monoFamily
                                    font.pixelSize: 13
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: pidRow.modelData.name
                                    color: Theme.label
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 15
                                    elide: Text.ElideRight
                                }
                                Text {
                                    visible: pidRow.modelData.editable && pidRow.range.custom
                                    text: pidRow.range.min.toFixed(pidRow.dec) + "…" + pidRow.range.max.toFixed(pidRow.dec)
                                    color: Theme.accent
                                    font.family: Theme.monoFamily
                                    font.pixelSize: 12
                                }
                                Text {
                                    text: pidRow.modelData.editable
                                          ? pidRow.current.toFixed(pidRow.dec) + " " + pidRow.modelData.unit
                                          : qsTr("fixed by profile")
                                    color: Theme.label2
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 15
                                }
                            }
                            AppSlider {
                                visible: pidRow.modelData.editable
                                Layout.fillWidth: true
                                from: pidRow.modelData.min
                                to: pidRow.modelData.max
                                stepSize: pidRow.modelData.step
                                value: pidRow.current
                                onMoved: {
                                    valueSim.cancelGlide(pidRow.modelData.pid)
                                    ecuModel.setPidValue(pidRow.modelData.pid, value)
                                }
                            }
                            // пределы для режимов Random и Drive и для сценариев
                            RowLayout {
                                visible: pidRow.showRange
                                Layout.fillWidth: true
                                spacing: 10
                                Text {
                                    text: qsTr("Range")
                                    color: Theme.label2
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 12
                                }
                                RangeSlider {
                                    id: rs
                                    Layout.fillWidth: true
                                    from: pidRow.range.sae_min
                                    to: pidRow.range.sae_max
                                    stepSize: pidRow.modelData.step
                                    first.value: pidRow.range.min
                                    second.value: pidRow.range.max
                                    first.onMoved: valueSim.setRange(pidRow.modelData.pid, first.value, second.value)
                                    second.onMoved: valueSim.setRange(pidRow.modelData.pid, first.value, second.value)
                                }
                                Text {
                                    Layout.preferredWidth: 110
                                    horizontalAlignment: Text.AlignRight
                                    text: pidRow.range.min.toFixed(pidRow.dec) + " … " + pidRow.range.max.toFixed(pidRow.dec)
                                    color: pidRow.range.custom ? Theme.accent : Theme.label2
                                    font.family: Theme.monoFamily
                                    font.pixelSize: 12
                                }
                            }
                        }
                    }
                }
            }

            Text {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                wrapMode: Text.WordWrap
                color: Theme.label2
                font.family: Theme.fontFamily
                font.pixelSize: 13
                text: qsTr("PIDs the car does not list answer NO DATA. Profile format and how to record one from a real car: profiles/README.md")
            }
        }
    }
}
