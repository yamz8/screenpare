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
    readonly property color line: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.12)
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
    // The swipe is wider than the other views, so the spots found for one
    // don't fit the other; between the others, W carries on where it was.
    property bool wasSwipe: false
    onShowChanged: {
        if (show === "difference" || show === "picture")
            still = show
        if ((show === "swipe") !== wasSwipe)
            forgetSpots()
        wasSwipe = show === "swipe"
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
    // Resolution and distance, for the label on a picture.
    function shortSpecs(s) {
        if (!s)
            return ""
        return qsTr("%1 × %2 · %3 cm").arg(s.width).arg(s.height).arg(number(s.distance, 0))
    }
    // Everything a screen does to the media, in one line.
    function screenFacts(s) {
        if (!s)
            return ""
        const parts = [specs(s), qsTr("looks like %1 × %2 at %3").arg(s.logicalWidth).arg(s.logicalHeight).arg(percent(s.scale))]
        if (backend.hasMedia) {
            parts.push(s.magnification > 1.01 ? qsTr("media upscaled to %1").arg(percent(s.magnification))
                                              : qsTr("media at %1").arg(percent(s.magnification)))
            const lost = backend.fitMode === 0 ? s.bars : backend.fitMode === 1 ? s.cropped : 0
            if (lost > 0.005)
                parts.push(backend.fitMode === 0 ? qsTr("bars cover %1").arg(percent(lost))
                                                 : qsTr("crops %1 of the media").arg(percent(lost)))
        }
        return parts.join(" · ")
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
    // reference, to the eye, each from its own distance. The share is in
    // color: the accent, or the theme's warning color once it's well short.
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
        const tint = verdictTint()
        return qsTr("%1 looks %2 as sharp as %3 from %4 cm").arg(a)
                   .arg("<font color=\"%1\">%2</font>".arg(tint).arg(percent(v.ratio))).arg(b).arg(cm)
    }
    // The grid badges' colors: green as sharp, yellow a little softer, red
    // much softer.
    function verdictTint() {
        const v = backend.verdict
        if (!v.kind)
            return muted
        if (v.kind === "same" || v.kind === "sharper")
            return theme.colors.green || "#9ece6a"
        return v.ratio < 0.8 ? (theme.colors.red || "#f7768e") : (theme.colors.yellow || "#e0af68")
    }
    // The answer in a few words, for the bar.
    function verdictShort() {
        const v = backend.verdict
        if (!v.kind)
            return qsTr("Comparing…")
        if (v.kind === "same")
            return qsTr("As sharp")
        if (v.kind === "sharper")
            return qsTr("Sharper")
        return qsTr("%1 as sharp").arg(percent(v.ratio))
    }
    // Under it, in plain words: from how far they'd look the same, and what
    // differs up close.
    function verdictLine() {
        const v = backend.verdict
        if (!v.kind)
            return ""
        const t = v.target, r = v.reference
        const parts = []
        if (v.kind === "softer")
            parts.push(qsTr("From %1 cm away it looks the same").arg(number(Math.ceil(v.sameFrom), 0)))
        else if (v.kind === "sharper")
            parts.push(qsTr("The file's pixels look finer on it from there"))
        else if (t.limit === "eye" && r.limit === "eye")
            parts.push(qsTr("Both are past what 20/20 eyes can see"))
        else if (t.limit === "file" || r.limit === "file")
            parts.push(qsTr("The file has no more detail for either to show"))
        else
            parts.push(qsTr("Both show the eye about the same detail"))
        if (backend.compareWidth > 0)
            parts.push(qsTr("%1 of the picture differs up close").arg(percent(backend.differs)))
        if (backend.onlyReference > 0.005)
            parts.push(qsTr("It crops %1 of the picture").arg(percent(backend.onlyReference)))
        if (backend.onlyTarget > 0.005)
            parts.push(qsTr("The reference crops %1").arg(percent(backend.onlyTarget)))
        if (backend.adjusted)
            parts.push(qsTr("Display settings on"))
        // One to a line, in the card.
        return parts.join("\n")
    }
    // The arithmetic, in pixels per degree of view, for the tooltip.
    function verdictWhy() {
        const v = backend.verdict
        if (!v.kind)
            return ""
        const a = screenName(targetScreen), b = screenName(referenceScreen)
        const t = v.target, r = v.reference
        const reason = t.limit === "file" && v.kind === "softer"
            ? qsTr("%1 blows the file up to %2 pixels per degree of view at %3 cm; %4 gives the eye %5.")
            : qsTr("%1 gives %2 pixels per degree of view at %3 cm; %4 gives the eye %5.")
        const eye = qsTr("20/20 eyes see about 60.")
        const kept = backend.compareWidth > 0
            ? " " + qsTr("Pixel for pixel, it keeps %1 of the fine detail.").arg(percent(backend.detailKept)) : ""
        return reason.arg(a).arg(number(t.sharpness, 0)).arg(number(t.distance, 0)).arg(b).arg(number(r.sharpness, 0))
               + " " + eye + kept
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
        case "undecodable": return qsTr("Can't decode the image %1. It may be too big for the memory that's free.").arg(backend.errorDetail)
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
    Shortcut { sequence: "I"; enabled: win.mode === 2 && backend.hasMedia; onActivated: verdictCard.opened ? verdictCard.close() : verdictCard.open() }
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

            // One slim bar: the file, the two screens compared, how they're
            // shown, and the picture settings. H hides it for the whole window.
            Rectangle {
                id: toolbar
                objectName: "toolbar"
                Layout.fillWidth: true
                Layout.preferredHeight: win.toolbarShown ? 52 : 0
                visible: win.toolbarShown
                color: win.panel

                // Short of room (a window tiled beside another), Compare drops
                // the file's name, which the title bar still shows, and the
                // pickers and the view switch take less.
                readonly property bool compact: width < 1120

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 6

                    IconButton {
                        objectName: "openButton"
                        iconName: "open"
                        tip: qsTr("Open an image or a video (O)")
                        onClicked: backend.openDialog()
                    }
                    IconButton {
                        objectName: "gridButton"
                        visible: backend.hasMedia && win.mode !== 0
                        iconName: "back"
                        tip: qsTr("Every screen (Esc)")
                        onClicked: win.mode = 0
                    }

                    // The file, on one line: its name, then its size.
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: 4
                        spacing: 8
                        visible: backend.hasMedia && win.mode === 0
                        Label {
                            objectName: "fileName"
                            Layout.maximumWidth: 260
                            text: backend.fileName
                            font.weight: Font.DemiBold
                            font.pixelSize: 13
                            elide: Text.ElideMiddle
                        }
                        Label {
                            objectName: "mediaSize"
                            Layout.fillWidth: true
                            text: backend.video
                                  ? qsTr("%1 × %2 · %3 of %4").arg(backend.mediaWidth).arg(backend.mediaHeight)
                                        .arg(win.clock(backend.position)).arg(win.clock(backend.duration))
                                  : qsTr("%1 × %2").arg(backend.mediaWidth).arg(backend.mediaHeight)
                            color: win.muted
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                    }
                    // The pixel view's screen, and everything it does to the
                    // media; in full on hover when the bar cuts it short.
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: 4
                        spacing: 8
                        visible: backend.hasMedia && win.mode === 1
                        Label {
                            objectName: "detailTitle"
                            text: win.screenName(win.current)
                            font.weight: Font.DemiBold
                            font.pixelSize: 13
                        }
                        Label {
                            objectName: "detailFacts"
                            Layout.fillWidth: true
                            text: win.screenFacts(win.current)
                            color: win.muted
                            font.pixelSize: 12
                            elide: Text.ElideRight
                            HoverHandler { id: factsHover }
                            ToolTip.visible: factsHover.hovered && truncated
                            ToolTip.delay: 300
                            ToolTip.text: text
                        }
                    }
                    Item {
                        Layout.fillWidth: true
                        visible: !backend.hasMedia
                    }

                    // What Compare puts side by side, read as one phrase.
                    ScreenPicker {
                        objectName: "referenceBox"
                        Layout.maximumWidth: toolbar.compact ? 136 : -1
                        visible: win.mode === 2 && backend.hasMedia
                        model: backend.screens.map(s => win.screenName(s))
                        currentIndex: backend.screens.findIndex(s => s.id === backend.compareReference)
                        onActivated: index => backend.compareReference = backend.screens[index].id
                    }
                    IconButton {
                        objectName: "swapButton"
                        visible: win.mode === 2 && backend.hasMedia
                        iconName: "swap"
                        small: true
                        tip: qsTr("Swap the two screens")
                        // Picking the other screen as the reference swaps them.
                        onClicked: backend.compareReference = backend.compareTarget
                    }
                    ScreenPicker {
                        objectName: "targetBox"
                        Layout.maximumWidth: toolbar.compact ? 136 : -1
                        visible: win.mode === 2 && backend.hasMedia
                        model: backend.screens.map(s => win.screenName(s))
                        currentIndex: backend.screens.findIndex(s => s.id === backend.compareTarget)
                        onActivated: index => backend.compareTarget = backend.screens[index].id
                    }
                    // The answer, in a word or two and the color of the grid's
                    // badges; a click, or I, opens the whole of it.
                    Rectangle {
                        id: verdictChip
                        objectName: "verdictChip"
                        readonly property var v: backend.verdict
                        readonly property color tint: win.verdictTint()
                        visible: win.mode === 2 && backend.hasMedia
                        Layout.leftMargin: 6
                        Layout.preferredHeight: 30
                        Layout.preferredWidth: chipRow.implicitWidth + 24
                        radius: 15
                        color: Qt.rgba(tint.r, tint.g, tint.b, chipHover.hovered || verdictCard.opened ? 0.24 : 0.14)
                        Row {
                            id: chipRow
                            anchors.centerIn: parent
                            spacing: 7
                            // Pulses while it works the answer out.
                            Rectangle {
                                id: chipDot
                                anchors.verticalCenter: parent.verticalCenter
                                width: 8
                                height: 8
                                radius: 4
                                color: verdictChip.tint
                                readonly property bool working: backend.compareBusy || !verdictChip.v.kind
                                opacity: 1
                                SequentialAnimation on opacity {
                                    running: chipDot.working
                                    loops: Animation.Infinite
                                    alwaysRunToEnd: true
                                    NumberAnimation { to: 0.25; duration: 450; easing.type: Easing.InOutQuad }
                                    NumberAnimation { to: 1; duration: 450; easing.type: Easing.InOutQuad }
                                }
                            }
                            Label {
                                objectName: "verdictShort"
                                anchors.verticalCenter: parent.verticalCenter
                                text: win.verdictShort()
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                            }
                        }
                        HoverHandler {
                            id: chipHover
                            cursorShape: Qt.PointingHandCursor
                        }
                        TapHandler {
                            onTapped: verdictCard.opened ? verdictCard.close() : verdictCard.open()
                        }

                        // Why: the sentence, what differs, and the arithmetic.
                        Popup {
                            id: verdictCard
                            objectName: "verdictCard"
                            // Escape closes it, not Compare.
                            focus: true
                            y: parent.height + 8
                            width: Math.min(460, win.width - 40)
                            padding: 16
                            Material.roundedScale: theme.radius
                            contentItem: ColumnLayout {
                                spacing: 8
                                Label {
                                    objectName: "verdictLabel"
                                    Layout.fillWidth: true
                                    text: win.verdictText()
                                    textFormat: Text.StyledText
                                    font.pixelSize: 16
                                    font.weight: Font.Bold
                                    wrapMode: Text.Wrap
                                }
                                Label {
                                    objectName: "verdictReason"
                                    Layout.fillWidth: true
                                    text: win.verdictLine()
                                    font.pixelSize: 13
                                    wrapMode: Text.Wrap
                                }
                                Label {
                                    Layout.fillWidth: true
                                    visible: text !== ""
                                    text: win.verdictWhy()
                                    color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.62)
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                }
                            }
                        }
                    }
                    Item {
                        Layout.fillWidth: true
                        visible: win.mode === 2 && backend.hasMedia
                    }
                    Segmented {
                        readonly property var views: ["difference", "picture", "flicker", "swipe"]
                        Layout.leftMargin: toolbar.compact ? 4 : 10
                        Layout.preferredHeight: 34
                        compact: toolbar.compact
                        visible: win.mode === 2 && backend.hasMedia
                        namePrefix: "show"
                        labels: [qsTr("Difference"), qsTr("Picture"), qsTr("Flicker"), qsTr("Swipe")]
                        current: views.indexOf(win.show)
                        onPicked: index => win.show = views[index]
                    }
                    IconButton {
                        objectName: "worstSpotButton"
                        visible: win.mode === 2 && backend.hasMedia
                        Layout.leftMargin: 4
                        iconName: "target"
                        text: win.spot >= 0 && win.spots ? qsTr("%1 of %2").arg(win.spot + 1).arg(win.spots.length) : ""
                        enabled: backend.compareWidth > 0 && !(win.spots !== null && win.spots.length === 0)
                        tip: win.spots !== null && win.spots.length === 0 ? qsTr("Nothing differs")
                             : qsTr("Go to where it differs most, then the next (W)")
                        onClicked: win.worstSpot()
                    }
                    // The zoom, only once it's no longer fitted; a click fits
                    // it again.
                    IconButton {
                        objectName: "compareZoom"
                        visible: win.mode === 2 && backend.hasMedia && !win.compareFitted
                        iconName: "fit"
                        text: win.percent(win.zoomNow)
                        tip: qsTr("Fit to the window (0)")
                        onClicked: win.fitZoom()
                    }
                    IconButton {
                        objectName: "zoom"
                        visible: win.mode === 1 && backend.hasMedia
                        iconName: "fit"
                        text: win.percent(win.zoom)
                        tip: qsTr("Fit to the window (0)")
                        onClicked: win.fitZoom()
                    }
                    IconButton {
                        id: viewButton
                        objectName: "viewButton"
                        Layout.leftMargin: 4
                        iconName: "sliders"
                        tip: qsTr("Fit, distance and display settings (V)")
                        onClicked: viewMenu.opened ? viewMenu.close() : viewMenu.open()
                        // Marks settings that are changing the picture.
                        Rectangle {
                            visible: backend.adjusted || backend.fitMode !== 0
                            width: 7
                            height: 7
                            radius: 3.5
                            color: theme.accent
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 5
                        }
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
                color: win.line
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
                        Button {
                            id: emptyOpen
                            objectName: "emptyOpen"
                            Layout.alignment: Qt.AlignHCenter
                            Layout.topMargin: 8
                            visible: !backend.busy
                            text: qsTr("Open a file")
                            highlighted: true
                            focusPolicy: Qt.NoFocus
                            Material.roundedScale: theme.radius
                            onClicked: backend.openDialog()
                            contentItem: Label {
                                text: emptyOpen.text
                                font: emptyOpen.font
                                color: theme.accentForeground
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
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
                            x: 28
                            y: 28
                            width: grid.width - 56
                            spacing: 32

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
                                    verdict: backend.verdicts[modelData.id] || ({})
                                    onClicked: win.selected = index
                                    onActivated: { win.selected = index; win.mode = 1 }
                                }
                            }
                        }
                    }
                    Label {
                        anchors.centerIn: parent
                        visible: win.shown.length === 0
                        text: qsTr("Turn on a screen under the settings")
                        color: win.muted
                    }
                }

                // The selected screen, pixel for pixel.
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.topMargin: errorBar.visible ? errorBar.height : 0
                        spacing: 0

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
                                retainWhileLoading: true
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

                // Two screens side by side, lined up pixel for pixel, with the answer
                // to "would I see the difference?" in the bar.
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.topMargin: errorBar.visible ? errorBar.height : 0
                        spacing: 0

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            color: win.line

                            RowLayout {
                                anchors.fill: parent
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
                                    title: win.screenName(win.referenceScreen)
                                    details: win.shortSpecs(win.referenceScreen)
                                    source: win.mode === 2 && backend.compareWidth > 0 && win.compareLaidOut
                                            ? "image://compare/reference/%1".arg(backend.compareRevision) : ""
                                    pictureWidth: backend.compareWidth * win.zoomNow / win.displayScale
                                    pictureHeight: backend.compareHeight * win.zoomNow / win.displayScale
                                    smoothPicture: win.zoomNow < 1
                                    loadSize: win.compareLoadSize
                                    displayScale: win.displayScale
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
                                    title: win.screenName(showing)
                                    details: win.shortSpecs(showing)
                                    legend: win.showDifference
                                    source: win.mode === 2 && backend.compareWidth > 0 && win.compareLaidOut
                                            ? "image://compare/%1/%2".arg(win.showDifference ? "difference" : "target")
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
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.8
                    font.capitalization: Font.AllUppercase
                    color: win.muted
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
                    font.pixelSize: 13
                    checked: win.trueScale
                    focusPolicy: Qt.NoFocus
                    onToggled: win.trueScale = checked
                }

                // How far each compared screen is looked at from.
                Label {
                    visible: win.mode === 2
                    Layout.topMargin: 18
                    text: qsTr("Viewing distance")
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.8
                    font.capitalization: Font.AllUppercase
                    color: win.muted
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
                            Layout.preferredHeight: 30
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
                    Layout.topMargin: 18
                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Display settings")
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.8
                        font.capitalization: Font.AllUppercase
                        color: win.muted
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
                    Layout.preferredHeight: 30
                    Layout.bottomMargin: 4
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
                    Layout.preferredHeight: 30
                    Layout.bottomMargin: 4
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
                    Layout.preferredHeight: 30
                    Layout.bottomMargin: 4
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
                    font.pixelSize: 13
                    checked: backend.grayscale
                    focusPolicy: Qt.NoFocus
                    onToggled: backend.grayscale = checked
                }

                Label {
                    text: qsTr("Screens")
                    visible: win.mode === 0
                    Layout.topMargin: 18
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.8
                    font.capitalization: Font.AllUppercase
                    color: win.muted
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
                    { keys: "I", action: qsTr("In Compare, why it looks that sharp") },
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
