import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ColumnLayout {
    id: root
    property string label: ""
    property string hint: ""
    property double value: 0.0
    property double from: 0.0
    property double to: 1.0
    property double stepSize: 0.01
    property int decimals: 2
    property string suffix: ""
    signal moved(double nextValue)

    Layout.fillWidth: true
    spacing: 2

    RowLayout {
        Layout.fillWidth: true
        spacing: 8

        Label {
            text: root.label
            color: "#e4e4e7"
            font.pixelSize: 12
            font.weight: Font.DemiBold
            elide: Text.ElideRight
            Layout.fillWidth: true
        }

        Label {
            text: {
                void(translator.language);
                return root.decimals === 0
                    ? Math.round(root.value).toLocaleString(Qt.locale(), 'f', 0) + root.suffix
                    : root.value.toLocaleString(Qt.locale(), 'f', root.decimals) + root.suffix;
            }
            color: theme.accent
            font.pixelSize: 11
            font.family: "monospace"
        }
    }

    Label {
        visible: root.hint.length > 0
        text: root.hint
        color: "#71717a"
        font.pixelSize: 10
        wrapMode: Text.WordWrap
        Layout.fillWidth: true
    }

    Slider {
        id: control
        Layout.fillWidth: true
        Layout.preferredHeight: 26
        Material.accent: theme.accent
        Material.roundedScale: theme.radius
        from: root.from
        to: root.to
        stepSize: root.stepSize
        value: root.value
        onMoved: root.moved(control.value)
    }
}
