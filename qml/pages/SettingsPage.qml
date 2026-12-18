import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../components"

/// Настройки приложения: вид, язык, запуск, что сохраняется между запусками.
PageBase {
    id: root
    scrollY: flick.contentY
    required property var app
    /// тема и акцент хранятся в Main.qml (prefs); сброс просит Main.qml
    signal resetAppearance()

    readonly property var languages: [
        { code: "", name: qsTr("System") },
        { code: "en", name: "English" },
        { code: "ru", name: "Русский" }
    ]
    function languageIndex(code) {
        for (var i = 0; i < languages.length; ++i)
            if (languages[i].code === code) return i
        return 0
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
                title: qsTr("Settings")
                subtitle: qsTr("Appearance, language and what the emulator remembers")
            }

            // ── вид ──
            Caption { text: qsTr("Appearance"); Layout.leftMargin: 16 }
            Panel {
                Layout.fillWidth: true
                spacing: 16
                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Theme")
                        color: Theme.label
                        font.family: Theme.fontFamily
                        font.pixelSize: 15
                    }
                    Segmented {
                        Layout.preferredWidth: 240
                        model: [qsTr("Light"), qsTr("Dark")]
                        currentIndex: Theme.dark ? 1 : 0
                        onPicked: function (i) { Theme.dark = i === 1 }
                    }
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 10
                    Repeater {
                        model: ParamDefs.accents
                        delegate: Rectangle {
                            required property var modelData
                            readonly property bool on: Theme.accentKey === modelData.c
                            width: 30; height: 30; radius: 15
                            color: modelData.c === "mono" ? (Theme.dark ? "#ffffff" : "#000000") : modelData.c
                            border.width: on ? 3 : 0
                            border.color: Theme.label
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: Theme.accentKey = parent.modelData.c
                            }
                        }
                    }
                }
            }

            // ── язык ──
            Caption { text: qsTr("Language"); Layout.leftMargin: 16 }
            Panel {
                Layout.fillWidth: true
                spacing: 12
                Segmented {
                    Layout.fillWidth: true
                    block: true
                    model: root.languages.map(function (l) { return l.name })
                    currentIndex: root.languageIndex(appSettings.language)
                    onPicked: function (i) { appSettings.language = root.languages[i].code }
                }
                RowLayout {
                    Layout.fillWidth: true
                    visible: (appSettings.language === "" ? Qt.locale().name.substring(0, 2) === "ru" ? "ru" : "en"
                                                          : appSettings.language) !== appSettings.activeLanguage
                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        text: qsTr("The language changes after a restart.")
                        color: Theme.label2
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                    }
                    AppButton {
                        text: qsTr("Restart now")
                        iconName: "reset"
                        kind: "filled"
                        size: "sm"
                        onClicked: appSettings.restartApp()
                    }
                }
            }

            // ── запуск ──
            Caption { text: qsTr("Startup"); Layout.leftMargin: 16 }
            Group {
                Layout.fillWidth: true
                Cell {
                    first: true
                    title: qsTr("Start the server on launch")
                    IosSwitch {
                        checked: appSettings.autoStart
                        onToggled: function (c) { appSettings.autoStart = c }
                    }
                }
                Cell {
                    title: qsTr("Uses")
                    mono: true
                    valueText: root.app.modeNames[root.app.connMode] + " · " + root.app.endpoint
                }
            }

            // ── что сохраняется ──
            Caption { text: qsTr("Saved between launches"); Layout.leftMargin: 16 }
            Group {
                Layout.fillWidth: true
                Cell { first: true; title: qsTr("Connection"); valueText: qsTr("mode, address, port, serial port, baud rate") }
                Cell { title: qsTr("Delays"); valueText: qsTr("AT, OBD, jitter") }
                Cell { title: qsTr("Faults"); valueText: qsTr("all chances and times; the switch starts off") }
                Cell { title: qsTr("Values"); valueText: qsTr("mode, transitions, ranges") }
                Cell { title: qsTr("Vehicle"); valueText: qsTr("the last loaded profile") }
                Cell { title: qsTr("Appearance"); valueText: qsTr("theme, accent, language") }
            }
            Text {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                wrapMode: Text.WrapAnywhere
                text: appSettings.filePath
                color: Theme.label3
                font.family: Theme.monoFamily
                font.pixelSize: 12
            }
            RowLayout {
                Layout.fillWidth: true
                AppButton {
                    text: qsTr("Reset all settings")
                    iconName: "trash"
                    kind: "danger"
                    onClicked: root.app.confirmRequested(
                                   qsTr("Reset all settings?"),
                                   qsTr("Delays, faults, value modes, ranges, connection, theme and language go back to defaults. The vehicle profile stays."),
                                   qsTr("Reset"), true,
                                   function () {
                                       appSettings.resetAll()
                                       root.app.resetDefaults()
                                       root.resetAppearance()
                                       root.app.toast(qsTr("Settings reset"), qsTr("Everything is back to defaults"), "acc", "reset")
                                   })
                }
                Item { Layout.fillWidth: true }
            }

            // ── о программе ──
            Caption { text: qsTr("About"); Layout.leftMargin: 16 }
            Group {
                Layout.fillWidth: true
                Cell { first: true; title: qsTr("Version"); mono: true; valueText: Qt.application.version }
                Cell { title: qsTr("Source"); valueText: "github.com/iUnreallx/ELM327-Emulator" }
            }
        }
    }
}
