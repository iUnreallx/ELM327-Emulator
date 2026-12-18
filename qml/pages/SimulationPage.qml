import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../components"

/// Имитация сбоев: молчание, обрывы, NO DATA, ошибки шины, битые ответы.
/// Действует только на OBD-запросы; AT-команды отвечают как обычно.
PageBase {
    id: root
    scrollY: flick.contentY
    required property var app

    readonly property var faults: [
        { key: "noResponsePercent", title: qsTr("No response"),
          desc: qsTr("The adapter stays silent: no reply and no '>' prompt. Checks your read timeout.") },
        { key: "unableToConnectPercent", title: "UNABLE TO CONNECT",
          desc: qsTr("The adapter cannot reach the car. With ATSP0 it searches again on the next request.") },
        { key: "noDataPercent", title: "NO DATA",
          desc: qsTr("The car does not answer the request.") },
        { key: "busErrorPercent", title: qsTr("Bus error"),
          desc: qsTr("CAN ERROR, BUFFER FULL, DATA ERROR, <RX ERROR; BUS ERROR, BUS BUSY, FB ERROR on older protocols.") },
        { key: "truncatedPercent", title: qsTr("Incomplete reply"),
          desc: qsTr("The reply stops halfway and '>' never comes.") },
        { key: "malformedPercent", title: qsTr("Malformed reply"),
          desc: qsTr("One character of the reply is replaced with another one or with garbage.") },
        { key: "disconnectPercent", title: qsTr("Connection drop"),
          desc: qsTr("The port closes and opens again after the outage time below.") }
    ]

    readonly property var presets: [
        { name: qsTr("Stable"), icon: "check",
          v: {} },
        { name: qsTr("Flaky Bluetooth"), icon: "bt",
          v: { delayPercent: 15, delayMs: 1500, noResponsePercent: 3, truncatedPercent: 3,
               malformedPercent: 2, disconnectPercent: 1, outageMs: 3000 } },
        { name: qsTr("Bad wiring"), icon: "bolt",
          v: { busErrorPercent: 10, malformedPercent: 5, noDataPercent: 5 } },
        { name: qsTr("Slow ECU"), icon: "hourglass",
          v: { delayPercent: 50, delayMs: 800, noDataPercent: 5 } },
        { name: qsTr("Ignition off"), icon: "power",
          v: { unableToConnectPercent: 100 } }
    ]

    readonly property var counterNames: ({
        delay: qsTr("Delayed"), noResponse: qsTr("No response"), disconnect: qsTr("Drops"),
        unableToConnect: "UNABLE TO CONNECT", noData: "NO DATA", busError: qsTr("Bus errors"),
        truncated: qsTr("Incomplete"), malformed: qsTr("Malformed")
    })

    function applyPreset(p) {
        faultSim.clearAll()
        for (var k in p.v)
            faultSim[k] = p.v[k]
        faultSim.enabled = Object.keys(p.v).length > 0
        root.app.toast(p.name, faultSim.enabled ? qsTr("Fault simulation on") : qsTr("Fault simulation off"),
                       "acc", p.icon)
    }

    function presetActive(p) {
        if (Object.keys(p.v).length === 0)
            return !faultSim.enabled || (faultSim.totalPercent === 0 && faultSim.delayPercent === 0)
        if (!faultSim.enabled)
            return false
        var keys = root.faults.map(function (f) { return f.key }).concat(["delayPercent"])
        for (var i = 0; i < keys.length; ++i)
            if ((p.v[keys[i]] || 0) !== faultSim[keys[i]])
                return false
        return true
    }

    Connections {
        target: connManager
        function onInterruptedChanged(down) {
            if (down)
                root.app.island(qsTr("Connection dropped"),
                                qsTr("Back in %1 s").arg((faultSim.outageMs / 1000).toFixed(1)), "red", "plug")
            else
                root.app.island(qsTr("Connection restored"), qsTr("The port is open again"), "green", "plug")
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
                title: qsTr("Simulation")
                subtitle: qsTr("Break the adapter on purpose to test how your app copes")
            }

            // ── главный выключатель ──
            Panel {
                Layout.fillWidth: true
                spacing: 12
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 14
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text {
                            text: qsTr("Fault simulation")
                            color: Theme.label
                            font.family: Theme.fontFamily
                            font.pixelSize: 20
                            font.weight: Font.Bold
                        }
                        Text {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            color: Theme.label2
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                            text: qsTr("Each OBD request rolls the dice below. AT commands always answer normally.")
                        }
                    }
                    IosSwitch {
                        checked: faultSim.enabled
                        onToggled: function (c) { faultSim.enabled = c }
                    }
                }
                Text {
                    Layout.fillWidth: true
                    visible: faultSim.totalPercent > 100
                    wrapMode: Text.WordWrap
                    color: Theme.red
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    text: qsTr("The faults add up to %1%. Above 100% the ones lower in the list never happen.")
                          .arg(faultSim.totalPercent)
                }
            }

            // ── наборы ──
            Flow {
                Layout.fillWidth: true
                spacing: 10
                Repeater {
                    model: root.presets
                    delegate: ScenarioChip {
                        required property var modelData
                        text: modelData.name
                        iconName: modelData.icon
                        active: { faultSim.totalPercent; faultSim.delayPercent; faultSim.enabled
                                  return root.presetActive(modelData) }
                        onClicked: root.applyPreset(modelData)
                    }
                }
            }

            // ── вероятности сбоев ──
            Caption { text: qsTr("Faults per OBD request"); Layout.leftMargin: 16 }
            Group {
                Layout.fillWidth: true
                opacity: faultSim.enabled ? 1 : 0.55
                Behavior on opacity { NumberAnimation { duration: 200 } }

                Repeater {
                    model: root.faults
                    delegate: FaultRow {
                        required property var modelData
                        required property int index
                        first: index === 0
                        title: modelData.title
                        desc: modelData.desc
                        value: faultSim[modelData.key]
                        onMoved: function (v) { faultSim[modelData.key] = v }
                    }
                }
            }

            Caption { text: qsTr("Timing"); Layout.leftMargin: 16 }
            Group {
                Layout.fillWidth: true
                opacity: faultSim.enabled ? 1 : 0.55

                FaultRow {
                    first: true
                    title: qsTr("Late reply")
                    desc: qsTr("The reply (whatever it is) comes %1 ms later than the Delay page says.")
                          .arg(faultSim.delayMs)
                    value: faultSim.delayPercent
                    onMoved: function (v) { faultSim.delayPercent = v }
                }
                FaultRow {
                    title: qsTr("Extra delay")
                    desc: qsTr("How late a late reply comes.")
                    unit: " ms"
                    to: 10000
                    step: 100
                    value: faultSim.delayMs
                    onMoved: function (v) { faultSim.delayMs = v }
                }
                FaultRow {
                    title: qsTr("Outage")
                    desc: qsTr("How long the port stays closed after a connection drop.")
                    unit: " ms"
                    to: 30000
                    step: 500
                    value: faultSim.outageMs
                    onMoved: function (v) { faultSim.outageMs = v }
                }
            }

            // ── действия ──
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                AppButton {
                    text: qsTr("Drop the connection now")
                    iconName: "plug"
                    kind: "danger"
                    enabled: root.app.connected
                    opacity: enabled ? 1 : 0.5
                    onClicked: connManager.interrupt(faultSim.outageMs)
                }
                AppButton {
                    text: qsTr("All faults to 0")
                    iconName: "reset"
                    onClicked: faultSim.clearAll()
                }
                Item { Layout.fillWidth: true }
            }

            // ── счётчики ──
            Caption { text: qsTr("Injected since reset"); Layout.leftMargin: 16 }
            Panel {
                Layout.fillWidth: true
                spacing: 12
                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    Repeater {
                        model: Object.keys(root.counterNames)
                        delegate: MiniChip {
                            required property string modelData
                            text: root.counterNames[modelData] + " · " + (faultSim.counters[modelData] || 0)
                        }
                    }
                }
                AppButton {
                    text: qsTr("Reset counters")
                    size: "sm"
                    onClicked: faultSim.resetCounters()
                }
            }
        }
    }

    /// Строка с ползунком 0…to и подписью.
    component FaultRow: Item {
        id: row
        property bool first: false
        property string title
        property string desc
        property string unit: "%"
        property int to: 100
        property int step: 1
        property int value: 0
        signal moved(int v)

        Layout.fillWidth: true
        implicitHeight: body.implicitHeight + 20

        Rectangle {
            visible: !row.first
            x: 16
            width: parent.width - 16
            height: 1
            color: Theme.separator
            opacity: 0.6
        }

        ColumnLayout {
            id: body
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            anchors.topMargin: 10
            spacing: 2

            RowLayout {
                Layout.fillWidth: true
                Text {
                    Layout.fillWidth: true
                    text: row.title
                    color: Theme.label
                    font.family: Theme.fontFamily
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                }
                Text {
                    text: row.value + row.unit
                    color: row.value > 0 && row.unit === "%" ? Theme.accent : Theme.label2
                    font.family: Theme.monoFamily
                    font.pixelSize: 14
                }
            }
            Text {
                Layout.fillWidth: true
                text: row.desc
                wrapMode: Text.WordWrap
                color: Theme.label2
                font.family: Theme.fontFamily
                font.pixelSize: 12
            }
            AppSlider {
                Layout.fillWidth: true
                from: 0
                to: row.to
                stepSize: row.step
                value: row.value
                onMoved: row.moved(Math.round(value))
            }
        }
    }
}
