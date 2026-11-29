import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// One screen in the grid: the media as that screen shows it, in the screen's
// shape, with what it does to the media written underneath.
Item {
    id: tile

    required property var screen
    required property string title
    required property real frameWidth
    required property real frameHeight
    required property bool selected
    // The display's real scale, for rendering tiles sharp.
    required property real displayScale
    signal clicked()
    signal activated()

    readonly property real labelWidth: Math.max(frameWidth, 236)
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
        border.width: tile.selected ? 3 : 1
        border.color: tile.selected ? theme.accent : (theme.colors.selection || theme.foreground)
        radius: Math.min(4, theme.radius)

        Image {
            id: picture
            objectName: "picture"
            anchors.fill: parent
            anchors.margins: parent.border.width
            asynchronous: true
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
        anchors.topMargin: 8
        anchors.horizontalCenter: parent.horizontalCenter
        width: tile.labelWidth
        spacing: 1

        Label {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: tile.title
            font.bold: true
            color: tile.selected ? theme.accent : theme.foreground
            elide: Text.ElideRight
        }
        Label {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: tile.screen.diagonal > 0
                  ? qsTr("%1 × %2 · %3″ · %4 ppi").arg(tile.screen.width).arg(tile.screen.height)
                        .arg(tile.number(tile.screen.diagonal, tile.screen.diagonal % 1 ? 1 : 0))
                        .arg(tile.number(tile.screen.ppi, 0))
                  : qsTr("%1 × %2").arg(tile.screen.width).arg(tile.screen.height)
            font.pixelSize: 12
            color: theme.colors.dark_foreground || theme.foreground
            elide: Text.ElideRight
        }
        Label {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: qsTr("Looks like %1 × %2 at %3").arg(tile.screen.logicalWidth).arg(tile.screen.logicalHeight)
                  .arg(tile.percent(tile.screen.scale))
            font.pixelSize: 12
            color: theme.colors.dark_foreground || theme.foreground
            elide: Text.ElideRight
        }
        Label {
            objectName: "magnification"
            readonly property bool upscaled: tile.screen.magnification > 1.01
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            visible: backend.hasMedia
            text: upscaled ? qsTr("Media at %1, upscaled").arg(tile.percent(tile.screen.magnification))
                           : qsTr("Media at %1").arg(tile.percent(tile.screen.magnification))
            font.pixelSize: 12
            color: upscaled ? (theme.colors.yellow || theme.accent) : (theme.colors.dark_foreground || theme.foreground)
            elide: Text.ElideRight
        }
        Label {
            readonly property real lost: backend.fitMode === 0 ? tile.screen.bars
                                         : backend.fitMode === 1 ? tile.screen.cropped : 0
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            visible: backend.hasMedia && lost > 0.005
            text: backend.fitMode === 0 ? qsTr("Bars cover %1 of the screen").arg(tile.percent(lost))
                                        : qsTr("Crops %1 of the media").arg(tile.percent(lost))
            font.pixelSize: 12
            color: theme.colors.dark_foreground || theme.foreground
            elide: Text.ElideRight
        }
    }
}
