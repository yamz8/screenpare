import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// One screen in the grid: the media as that screen shows it, in the screen's
// shape, badged with how sharp it looks next to the reference, and named
// underneath. The rest of what it does to the media is in the pixel view.
Item {
    id: tile

    required property var screen
    required property string title
    required property real frameWidth
    required property real frameHeight
    required property bool selected
    // The display's real scale, for rendering tiles sharp.
    required property real displayScale
    // How it compares with the reference: {kind, ratio}, or empty.
    property var verdict: ({})
    signal clicked()
    signal activated()

    readonly property real labelWidth: Math.max(frameWidth, 200)
    implicitWidth: labelWidth
    implicitHeight: frameRect.height + details.implicitHeight + 10

    function number(value, decimals) {
        // Read so the text follows a language switch.
        void translator.language
        return Number(value).toLocaleString(Qt.locale(), 'f', decimals)
    }
    function percent(value) {
        return qsTr("%1%").arg(number(value * 100, 0))
    }

    Rectangle {
        id: frameRect
        objectName: "frame"
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.round(tile.frameWidth) + 2 * border.width
        height: Math.round(tile.frameHeight) + 2 * border.width
        color: "black"
        border.width: tile.selected ? 2 : 1
        border.color: tile.selected ? theme.accent
                      : Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.14)
        radius: Math.min(4, theme.radius)

        Image {
            id: picture
            objectName: "picture"
            anchors.fill: parent
            anchors.margins: parent.border.width
            asynchronous: true
            retainWhileLoading: true
            smooth: true
            mipmap: true
            fillMode: Image.Stretch
            sourceSize: Qt.size(Math.max(1, Math.round(width * tile.displayScale)),
                                Math.max(1, Math.round(height * tile.displayScale)))
            source: backend.hasMedia
                    ? "image://screen/%1x%2/%3".arg(tile.screen.width).arg(tile.screen.height).arg(backend.revision)
                    : ""
        }

        BusyIndicator {
            anchors.centerIn: parent
            width: 32
            height: 32
            running: picture.status === Image.Loading && picture.width > 40
            visible: running
        }

        // How sharp it looks next to the reference, from its own distance.
        Rectangle {
            id: badge
            objectName: "badge"
            readonly property string kind: tile.verdict && tile.verdict.kind ? tile.verdict.kind : ""
            visible: kind !== "" && backend.hasMedia
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.margins: parent.border.width + 6
            width: badgeText.implicitWidth + 12
            height: badgeText.implicitHeight + 4
            radius: Math.min(4, theme.radius + 1)
            color: kind === "reference" ? Qt.rgba(0.95, 0.96, 0.98, 0.9)
                 : kind === "same" || kind === "sharper" ? (theme.colors.green || "#9ece6a")
                 : tile.verdict.ratio < 0.8 ? (theme.colors.red || "#f7768e")
                 : (theme.colors.yellow || "#e0af68")
            Label {
                id: badgeText
                objectName: "badgeText"
                anchors.centerIn: parent
                text: badge.kind === "reference" ? qsTr("Reference")
                    : badge.kind === "same" ? qsTr("As sharp")
                    : badge.kind === "sharper" ? qsTr("Sharper")
                    : tile.percent(tile.verdict.ratio || 0)
                font.pixelSize: 11
                font.weight: Font.Bold
                color: "#16171f"
            }
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: tile.clicked()
            onDoubleClicked: tile.activated()
        }
    }

    ColumnLayout {
        id: details
        anchors.top: frameRect.bottom
        anchors.topMargin: 10
        anchors.horizontalCenter: parent.horizontalCenter
        width: tile.labelWidth
        spacing: 2

        Label {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: tile.title
            font.weight: Font.DemiBold
            color: tile.selected ? theme.accent : theme.foreground
            elide: Text.ElideRight
        }
        Row {
            Layout.alignment: Qt.AlignHCenter
            Layout.maximumWidth: tile.labelWidth
            spacing: 6
            Label {
                text: tile.screen.diagonal > 0
                      ? qsTr("%1 × %2 · %3″").arg(tile.screen.width).arg(tile.screen.height)
                            .arg(tile.number(tile.screen.diagonal, tile.screen.diagonal % 1 ? 1 : 0))
                      : qsTr("%1 × %2").arg(tile.screen.width).arg(tile.screen.height)
                font.pixelSize: 12
                color: theme.colors.dark_foreground || theme.foreground
            }
            // Only worth a word when the file is blown up past its pixels.
            Label {
                objectName: "magnification"
                visible: backend.hasMedia && tile.screen.magnification > 1.01
                text: qsTr("upscaled %1").arg(tile.percent(tile.screen.magnification))
                font.pixelSize: 12
                color: theme.colors.yellow || theme.accent
            }
        }
    }
}
