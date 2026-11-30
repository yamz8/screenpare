import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// One of the two screens Compare puts side by side: a flat drop-down as wide
// as its longest name, so the pair reads as one phrase in the bar.
ComboBox {
    flat: true
    focusPolicy: Qt.NoFocus
    implicitContentWidthPolicy: ComboBox.WidestText
    implicitHeight: 36
    topInset: 0
    bottomInset: 0
    font.pixelSize: 13
    font.weight: Font.DemiBold
    Material.roundedScale: theme.radius
    // A quiet chip, like the view switch beside it, rather than an outline.
    background: Rectangle {
        implicitWidth: 120
        implicitHeight: 36
        radius: Math.min(6, theme.radius + 2)
        color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b,
                       parent.pressed ? 0.12 : parent.hovered ? 0.09 : 0.05)
    }
}
