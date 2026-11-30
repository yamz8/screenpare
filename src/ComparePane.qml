import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One side of Compare: which screen it is, and its picture, which scrolls
// together with the other side's.
Item {
    id: pane

    required property string caption
    required property string title
    required property string details
    required property string source
    // The picture's size in this window's logical pixels.
    required property real pictureWidth
    required property real pictureHeight
    required property bool smoothPicture
    // The size to load the picture at, smaller when zoomed out; 0 for its own.
    property size loadSize: Qt.size(0, 0)
    required property real displayScale
    // The other side, which follows this one's scrolling, and it this one's.
    property var partner: null
    // A second picture to show in the first's place, loaded alongside it so
    // switching between them is instant.
    property string altSource: ""
    property bool showAlt: false
    // Whether every picture asked for is in.
    readonly property bool ready: picture.status === Image.Ready
                                  && (altSource === "" || altPicture.status === Image.Ready)
    readonly property alias view: flick

    function snap(value) {
        return Math.round(value * displayScale) / displayScale
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Which screen, and what this side shows, on one line.
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            Layout.topMargin: 8
            Layout.bottomMargin: 8
            spacing: 8
            Label {
                objectName: "paneTitle"
                text: pane.title
                font.bold: true
                elide: Text.ElideRight
            }
            Label {
                Layout.fillWidth: true
                text: pane.details
                color: theme.colors.dark_foreground || theme.foreground
                font.pixelSize: 12
                elide: Text.ElideRight
            }
            Label {
                text: pane.caption
                color: theme.accent
                font.pixelSize: 12
                font.bold: true
            }
        }

        Flickable {
            id: flick
            objectName: "view"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: Math.max(width, pane.pictureWidth + 16)
            contentHeight: Math.max(height, pane.pictureHeight + 16)
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            ScrollBar.horizontal: ScrollBar {}
            onContentXChanged: if (pane.partner && pane.partner.view.contentX !== contentX) pane.partner.view.contentX = contentX
            onContentYChanged: if (pane.partner && pane.partner.view.contentY !== contentY) pane.partner.view.contentY = contentY

            // Puts the point fx, fy (0 to 1 across the picture) in the middle.
            function centerOnPicture(fx, fy) {
                contentX = pane.snap(Math.max(0, Math.min(contentWidth - width, picture.x + fx * picture.width - width / 2)))
                contentY = pane.snap(Math.max(0, Math.min(contentHeight - height, picture.y + fy * picture.height - height / 2)))
            }
            // Puts the point fx, fy (0 to 1 across the content) in the middle,
            // on a whole device pixel.
            function centerOn(fx, fy) {
                contentX = pane.snap(Math.max(0, Math.min(contentWidth - width, fx * contentWidth - width / 2)))
                contentY = pane.snap(Math.max(0, Math.min(contentHeight - height, fy * contentHeight - height / 2)))
            }

            // Black, so what a screen doesn't show reads
            // as its bars do.
            Rectangle {
                x: picture.x
                y: picture.y
                width: picture.width
                height: picture.height
                color: "black"
            }
            Image {
                id: picture
                objectName: "picture"
                width: pane.pictureWidth
                height: pane.pictureHeight
                x: pane.snap((flick.contentWidth - width) / 2)
                y: pane.snap((flick.contentHeight - height) / 2)
                asynchronous: true
                cache: false
                smooth: pane.smoothPicture
                mipmap: pane.smoothPicture
                // The size to load at is in the address, never in sourceSize:
                // changing sourceSize while a picture loads stalls Qt's loader
                // for good, and the pane stays black.
                visible: !altPicture.visible
                source: pane.source === "" ? ""
                        : "%1/%2x%3".arg(pane.source).arg(pane.loadSize.width).arg(pane.loadSize.height)
            }
            Image {
                id: altPicture
                objectName: "altPicture"
                width: picture.width
                height: picture.height
                x: picture.x
                y: picture.y
                visible: pane.showAlt && status === Image.Ready
                asynchronous: true
                cache: false
                smooth: pane.smoothPicture
                mipmap: pane.smoothPicture
                source: pane.altSource === "" ? ""
                        : "%1/%2x%3".arg(pane.altSource).arg(pane.loadSize.width).arg(pane.loadSize.height)
            }
        }
    }
}
