import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A row of choices, one of them picked, in less room than radio buttons: a
// recessed track with the picked choice raised and underlined in the accent,
// so it reads as a switch without a block of color shouting over the bar.
Rectangle {
    id: control

    required property var labels
    required property int current
    // Each choice is named this and its index, for tests to find.
    property string namePrefix: ""
    // Tighter, for a bar short of room.
    property bool compact: false
    signal picked(int index)

    readonly property color tint: theme.foreground
    implicitHeight: 32
    implicitWidth: choices.implicitWidth + 6
    radius: Math.min(6, theme.radius + 2)
    color: Qt.rgba(tint.r, tint.g, tint.b, theme.light ? 0.06 : 0.05)

    RowLayout {
        id: choices
        anchors.fill: parent
        anchors.margins: 3
        spacing: 2

        Repeater {
            model: control.labels
            delegate: Rectangle {
                id: choice
                required property int index
                required property string modelData
                readonly property bool on: index === control.current
                objectName: control.namePrefix + index
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: label.implicitWidth + (control.compact ? 10 : 24)
                radius: Math.min(4, theme.radius)
                color: on ? (theme.light ? theme.background : Qt.rgba(control.tint.r, control.tint.g, control.tint.b, 0.11))
                   : hover.hovered ? Qt.rgba(control.tint.r, control.tint.g, control.tint.b, 0.05)
                   : "transparent"
                clip: true

                Label {
                    id: label
                    anchors.fill: parent
                    anchors.leftMargin: control.compact ? 3 : 8
                    anchors.rightMargin: control.compact ? 3 : 8
                    text: choice.modelData
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    font.pixelSize: 13
                    font.weight: choice.on ? Font.DemiBold : Font.Normal
                    color: choice.on ? theme.foreground : Qt.rgba(control.tint.r, control.tint.g, control.tint.b, 0.72)
                }
                Rectangle {
                    visible: choice.on
                    anchors.bottom: parent.bottom
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Math.min(parent.width - 16, label.contentWidth + 4)
                    height: 2
                    radius: 1
                    color: theme.accent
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
