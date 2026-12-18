import QtQuick
import QtQuick.Layouts

/// Режим значений (ValueSimulator) и время плавного перехода.
ColumnLayout {
    id: root
    required property var app
    spacing: 8

    RowLayout {
        Layout.fillWidth: true
        spacing: 12
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            Text {
                text: qsTr("Values")
                color: Theme.label
                font.family: Theme.fontFamily
                font.pixelSize: 17
                font.weight: Font.DemiBold
            }
            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Theme.label2
                font.family: Theme.fontFamily
                font.pixelSize: 13
                text: valueSim.mode === 0 ? qsTr("Values hold still until you move them")
                    : valueSim.mode === 1 ? qsTr("Every value wanders inside its range (Vehicle page)")
                    : qsTr("A linked drive: speed sets RPM, load, throttle, MAF and fuel use")
            }
        }
        Segmented {
            Layout.preferredWidth: 300
            model: root.app.valueModes
            currentIndex: valueSim.mode
            onPicked: function (i) { root.app.setValueMode(i) }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 12
        Text {
            text: qsTr("Smooth transitions")
            color: Theme.label2
            font.family: Theme.fontFamily
            font.pixelSize: 13
        }
        AppSlider {
            Layout.fillWidth: true
            from: 0
            to: 5000
            stepSize: 100
            value: valueSim.transitionMs
            onMoved: valueSim.transitionMs = value
        }
        Text {
            Layout.preferredWidth: 56
            horizontalAlignment: Text.AlignRight
            text: valueSim.transitionMs === 0 ? qsTr("off") : (valueSim.transitionMs / 1000).toFixed(1) + " s"
            color: Theme.label2
            font.family: Theme.monoFamily
            font.pixelSize: 13
        }
    }
}
