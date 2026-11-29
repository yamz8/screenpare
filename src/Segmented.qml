import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A row of choices, one of them picked, in less room than radio buttons.
Rectangle {
    id: control

    required property var labels
    required property int current
    // Each choice is named this and its index, for tests to find.
    property string namePrefix: ""
    signal picked(int index)

    implicitHeight: 32
    radius: Math.min(4, theme.radius)
    color: "transparent"
    border.color: theme.colors.selection || theme.foreground
    clip: true

    RowLayout {
        anchors.fill: parent
        anchors.margins: 1
        spacing: 0

        Repeater {
            model: control.labels
            delegate: Rectangle {
                id: choice
                required property int index
                required property string modelData
                objectName: control.namePrefix + index
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 1
                radius: Math.max(0, control.radius - 1)
                color: index === control.current ? theme.accent
                       : hover.hovered ? Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.08)
                       : "transparent"

                Label {
                    anchors.fill: parent
                    anchors.leftMargin: 4
                    anchors.rightMargin: 4
                    text: choice.modelData
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    font.pixelSize: 13
                    color: choice.index === control.current ? theme.accentForeground : theme.foreground
                }
                HoverHandler {
                    id: hover
                    cursorShape: Qt.PointingHandCursor
                }
                TapHandler {
                    onTapped: control.picked(choice.index)
                }
            }
        }
    }
}
