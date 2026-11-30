import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// A flat button with one of the app's line icons, tinted with the theme's
// text color, and its words in a tooltip; or icon and words side by side.
ToolButton {
    id: button

    required property string iconName
    property string tip: ""
    property bool small: false

    focusPolicy: Qt.NoFocus
    display: text === "" ? AbstractButton.IconOnly : AbstractButton.TextBesideIcon
    icon.source: "qrc:/icons/%1.svg".arg(iconName)
    icon.color: theme.foreground
    icon.width: small ? 18 : 20
    icon.height: small ? 18 : 20
    implicitHeight: small ? 34 : 38
    implicitWidth: text === "" ? implicitHeight : implicitContentWidth + leftPadding + rightPadding
    topInset: 0
    bottomInset: 0
    font.pixelSize: 13
    Material.roundedScale: theme.radius
    ToolTip.visible: hovered && tip !== ""
    ToolTip.delay: 400
    ToolTip.text: tip
}
