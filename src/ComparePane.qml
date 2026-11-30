import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One side of Compare: its picture, which scrolls together with the other
// side's, labelled on the picture itself with which screen it is.
Item {
    id: pane

    required property string title
    required property string details
    // The difference's colors, in a key on the picture.
    property bool legend: false
    readonly property var legendItems: [
        { color: "#ffdc28", text: qsTr("A little different") },
        { color: "#ff2814", text: qsTr("Very different") },
        { color: "#e628dc", text: qsTr("Shown on only one") }
    ]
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
    // Or the second picture shown left of a divider, swipeAt (0 to 1) across
    // the view, which dragging moves; each side named.
    property bool swipe: false
    property real swipeAt: 0.5
    property string name: ""
    property string altName: ""
    signal swiped(real at)
    // Whether every picture asked for is in.
    readonly property bool ready: picture.status === Image.Ready
                                  && (altSource === "" || altPicture.status === Image.Ready)
    readonly property alias view: flick
    // Where the picture's top-left corner is in the view, so labels sit on
    // the picture rather than in the empty space around a fitted one.
    readonly property real pictureLeft: picture.x - flick.contentX
    readonly property real pictureTop: picture.y - flick.contentY

    function snap(value) {
        return Math.round(value * displayScale) / displayScale
    }

    Rectangle {
        anchors.fill: parent
        color: theme.background
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Flickable {
            id: flick

            // Which screen this is, over the view rather than in what
            // scrolls. The swipe names its two sides at the divider instead.
            Rectangle {
                parent: flick
                z: 2
                visible: !pane.swipe && pane.title !== ""
                x: Math.max(12, pane.pictureLeft + 12)
                y: Math.max(12, pane.pictureTop + 12)
                width: tagRow.implicitWidth + 18
                height: tagRow.implicitHeight + 10
                radius: Math.min(5, theme.radius + 1)
                color: Qt.rgba(0.04, 0.045, 0.06, 0.74)
                Row {
                    id: tagRow
                    anchors.centerIn: parent
                    spacing: 8
                    Label {
                        objectName: "paneTitle"
                        text: pane.title
                        font.pixelSize: 12
                        font.weight: Font.Bold
                        color: "white"
                    }
                    Label {
                        objectName: "paneDetails"
                        text: pane.details
                        font.pixelSize: 12
                        color: "#c4c8d6"
                    }
                }
            }
            // What the difference's colors mean.
            Rectangle {
                objectName: "legend"
                parent: flick
                z: 2
                visible: pane.legend
                x: Math.max(12, pane.pictureLeft + 12)
                y: Math.min(flick.height, pane.pictureTop + picture.height) - height - 12
                // Narrow, it wraps rather than running off the picture.
                readonly property real room: Math.max(120, Math.min(flick.width, pane.pictureLeft + picture.width) - x - 12)
                width: Math.min(legendOneLine.implicitWidth, room - 18) + 18
                height: legendRow.height + 10
                radius: Math.min(5, theme.radius + 1)
                color: Qt.rgba(0.04, 0.045, 0.06, 0.74)
                Flow {
                    id: legendRow
                    anchors.centerIn: parent
                    width: Math.min(legendOneLine.implicitWidth, parent.room - 18)
                    spacing: 14
                    Repeater {
                        model: pane.legendItems
                        delegate: Row {
                            required property var modelData
                            spacing: 6
                            Rectangle {
                                anchors.verticalCenter: parent.verticalCenter
                                width: 8
                                height: 8
                                radius: 4
                                color: modelData.color
                            }
                            Label {
                                text: modelData.text
                                font.pixelSize: 12
                                color: "#dfe2ec"
                            }
                        }
                    }
                }
                // The key on one line, unseen, to measure how wide it wants.
                Row {
                    id: legendOneLine
                    visible: false
                    spacing: 14
                    Repeater {
                        model: pane.legendItems
                        delegate: Row {
                            required property var modelData
                            spacing: 6
                            Rectangle {
                                anchors.verticalCenter: parent.verticalCenter
                                width: 8
                                height: 8
                                radius: 4
                                color: modelData.color
                            }
                            Label {
                                text: modelData.text
                                font.pixelSize: 12
                                color: "#dfe2ec"
                            }
                        }
                    }
                }
            }

            // The swipe's divider, over the view rather than in what scrolls,
            // and the screens on each side of it.
            Item {
                id: divider
                objectName: "divider"
                parent: flick
                visible: pane.swipe
                anchors.fill: parent
                z: 2
                readonly property real at: pane.snap(pane.swipeAt * width)
                Rectangle {
                    x: divider.at - 1
                    width: 2
                    height: parent.height
                    color: theme.accent
                }
                Rectangle {
                    x: divider.at - width / 2
                    y: (parent.height - height) / 2
                    width: 28
                    height: 28
                    radius: 14
                    color: theme.accent
                    Label {
                        anchors.centerIn: parent
                        text: "‹›"
                        color: theme.background
                        font.bold: true
                    }
                }
                Repeater {
                    model: [{ text: pane.altName, left: true }, { text: pane.name, left: false }]
                    delegate: Label {
                        required property var modelData
                        x: modelData.left ? divider.at - width - 10 : divider.at + 10
                        y: Math.max(12, pane.pictureTop + 12)
                        visible: modelData.left ? x > 4 : x + width < divider.width - 4
                        text: modelData.text
                        font.pixelSize: 12
                        font.bold: true
                        color: "white"
                        padding: 4
                        leftPadding: 8
                        rightPadding: 8
                        background: Rectangle { color: Qt.rgba(0.04, 0.045, 0.06, 0.74); radius: Math.min(5, theme.radius + 1) }
                    }
                }
                // The handle is the whole line, a little wider to grab.
                MouseArea {
                    objectName: "dividerHandle"
                    x: divider.at - 12
                    width: 24
                    height: parent.height
                    cursorShape: Qt.SplitHCursor
                    preventStealing: true
                    onPositionChanged: mouse => {
                        if (pressed)
                            pane.swiped(Math.max(0, Math.min(1, mapToItem(divider, mouse.x, 0).x / divider.width)))
                    }
                }
            }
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
                // A new comparison replaces the old picture once it's in,
                // never through black.
                retainWhileLoading: true
                smooth: pane.smoothPicture
                mipmap: pane.smoothPicture
                // The size to load at is in the address, never in sourceSize:
                // changing sourceSize while a picture loads stalls Qt's loader
                // for good, and the pane stays black.
                visible: !(pane.showAlt && altPicture.visible)
                source: pane.source === "" ? ""
                        : "%1/%2x%3".arg(pane.source).arg(pane.loadSize.width).arg(pane.loadSize.height)
            }
            // Swiping, only what's left of the divider shows.
            Item {
                x: picture.x
                y: picture.y
                width: pane.swipe ? Math.max(0, Math.min(picture.width, pane.snap(flick.contentX + pane.swipeAt * flick.width) - picture.x))
                                  : picture.width
                height: picture.height
                clip: pane.swipe
                Image {
                    id: altPicture
                    objectName: "altPicture"
                    width: picture.width
                    height: picture.height
                    visible: (pane.showAlt || pane.swipe) && (status === Image.Ready || status === Image.Loading)
                    asynchronous: true
                    cache: false
                    retainWhileLoading: true
                    smooth: pane.smoothPicture
                    mipmap: pane.smoothPicture
                    source: pane.altSource === "" ? ""
                            : "%1/%2x%3".arg(pane.altSource).arg(pane.loadSize.width).arg(pane.loadSize.height)
                }
            }
        }
    }
}
