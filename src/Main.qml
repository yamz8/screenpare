import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1280
    height: 800
    minimumWidth: 800
    minimumHeight: 520
    visible: true
    title: backend.hasMedia ? "%1 — Screenpare".arg(backend.fileName) : "Screenpare"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property color muted: theme.colors.dark_foreground || theme.foreground
    readonly property color panel: theme.colors.lighter_background || Qt.darker(theme.background, theme.light ? 1.04 : 0.8)

    // 0 is the grid of every screen; 1 is the selected screen at its own
    // pixels; 2 compares two screens side by side, which a file opens in.
    property int mode: 2
    Component.onCompleted: backend.comparing = mode === 2
    // The screens shown, in order, and which of them is selected.
    readonly property var shown: backend.screens.filter(s => s.enabled)
    property int selected: 0
    readonly property var current: shown.length > 0 ? shown[Math.min(selected, shown.length - 1)] : null
    // The height of a screen in the grid, changed with + and -.
    property real tileSize: 170
    // Draws every screen at its real size relative to the others.
    property bool trueScale: false
    // In the detail view, 1 is one screen pixel per pixel of this display.
    property real zoom: 1
    // The pixel view stays on the middle while the window settles its size,
    // until it's scrolled or zoomed.
    property bool detailCentering: false
    // The display's real scale: Screen.devicePixelRatio rounds a fractional
    // scale up on Wayland, which would make 100% too small.
    readonly property real displayScale: backend.displayScale > 0 ? backend.displayScale : Screen.devicePixelRatio

    // What Compare shows beside the reference: where the other screen
    // differs ("difference"), its "picture", a "flicker" between the two in
    // place, which shows what changes as movement, and the eye is quick to
    // catch movement, or a "swipe": one picture across the window, the
    // reference's left of a divider and the other screen's right of it.
    property string show: "difference"
    // The still view (difference or picture) to go back to from the others.
    property string still: "difference"
    onShowChanged: {
        if (show === "difference" || show === "picture")
            still = show
        // The swipe is wider, so the spots found for the old view no longer fit.
        forgetSpots()
    }
    readonly property bool showDifference: show === "difference"
    readonly property bool flicker: show === "flicker"
    readonly property bool swipe: show === "swipe"
    // Flicker and swipe toggle, back to the still view.
    function toggleShow(view) {
        show = show === view ? still : view
    }
    // From the flicker or the swipe, it goes to the difference.
    function toggleDifference() {
        show = show === "difference" ? "picture" : "difference"
    }
    // Which picture the flicker is on: the reference's, or the other screen's.
    property bool flickerOnReference: false
    // Where the swipe's divider is, 0 to 1 across the view.
    property real swipeAt: 0.5
    // The view Compare zooms and scrolls by: the reference's, or in the
    // swipe, the one pane there is.
    readonly property var compareView: swipe ? targetPane.view : referencePane.view
    // The places it differs most, worst first, found for the view at 100%
    // when W is first pressed (null till then), and the one in view.
    property var spots: null
    property int spot: -1
    function worstSpot() {
        if (spots === null)
            spots = backend.worstSpots(compareView.width * displayScale, compareView.height * displayScale)
        if (spots.length === 0)
            return
        spot = (spot + 1) % spots.length
        setZoom(1)
        Qt.callLater(goToSpot)
    }
    function goToSpot() {
        if (spots && spot >= 0 && spot < spots.length)
            compareView.centerOnPicture(spots[spot].x, spots[spot].y)
    }
    function forgetSpots() {
        spots = null
        spot = -1
    }
    readonly property int compareRevision: backend.compareRevision
    onCompareRevisionChanged: forgetSpots()
    // The bar along the top, hidden with H for the whole window.
    property bool toolbarShown: true
    // The size to load a comparison picture at: halved for every halving of
    // the zoom below 100%, so zoomed out it's shrunk once, carefully, rather
    // than by the graphics card, and reloads only at each halving.
    readonly property size compareLoadSize: {
        const halvings = zoomNow >= 1 || !(zoomNow > 0) ? 0 : Math.floor(Math.log(1 / zoomNow) / Math.LN2)
        if (!(halvings > 0) || backend.compareWidth <= 0)
            return Qt.size(0, 0)
        const f = Math.pow(2, halvings)
        return Qt.size(Math.ceil(backend.compareWidth / f), Math.ceil(backend.compareHeight / f))
    }
    // Compare opens fitted to the window, and stays fitted until zoomed.
    property bool compareFitted: true
    // Until the panes are laid out they have no room, which would make the
    // fit nonsense (negative), so it waits at 100% for them.
    readonly property real compareFitZoom: backend.compareWidth > 0 && compareView.width > 32
                                           && compareView.height > 32
        ? Math.min((compareView.width - 16) / backend.compareWidth,
                   (compareView.height - 16) / backend.compareHeight) * displayScale
        : 1
    // Compare asks for its pictures once its panes have their size, so the
    // first picture is already the right one.
    readonly property bool compareLaidOut: referencePane.view.width > 32 && referencePane.view.height > 32
    // The zoom in effect: in the pixel view, or in Compare.
    readonly property real zoomNow: mode === 2 && compareFitted ? compareFitZoom : zoom
    readonly property var activeView: mode === 2 ? compareView : detailView
    function screenById(id) {
        return backend.screens.find(s => s.id === id) || null
    }
    readonly property var referenceScreen: screenById(backend.compareReference)
    readonly property var targetScreen: screenById(backend.compareTarget)
    function percent(value) {
        return qsTr("%1%").arg(number(value * 100, 0))
    }
    function specs(s) {
        if (!s)
            return ""
        return s.diagonal > 0
               ? qsTr("%1 × %2 · %3″ · %4 ppi").arg(s.width).arg(s.height)
                     .arg(number(s.diagonal, s.diagonal % 1 ? 1 : 0)).arg(number(s.ppi, 0))
               : qsTr("%1 × %2").arg(s.width).arg(s.height)
    }
    // The verdict in words: how the screen compared with looks next to the
    // reference, to the eye, each from its own distance.
    function verdictText() {
        const v = backend.verdict
        if (!v.kind)
            return qsTr("Comparing…")
        const a = screenName(targetScreen), b = screenName(referenceScreen)
        const cm = number(v.target.distance, 0)
        if (v.kind === "same")
            return qsTr("%1 looks as sharp as %2 from %3 cm").arg(a).arg(b).arg(cm)
        if (v.kind === "sharper")
            return qsTr("%1 looks sharper than %2 from %3 cm").arg(a).arg(b).arg(cm)
        return qsTr("%1 looks %2 as sharp as %3 from %4 cm").arg(a).arg(percent(v.ratio)).arg(b).arg(cm)
    }
    // Why, in pixels per degree of view.
    function verdictReason() {
        const v = backend.verdict
        if (!v.kind)
            return ""
        const a = screenName(targetScreen), b = screenName(referenceScreen)
        const t = v.target, r = v.reference
        if (v.kind === "same") {
            if (t.limit === "eye" && r.limit === "eye")
                return qsTr("Both are past what 20/20 eyes see, about 60 pixels per degree of view.")
            if (t.limit === "file" || r.limit === "file")
                return qsTr("The file has no more detail for %1 to show.").arg(t.sharpness > r.sharpness ? a : b)
            return qsTr("Both give the eye about %1 pixels per degree of view.").arg(number(t.sharpness, 0))
        }
        if (v.kind === "softer") {
            const reason = t.limit === "file"
                ? qsTr("%1 blows the file up to %2 pixels per degree of view at %3 cm; %4 gives the eye %5.")
                : qsTr("%1 gives %2 pixels per degree of view at %3 cm; %4 gives the eye %5.")
            return reason.arg(a).arg(number(t.sharpness, 0)).arg(number(t.distance, 0)).arg(b).arg(number(r.sharpness, 0))
                   + " " + qsTr("From %1 cm it looks as sharp.").arg(number(Math.ceil(v.sameFrom), 0))
        }
        return qsTr("%1 gives the eye %2 pixels per degree of view at %3 cm; %4 gives %5.")
                   .arg(a).arg(number(t.sharpness, 0)).arg(number(t.distance, 0)).arg(b).arg(number(r.sharpness, 0))
    }
    function compare() {
        // The screen picked in the grid is the one compared with.
        if (mode !== 2 && current && current.id !== backend.compareReference)
            backend.compareTarget = current.id
        mode = 2
    }

    function screenName(s) {
        if (!s)
            return ""
        switch (s.id) {
        case "this": return qsTr("This screen")
        case "phone": return qsTr("Phone")
        case "tablet": return qsTr("Tablet")
        case "laptop-fhd": return qsTr("Laptop")
        case "laptop-hidpi": return qsTr("HiDPI laptop")
        case "desktop-fhd": return qsTr("Desktop monitor")
        case "desktop-qhd": return qsTr("QHD monitor")
        case "desktop-4k": return qsTr("4K monitor")
        case "6k": return qsTr("6K display")
        case "ultrawide": return qsTr("Ultrawide")
        case "tv": return qsTr("Television")
        }
        return s.name
    }
    function number(value, decimals) {
        void translator.language
        return Number(value).toLocaleString(Qt.locale(), 'f', decimals)
    }
    function clock(seconds) {
        const minutes = Math.floor(seconds / 60)
        const rest = seconds - minutes * 60
        return minutes + ":" + (rest < 10 ? "0" : "") + number(rest, 1)
    }
    function errorText() {
        switch (backend.errorKind) {
        case "unreadable": return qsTr("Can't open %1 as an image or a video.").arg(backend.errorDetail)
        case "noffmpeg": return qsTr("Videos need %1, which isn't installed. Install ffmpeg to compare videos.").arg(backend.errorDetail)
        case "noframe": return qsTr("ffmpeg couldn't read a frame: %1").arg(backend.errorDetail)
        case "picker": return backend.errorDetail
        }
        return ""
    }
    // How big a screen is drawn in the grid. Its shape always; its size the
    // same height for every screen, or in proportion to its physical size.
    readonly property real maxPhysicalWidth: Math.max(1, ...shown.map(s => s.physicalWidth))
    readonly property real pixelsPerInch: Math.min(tileSize / 7, Math.max(10, grid.width - 64) / maxPhysicalWidth)
    function frameSize(s) {
        if (trueScale)
            return Qt.size(s.physicalWidth * pixelsPerInch, s.physicalHeight * pixelsPerInch)
        return Qt.size(tileSize * s.width / s.height, tileSize)
    }
    function select(index) {
        if (shown.length > 0)
            selected = (index + shown.length) % shown.length
    }
    function bigger() {
        if (mode !== 0)
            zoomBy(1.25)
        else
            tileSize = Math.min(420, tileSize * 1.2)
    }
    // The nearest logical position that falls on a whole device pixel.
    function snap(value) {
        return Math.round(value * displayScale) / displayScale
    }
    // Zooming keeps the middle of what's in view in the middle.
    function setZoom(value) {
        const view = activeView
        const fx = (view.contentX + view.width / 2) / view.contentWidth
        const fy = (view.contentY + view.height / 2) / view.contentHeight
        zoom = Math.max(0.05, Math.min(8, value))
        detailCentering = false
        if (mode === 2)
            compareFitted = false
        Qt.callLater(view.centerOn, fx, fy)
    }
    function zoomBy(factor) {
        setZoom(zoomNow * factor)
    }
    function fitZoom() {
        if (mode === 2) {
            forgetSpots()
            compareFitted = true
            return
        }
        if (!current)
            return
        setZoom(Math.min(1, Math.min((detailView.width - 32) / current.width, (detailView.height - 32) / current.height)
                            * win.displayScale))
    }

    Shortcut { sequence: "?"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Q"; onActivated: Qt.quit() }
    Shortcut { sequence: "O"; onActivated: backend.openDialog() }
    Shortcut { sequence: "Ctrl+O"; onActivated: backend.openDialog() }
    // One sequence each, so `omarchy agent look --keys` can press them.
    // In Compare, Space flips between the other screen and the difference.
    Shortcut {
        sequence: "Space"
        enabled: backend.hasMedia && (win.shown.length > 0 || win.mode === 2)
        onActivated: win.mode === 2 ? win.toggleDifference() : win.mode = win.mode === 0 ? 1 : 0
    }
    Shortcut {
        sequence: "Return"
        enabled: backend.hasMedia && (win.shown.length > 0 || win.mode === 2)
        onActivated: win.mode === 2 ? win.toggleDifference() : win.mode = win.mode === 0 ? 1 : 0
    }
    Shortcut { sequence: "C"; enabled: backend.hasMedia; onActivated: win.mode === 2 ? win.mode = 0 : win.compare() }
    Shortcut { sequence: "H"; onActivated: win.toolbarShown = !win.toolbarShown }
    Shortcut { sequence: "V"; onActivated: viewMenu.opened ? viewMenu.close() : viewMenu.open() }
    Shortcut { sequence: "D"; enabled: win.mode === 2; onActivated: win.toggleDifference() }
    Shortcut { sequence: "X"; enabled: win.mode === 2; onActivated: win.toggleShow("flicker") }
    Shortcut { sequence: "S"; enabled: win.mode === 2; onActivated: win.toggleShow("swipe") }
    Shortcut { sequence: "W"; enabled: win.mode === 2 && backend.compareWidth > 0; onActivated: win.worstSpot() }
    // Twice a second, about as fast as the eye still tells the two apart, and
    // only once both pictures are in, so neither side ever flashes black.
    Timer {
        interval: 500
        repeat: true
        running: win.flicker && win.mode === 2 && targetPane.ready
        onRunningChanged: win.flickerOnReference = false
        onTriggered: win.flickerOnReference = !win.flickerOnReference
    }
    Shortcut { sequence: "Escape"; enabled: win.mode !== 0; onActivated: win.mode = 0 }
    // In Compare, the arrows change the screen compared with.
    function next(delta) {
        if (rightToLeft)
            delta = -delta
        if (mode === 2)
            backend.stepTarget(delta)
        else
            select(selected + delta)
    }
    Shortcut { sequence: "Right"; onActivated: win.next(1) }
    Shortcut { sequence: "Left"; onActivated: win.next(-1) }
    Shortcut { sequence: "F"; onActivated: backend.cycleFit() }
    Shortcut { sequence: "T"; onActivated: win.trueScale = !win.trueScale }
    Shortcut { sequence: "G"; onActivated: backend.grayscale = !backend.grayscale }
    Shortcut { sequence: "R"; onActivated: backend.resetAdjustments() }
    Shortcut { sequence: "+"; onActivated: win.bigger() }
    Shortcut { sequence: "="; onActivated: win.bigger() }
    Shortcut {
        sequence: "-"
        onActivated: win.mode !== 0 ? win.zoomBy(0.8) : win.tileSize = Math.max(80, win.tileSize / 1.2)
    }
    Shortcut { sequence: "1"; enabled: win.mode !== 0; onActivated: win.setZoom(1) }
    Shortcut { sequence: "0"; enabled: win.mode !== 0; onActivated: win.fitZoom() }
    Shortcut { sequence: "."; enabled: backend.video; onActivated: backend.step(1) }
    Shortcut { sequence: ","; enabled: backend.video; onActivated: backend.step(-1) }
    Shortcut { sequence: ">"; enabled: backend.video; onActivated: backend.step(10) }
    Shortcut { sequence: "<"; enabled: backend.video; onActivated: backend.step(-10) }

    // The pixel view opens at 100% on the middle of the screen, not its corner.
    // A comparison of a new size (the first, or another reference) starts in
    // the middle, as the pixel view does.
    readonly property int compareWidth: backend.compareWidth
    readonly property int compareHeight: backend.compareHeight
    onCompareWidthChanged: if (mode === 2) Qt.callLater(compareView.centerOn, 0.5, 0.5)
    onCompareHeightChanged: if (mode === 2) Qt.callLater(compareView.centerOn, 0.5, 0.5)

    onModeChanged: {
        backend.comparing = mode === 2
        if (mode === 1) {
            zoom = 1
            detailCentering = true
            Qt.callLater(detailView.centerOn, 0.5, 0.5)
        } else if (mode === 2) {
            compareFitted = true
        }
    }
    // Moving to another screen in the pixel view starts it in the middle too.
    onCurrentChanged: if (mode === 1) Qt.callLater(detailView.centerOn, 0.5, 0.5)

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // One slim bar: the file, what's compared, and a menu for the
            // rest. H hides it for the whole window.
            Rectangle {
                id: toolbar
                objectName: "toolbar"
                Layout.fillWidth: true
                Layout.preferredHeight: win.toolbarShown ? 52 : 0
                visible: win.toolbarShown
                color: win.panel

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 8

                    Button {
                        id: openButton
                        objectName: "openButton"
                        text: qsTr("Open")
                        highlighted: true
                        focusPolicy: Qt.NoFocus
                        topInset: 0
                        bottomInset: 0
                        implicitHeight: 34
                        Material.roundedScale: theme.radius
                        onClicked: backend.openDialog()
                        contentItem: Label {
                            text: openButton.text
                            font: openButton.font
                            color: theme.accentForeground
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 60
                        Layout.leftMargin: 4
                        spacing: 0
                        Label {
                            objectName: "fileName"
                            Layout.fillWidth: true
                            visible: backend.hasMedia
                            text: backend.fileName
                            font.bold: true
                            font.pixelSize: 13
                            elide: Text.ElideMiddle
                        }
                        Label {
                            objectName: "mediaSize"
                            Layout.fillWidth: true
                            visible: backend.hasMedia
                            text: backend.video
                                  ? qsTr("%1 × %2 · frame at %3 of %4").arg(backend.mediaWidth).arg(backend.mediaHeight)
                                        .arg(win.clock(backend.position)).arg(win.clock(backend.duration))
                                  : qsTr("%1 × %2 pixels").arg(backend.mediaWidth).arg(backend.mediaHeight)
                            color: win.muted
                            font.pixelSize: 11
                            elide: Text.ElideRight
                        }
                    }

                    // What Compare puts side by side.
                    ComboBox {
                        objectName: "referenceBox"
                        Layout.preferredWidth: 168
                        visible: win.mode === 2 && backend.hasMedia
                        flat: true
                        focusPolicy: Qt.NoFocus
                        implicitHeight: 36
                        topInset: 0
                        bottomInset: 0
                        font.pixelSize: 13
                        Material.roundedScale: theme.radius
                        model: backend.screens.map(s => win.screenName(s))
                        currentIndex: backend.screens.findIndex(s => s.id === backend.compareReference)
                        onActivated: index => backend.compareReference = backend.screens[index].id
                    }
                    Label {
                        visible: win.mode === 2 && backend.hasMedia
                        text: qsTr("vs")
                        color: win.muted
                    }
                    ComboBox {
                        objectName: "targetBox"
                        Layout.preferredWidth: 168
                        visible: win.mode === 2 && backend.hasMedia
                        flat: true
                        focusPolicy: Qt.NoFocus
                        implicitHeight: 36
                        topInset: 0
                        bottomInset: 0
                        font.pixelSize: 13
                        Material.roundedScale: theme.radius
                        model: backend.screens.map(s => win.screenName(s))
                        currentIndex: backend.screens.findIndex(s => s.id === backend.compareTarget)
                        onActivated: index => backend.compareTarget = backend.screens[index].id
                    }
                    Segmented {
                        readonly property var views: ["difference", "picture", "flicker", "swipe"]
                        Layout.preferredWidth: 340
                        Layout.leftMargin: 4
                        visible: win.mode === 2 && backend.hasMedia
                        namePrefix: "show"
                        labels: [qsTr("Difference"), qsTr("Picture"), qsTr("Flicker"), qsTr("Swipe")]
                        current: views.indexOf(win.show)
                        onPicked: index => win.show = views[index]
                    }
                    ToolButton {
                        id: viewButton
                        objectName: "viewButton"
                        text: "⚙"
                        font.pixelSize: 18
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        // Marks settings that are changing the picture.
                        Rectangle {
                            visible: backend.adjusted || backend.fitMode !== 0
                            width: 7
                            height: 7
                            radius: 3.5
                            color: theme.accent
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 8
                        }
                        onClicked: viewMenu.opened ? viewMenu.close() : viewMenu.open()
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("View settings (V)")
                    }
                }
            }
            // A video's position, only for a video.
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 32
                visible: win.toolbarShown && backend.video && backend.duration > 0
                color: win.panel
                Slider {
                    id: position
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    focusPolicy: Qt.NoFocus
                    from: 0
                    to: Math.max(0.1, backend.duration)
                    value: backend.position
                    // One grab when the handle is let go, not one per
                    // pixel it moves.
                    onPressedChanged: if (!pressed) backend.seek(value)
                }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                visible: win.toolbarShown
                color: theme.colors.selection || win.muted
                opacity: 0.5
            }

            StackLayout {
                id: pages
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: !backend.hasMedia ? 0 : win.mode + 1

                // Nothing open yet: say what to do.
                Item {
                    ColumnLayout {
                        anchors.centerIn: parent
                        width: Math.min(parent.width - 64, 460)
                        spacing: 12
                        Label {
                            objectName: "emptyTitle"
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.Wrap
                            text: backend.busy ? qsTr("Opening…") : qsTr("Drop an image or a video here")
                            font.pixelSize: 24
                        }
                        Label {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.Wrap
                            visible: !backend.busy
                            text: qsTr("or press O to open one, and see it on a phone, laptops, monitors and a television side by side.")
                            color: win.muted
                        }
                    }
                }

                // Every screen at once.
                Item {
                    Flickable {
                        id: grid
                        objectName: "grid"
                        anchors.fill: parent
                        anchors.topMargin: errorBar.visible ? errorBar.height : 0
                        contentWidth: width
                        contentHeight: flow.implicitHeight + 48
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar {}

                        Flow {
                            id: flow
                            x: 24
                            y: 24
                            width: grid.width - 48
                            spacing: 28

                            Repeater {
                                model: win.shown
                                delegate: ScreenTile {
                                    required property int index
                                    required property var modelData
                                    objectName: "tile" + index
                                    screen: modelData
                                    title: win.screenName(modelData)
                                    frameWidth: win.frameSize(modelData).width
                                    frameHeight: win.frameSize(modelData).height
                                    selected: win.selected === index
                                    displayScale: win.displayScale
                                    onClicked: win.selected = index
                                    onActivated: { win.selected = index; win.mode = 1 }
                                }
                            }
                        }
                    }
                    Label {
                        anchors.centerIn: parent
                        visible: win.shown.length === 0
                        text: qsTr("Pick at least one screen on the left")
                        color: win.muted
                    }
                }

                // The selected screen, pixel for pixel.
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.topMargin: errorBar.visible ? errorBar.height : 0
                        spacing: 0

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 60
                            color: "transparent"
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 20
                                anchors.rightMargin: 20
                                spacing: 16
                                Label {
                                    objectName: "detailTitle"
                                    text: win.screenName(win.current)
                                    font.bold: true
                                    elide: Text.ElideRight
                                    Layout.maximumWidth: 260
                                }
                                Label {
                                    text: win.current ? qsTr("%1 × %2").arg(win.current.width).arg(win.current.height) : ""
                                    color: win.muted
                                }
                                Item { Layout.fillWidth: true }
                                Label {
                                    objectName: "zoom"
                                    text: qsTr("Zoom %1%").arg(win.number(win.zoom * 100, 0))
                                    color: win.muted
                                }
                                Label {
                                    text: qsTr("Esc to go back")
                                    color: win.muted
                                }
                            }
                        }

                        Flickable {
                            id: detailView
                            objectName: "detailView"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            contentWidth: Math.max(width, full.width + 32)
                            contentHeight: Math.max(height, full.height + 32)
                            boundsBehavior: Flickable.StopAtBounds
                            ScrollBar.vertical: ScrollBar {}
                            ScrollBar.horizontal: ScrollBar {}

                            // Puts the point fx, fy (0 to 1 across the
                            // content) in the middle of the view.
                            // Scrolls in whole device pixels, so the picture
                            // never lands between them and blurs or drops a
                            // pixel at a fractional scale.
                            onWidthChanged: if (win.detailCentering) centerOn(0.5, 0.5)
                            onHeightChanged: if (win.detailCentering) centerOn(0.5, 0.5)
                            onMovementStarted: win.detailCentering = false
                            function centerOn(fx, fy) {
                                contentX = win.snap(Math.max(0, Math.min(contentWidth - width, fx * contentWidth - width / 2)))
                                contentY = win.snap(Math.max(0, Math.min(contentHeight - height, fy * contentHeight - height / 2)))
                            }

                            Image {
                                id: full
                                objectName: "fullPicture"
                                // Screen pixels map to this display's device
                                // pixels, so 100% is the real sharpness.
                                width: win.current ? win.current.width * win.zoom / win.displayScale : 0
                                height: win.current ? win.current.height * win.zoom / win.displayScale : 0
                                x: win.snap((detailView.contentWidth - width) / 2)
                                y: win.snap((detailView.contentHeight - height) / 2)
                                asynchronous: true
                                cache: false
                                smooth: win.zoom < 1
                                mipmap: win.zoom < 1
                                source: win.mode === 1 && win.current
                                        ? "image://screen/%1x%2/%3".arg(win.current.width).arg(win.current.height).arg(backend.revision)
                                        : ""
                            }
                            BusyIndicator {
                                anchors.centerIn: parent
                                running: full.status === Image.Loading
                                visible: running
                            }
                        }
                    }
                }

                // Two screens side by side, lined up pixel for pixel.
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.topMargin: errorBar.visible ? errorBar.height : 0
                        spacing: 0

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 60
                            color: "transparent"
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 20
                                anchors.rightMargin: 20
                                spacing: 16
                                // The answer to "would I see the difference?",
                                // and why.
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Label {
                                        objectName: "verdictLabel"
                                        Layout.fillWidth: true
                                        text: win.verdictText()
                                        font.bold: true
                                        font.pixelSize: 16
                                        color: backend.verdict.kind === "softer" && backend.verdict.ratio < 0.8
                                               ? (theme.colors.yellow || theme.accent) : theme.foreground
                                        elide: Text.ElideRight
                                    }
                                    Label {
                                        objectName: "verdictReason"
                                        Layout.fillWidth: true
                                        text: win.verdictReason()
                                        color: win.muted
                                        font.pixelSize: 12
                                        elide: Text.ElideRight
                                    }
                                }
                                BusyIndicator {
                                    Layout.preferredWidth: 28
                                    Layout.preferredHeight: 28
                                    running: backend.compareBusy
                                    visible: running
                                }
                                Label {
                                    objectName: "worstSpotLabel"
                                    visible: win.spots !== null && (win.spot >= 0 || win.spots.length === 0)
                                    text: win.spots !== null && win.spots.length > 0
                                          ? qsTr("Worst spot %1 of %2").arg(win.spot + 1).arg(win.spots.length)
                                          : qsTr("Nothing differs")
                                    color: win.muted
                                }
                                Button {
                                    objectName: "worstSpotButton"
                                    text: qsTr("Worst spot")
                                    flat: true
                                    focusPolicy: Qt.NoFocus
                                    enabled: backend.compareWidth > 0
                                    Material.roundedScale: theme.radius
                                    onClicked: win.worstSpot()
                                    ToolTip.visible: hovered
                                    ToolTip.text: qsTr("Go to where it differs most, then the next (W)")
                                }
                                Label {
                                    objectName: "compareZoom"
                                    text: qsTr("Zoom %1%").arg(win.number(win.zoomNow * 100, 0))
                                    color: win.muted
                                }
                                Label {
                                    text: qsTr("Esc for every screen")
                                    color: win.muted
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: 1

                            ComparePane {
                                id: referencePane
                                objectName: "referencePane"
                                // The swipe has the window to itself.
                                visible: !win.swipe
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                Layout.preferredWidth: 1
                                partner: targetPane
                                caption: qsTr("Reference")
                                title: win.screenName(win.referenceScreen)
                                details: win.specs(win.referenceScreen) + " · " + qsTr("%1 cm away").arg(win.number(win.referenceScreen ? win.referenceScreen.distance : 0, 0))
                                source: win.mode === 2 && backend.compareWidth > 0 && win.compareLaidOut
                                        ? "image://compare/reference/%1".arg(backend.compareRevision) : ""
                                pictureWidth: backend.compareWidth * win.zoomNow / win.displayScale
                                pictureHeight: backend.compareHeight * win.zoomNow / win.displayScale
                                smoothPicture: win.zoomNow < 1
                                loadSize: win.compareLoadSize
                                displayScale: win.displayScale
                            }
                            Rectangle {
                                Layout.fillHeight: true
                                Layout.preferredWidth: 1
                                visible: !win.swipe
                                color: theme.colors.selection || win.muted
                            }
                            ComparePane {
                                id: targetPane
                                objectName: "targetPane"
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                Layout.preferredWidth: 1
                                partner: referencePane
                                // Flickering, it names the screen whose
                                // picture is up.
                                readonly property var showing: win.flicker && win.flickerOnReference
                                                               ? win.referenceScreen : win.targetScreen
                                caption: win.flicker ? qsTr("Flicker") : win.swipe ? qsTr("Swipe")
                                         : win.showDifference ? qsTr("Difference") : qsTr("Picture")
                                title: win.screenName(showing)
                                details: win.specs(showing) + " · " + qsTr("%1 cm away").arg(win.number(showing ? showing.distance : 0, 0))
                                source: win.mode === 2 && backend.compareWidth > 0 && win.compareLaidOut
                                        ? "image://compare/%1/%2".arg(win.showDifference && !win.flicker ? "difference" : "target")
                                                                 .arg(backend.compareRevision)
                                        : ""
                                altSource: (win.flicker || win.swipe) && win.mode === 2 && backend.compareWidth > 0 && win.compareLaidOut
                                           ? "image://compare/reference/%1".arg(backend.compareRevision) : ""
                                showAlt: win.flicker && win.flickerOnReference
                                swipe: win.swipe
                                swipeAt: win.swipeAt
                                onSwiped: at => win.swipeAt = at
                                altName: win.screenName(win.referenceScreen)
                                name: win.screenName(win.targetScreen)
                                pictureWidth: backend.compareWidth * win.zoomNow / win.displayScale
                                pictureHeight: backend.compareHeight * win.zoomNow / win.displayScale
                                smoothPicture: win.zoomNow < 1
                                loadSize: win.compareLoadSize
                                displayScale: win.displayScale
                            }
                        }

                        // Why they differ, in words.
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: facts.implicitHeight + 20
                            color: "transparent"
                            Flow {
                                id: facts
                                x: 20
                                y: 10
                                width: parent.width - 40
                                spacing: 20

                                // Up close, pixel for pixel: what the
                                // difference shows.
                                Label {
                                    objectName: "differsLabel"
                                    text: qsTr("Pixel for pixel, %1 of the picture looks different and %2 of its fine detail is kept")
                                          .arg(win.percent(backend.differs)).arg(win.percent(backend.detailKept))
                                    font.pixelSize: 12
                                }
                                Label {
                                    visible: backend.onlyReference > 0.005
                                    text: qsTr("%1 crops %2 of what the reference shows").arg(win.screenName(win.targetScreen))
                                          .arg(win.percent(backend.onlyReference))
                                    font.pixelSize: 12
                                }
                                Label {
                                    visible: backend.onlyTarget > 0.005
                                    text: qsTr("The reference crops %1 of what %2 shows").arg(win.percent(backend.onlyTarget))
                                          .arg(win.screenName(win.targetScreen))
                                    font.pixelSize: 12
                                }
                                Label {
                                    visible: backend.adjusted
                                    text: qsTr("Its display settings change brightness or color")
                                    font.pixelSize: 12
                                }
                                Repeater {
                                    model: win.showDifference ? [
                                        { color: "#595959", text: qsTr("Unchanged") },
                                        { color: "#ffdc28", text: qsTr("A little different") },
                                        { color: "#ff2814", text: qsTr("Very different") },
                                        { color: "#e628dc", text: qsTr("Shown on only one") }
                                    ] : []
                                    delegate: RowLayout {
                                        required property var modelData
                                        spacing: 6
                                        Rectangle {
                                            Layout.preferredWidth: 12
                                            Layout.preferredHeight: 12
                                            radius: Math.min(2, theme.radius)
                                            color: modelData.color
                                        }
                                        Label {
                                            text: modelData.text
                                            font.pixelSize: 12
                                            color: win.muted
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // What went wrong stays in view until it's dismissed or the next
        // file opens.
        Rectangle {
            id: errorBar
            objectName: "errorBar"
            y: win.toolbarShown ? toolbar.height : 0
            width: parent.width
            height: errorLabel.implicitHeight + 24
            visible: backend.errorKind !== ""
            color: theme.colors.red || "#c0392b"
            Label {
                id: errorLabel
                anchors.left: parent.left
                anchors.right: closeError.left
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: 20
                text: win.errorText()
                wrapMode: Text.Wrap
                color: "white"
            }
            ToolButton {
                id: closeError
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                text: "✕"
                focusPolicy: Qt.NoFocus
                Material.foreground: "white"
                onClicked: backend.clearError()
            }
        }

        DropArea {
            anchors.fill: parent
            onDropped: drop => {
                if (drop.hasUrls) {
                    backend.open(drop.urls[0])
                    drop.accept()
                }
            }
        }
    }

    // The settings most comparisons never need: fit, what the screen does
    // to the picture, and in the grid which screens are shown.
    Popup {
        id: viewMenu
        objectName: "viewMenu"
        parent: Overlay.overlay
        x: win.rightToLeft ? 12 : parent.width - width - 12
        y: toolbar.height + 4
        width: 300
        height: Math.min(implicitHeight, parent.height - y - 12)
        padding: 16
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection || theme.foreground
            radius: theme.radius
        }

        contentItem: Flickable {
            implicitHeight: menuColumn.implicitHeight
            contentHeight: menuColumn.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            ColumnLayout {
                id: menuColumn
                width: parent.width
                spacing: 4
                LayoutMirroring.enabled: win.rightToLeft
                LayoutMirroring.childrenInherit: true

                Label {
                    text: qsTr("Fit")
                    font.bold: true
                    color: theme.accent
                }
                Segmented {
                    Layout.fillWidth: true
                    namePrefix: "fit"
                    labels: [qsTr("Fit"), qsTr("Fill"), qsTr("Stretch")]
                    current: backend.fitMode
                    onPicked: index => backend.fitMode = index
                }
                Switch {
                    objectName: "trueScale"
                    Layout.fillWidth: true
                    visible: win.mode === 0
                    text: qsTr("True physical size")
                    checked: win.trueScale
                    focusPolicy: Qt.NoFocus
                    onToggled: win.trueScale = checked
                }

                // How far each compared screen is looked at from.
                Label {
                    visible: win.mode === 2
                    Layout.topMargin: 12
                    text: qsTr("Viewing distance")
                    font.bold: true
                    color: theme.accent
                }
                Repeater {
                    model: win.mode === 2 ? [win.referenceScreen, win.targetScreen] : []
                    delegate: ColumnLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 0
                        Label {
                            text: qsTr("%1, %2 cm").arg(win.screenName(modelData)).arg(win.number(modelData ? modelData.distance : 0, 0))
                            font.pixelSize: 12
                        }
                        // On a log scale, so a phone's 30 cm and a
                        // television's 250 both have room.
                        Slider {
                            objectName: "distance-" + (modelData ? modelData.id : "")
                            Layout.fillWidth: true
                            from: Math.log(20)
                            to: Math.log(400)
                            value: Math.log(modelData ? modelData.distance : 60)
                            focusPolicy: Qt.NoFocus
                            onMoved: backend.setDistance(modelData.id, Math.round(Math.exp(value) / 5) * 5)
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 12
                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Display settings")
                        font.bold: true
                        color: theme.accent
                    }
                    ToolButton {
                        visible: backend.adjusted
                        text: qsTr("Reset")
                        focusPolicy: Qt.NoFocus
                        implicitHeight: 30
                        Material.roundedScale: theme.radius
                        onClicked: backend.resetAdjustments()
                    }
                }
                Label {
                    Layout.fillWidth: true
                    visible: win.mode === 2
                    text: qsTr("Only the screen compared with")
                    wrapMode: Text.Wrap
                    color: win.muted
                    font.pixelSize: 12
                }
                Label {
                    text: qsTr("Brightness %1%").arg(win.number(backend.brightness * 100, 0))
                    font.pixelSize: 12
                }
                Slider {
                    Layout.fillWidth: true
                    from: 0.2
                    to: 1
                    value: backend.brightness
                    focusPolicy: Qt.NoFocus
                    onMoved: backend.brightness = value
                }
                Label {
                    text: qsTr("Gamma %1").arg(win.number(backend.gamma, 1))
                    font.pixelSize: 12
                }
                Slider {
                    Layout.fillWidth: true
                    from: 1.6
                    to: 2.8
                    stepSize: 0.1
                    value: backend.gamma
                    focusPolicy: Qt.NoFocus
                    onMoved: backend.gamma = value
                }
                Label {
                    text: qsTr("Night light %1 K").arg(win.number(backend.temperature, 0))
                    font.pixelSize: 12
                }
                Slider {
                    Layout.fillWidth: true
                    from: 6500
                    to: 2500
                    stepSize: 100
                    value: backend.temperature
                    focusPolicy: Qt.NoFocus
                    onMoved: backend.temperature = value
                }
                Switch {
                    Layout.fillWidth: true
                    text: qsTr("Grayscale")
                    checked: backend.grayscale
                    focusPolicy: Qt.NoFocus
                    onToggled: backend.grayscale = checked
                }

                Label {
                    text: qsTr("Screens")
                    visible: win.mode === 0
                    Layout.topMargin: 12
                    font.bold: true
                    color: theme.accent
                }
                Repeater {
                    model: backend.screens
                    delegate: CheckBox {
                        required property int index
                        required property var modelData
                        objectName: "screenCheck" + index
                        Layout.fillWidth: true
                        visible: win.mode === 0
                        text: win.screenName(modelData)
                        checked: modelData.enabled
                        focusPolicy: Qt.NoFocus
                        topPadding: 0
                        bottomPadding: 0
                        onToggled: backend.setScreenEnabled(index, checked)
                    }
                }
            }
        }
    }

    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 24
        // Material's own dimming is a pale veil that washes out a dark
        // theme; a dark scrim reads on light and dark themes alike.
        Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection || theme.foreground
            radius: theme.radius
        }

        ColumnLayout {
            spacing: 6
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Repeater {
                model: [
                    { keys: "O", action: qsTr("Open an image or a video") },
                    { keys: "← →", action: qsTr("Select the previous or next screen") },
                    { keys: "Space", action: qsTr("Show the selected screen pixel for pixel, or go back") },
                    { keys: "C", action: qsTr("Compare the selected screen with the reference, or go back") },
                    { keys: "D", action: qsTr("In Compare, switch between the difference and the picture") },
                    { keys: "X", action: qsTr("In Compare, flicker between the two screens in place") },
                    { keys: "S", action: qsTr("In Compare, swipe a divider between the two screens") },
                    { keys: "W", action: qsTr("In Compare, go to where it differs most, then the next") },
                    { keys: "V", action: qsTr("Fit, display and screen settings") },
                    { keys: "H", action: qsTr("Hide or show the top bar") },
                    { keys: "+ −", action: qsTr("Bigger or smaller screens, or zoom") },
                    { keys: "1  0", action: qsTr("Zoom to 100%, or to fit the window") },
                    { keys: "F", action: qsTr("Fit, fill or stretch") },
                    { keys: "T", action: qsTr("Turn true physical size on or off") },
                    { keys: "G", action: qsTr("Turn grayscale on or off") },
                    { keys: "R", action: qsTr("Reset brightness, gamma and night light") },
                    { keys: ", .", action: qsTr("A second back or forward in a video") },
                    { keys: "< >", action: qsTr("Ten seconds back or forward in a video") },
                    { keys: "?", action: qsTr("Show or hide the shortcuts") },
                    { keys: "Q", action: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 24

                    Label {
                        Layout.preferredWidth: 64
                        text: modelData.keys
                        color: theme.accent
                        font.bold: true
                    }
                    Label { text: modelData.action }
                }
            }
        }
    }
}
