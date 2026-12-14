pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import Nest.Core
import Nest.Components

Item {
    id: root

    required property Window win
    required property TabModel tabModel
    required property FileOpsManager fileOps
    property var dragController: null
    property var closeTabGuard: null
    property string windowInstanceId: ""
    property var captureTabPayload: null

    property bool draggingTab: false
    property bool animateTabShift: false
    property bool suppressDisplaced: false
    property int dragFromIdx: -1
    property int dragTargetIdx: -1
    property real dragTabWidth: 0
    property var snapStarts: []
    property var snapWidths: []

    property bool externalDragOver: false
    property int externalDropIdx: -1
    property real externalDragWidth: 0

    Timer {
        id: restoreDisplacedTimer

        interval: 60
        repeat: false
        onTriggered: root.suppressDisplaced = false
    }

    signal tabInteracted()
    signal tabContextRequested(real wx, real wy, int tabIndex)
    signal emptyAreaContextRequested(real wx, real wy)
    signal tabDetachRequested(int tabIndex)
    signal externalTabDropped(var payload, int targetIndex)

    function snapshotTabs(): void {
        const starts = [];
        const widths = [];
        const n = tabList.count;
        for (let i = 0; i < n; ++i) {
            const it = tabList.itemAtIndex(i);
            starts.push(it ? it.x : (starts.length > 0 ? starts[starts.length - 1] + widths[widths.length - 1] + tabList.spacing : 0));
            widths.push(it ? it.width : Tokens.dp(120));
        }
        root.snapStarts = starts;
        root.snapWidths = widths;
    }

    function computeSlotForContentX(cx: real, isSelf: bool): int {
        const starts = root.snapStarts;
        const widths = root.snapWidths;
        const n = Math.min(starts.length, widths.length);
        if (n <= 0)
            return 0;
        if (isSelf) {
            const fromIdx = root.dragFromIdx;
            if (fromIdx < 0 || fromIdx >= n)
                return 0;
            for (let i = 0; i < n; ++i) {
                if (cx < starts[i] + widths[i] * 0.5)
                    return i;
            }
            return n - 1;
        }
        for (let i = 0; i < n; ++i) {
            if (cx < starts[i] + widths[i] * 0.5)
                return i;
        }
        return n;
    }

    function setWindowBodyTabHover(active: bool, isSelf: bool, dragWidth: real): void {
        if (!active) {
            if (isSelf) {
                if (root.draggingTab)
                    root.dragTargetIdx = -1;
            } else {
                root.externalDragOver = false;
                root.externalDropIdx = -1;
            }
            return;
        }
        if (root.snapStarts.length !== tabList.count)
            root.snapshotTabs();
        if (isSelf) {
            if (root.draggingTab)
                root.dragTargetIdx = Math.max(0, tabList.count - 1);
        } else {
            root.externalDragWidth = Math.max(Tokens.dp(92), dragWidth);
            root.externalDropIdx = tabList.count;
            root.externalDragOver = true;
        }
    }

    function acceptWindowBodyTabDrop(payload: var, isSelf: bool): void {
        if (isSelf) {
            const fromIdx = (payload && typeof payload.tabIndex === "number") ? payload.tabIndex : root.dragFromIdx;
            if (fromIdx >= 0 && tabList.count > 1) {
                root.suppressDisplaced = true;
                root.tabModel.moveTab(fromIdx, tabList.count - 1);
                restoreDisplacedTimer.restart();
            }
        } else {
            root.externalDragOver = false;
            root.externalDropIdx = -1;
            root.suppressDisplaced = true;
            root.externalTabDropped(payload, root.tabModel.count);
            restoreDisplacedTimer.restart();
        }
    }

    function placeholderSlotX(): real {
        if (root.draggingTab && root.dragTargetIdx >= 0 && root.snapStarts.length > 0) {
            const fromIdx = root.dragFromIdx;
            const tgtIdx = root.dragTargetIdx;
            if (tgtIdx === fromIdx)
                return root.snapStarts[fromIdx];
            let x = 0;
            const n = root.snapStarts.length;
            for (let i = 0; i < n; ++i) {
                if (i === fromIdx)
                    continue;
                const w = root.snapWidths[i] + tabList.spacing;
                if (tgtIdx > fromIdx && i <= tgtIdx)
                    x += w;
                else if (tgtIdx < fromIdx && i < tgtIdx)
                    x += w;
            }
            return x;
        }
        if (root.externalDragOver && root.externalDropIdx >= 0) {
            const starts = root.snapStarts;
            const widths = root.snapWidths;
            const n = Math.min(starts.length, widths.length);
            if (n === 0)
                return 0;
            const idx = Math.min(root.externalDropIdx, n);
            if (idx >= n)
                return starts[n - 1] + widths[n - 1] + tabList.spacing;
            return starts[idx];
        }
        return 0;
    }

    function hitTestTabIndex(wx: real, wy: real): int {
        const lpt = tabList.mapFromItem(null, wx, wy);
        if (lpt.x < 0 || lpt.y < 0 || lpt.x > tabList.width || lpt.y > tabList.height)
            return -1;
        const cpt = tabList.contentItem.mapFromItem(null, wx, wy);
        return tabList.indexAt(cpt.x, cpt.y);
    }

    function hitTestDropTarget(wx: real, wy: real): var {
        const lpt = tabList.mapFromItem(null, wx, wy);
        if (lpt.x < 0 || lpt.y < 0 || lpt.x > tabList.width || lpt.y > tabList.height)
            return null;
        const cpt = tabList.contentItem.mapFromItem(null, wx, wy);
        const idx = tabList.indexAt(cpt.x, cpt.y);
        if (idx < 0 || root.tabModel.isPluginTabAt(idx))
            return null;
        const p = root.tabModel.pathAt(idx);
        if (!p || p === "trash:///" || p === "recent:///" || AppController.isArchiveUri(p) || p.startsWith("plugin://"))
            return null;
        const label = (p === "/") ? "/" : (p.split("/").pop() || p);
        return { path: p, label: label };
    }

    implicitHeight: Tokens.dp(36)

    // Window drag / double-click maximize / empty strip context menu
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onPressed: mouse => {
            if (mouse.button === Qt.RightButton) {
                const pt = mapToItem(null, mouse.x, mouse.y);
                root.emptyAreaContextRequested(pt.x, pt.y);
                return;
            }
            if (!AppController.nativeTilingWm)
                root.win.startSystemMove();
        }
        onDoubleClicked: mouse => {
            if (AppController.nativeTilingWm || mouse.button !== Qt.LeftButton)
                return;
            if (root.win.visibility === Window.Maximized)
                root.win.showNormal();
            else
                root.win.showMaximized();
        }
    }

    Connections {
        target: root.tabModel

        function onActiveTabChanged(): void {
            if (root.tabModel.activeIndex >= 0)
                tabList.positionViewAtIndex(root.tabModel.activeIndex, ListView.Contain);
        }

        function onCountChanged(): void {
            if (root.tabModel.activeIndex >= 0)
                Qt.callLater(() => tabList.positionViewAtIndex(root.tabModel.activeIndex, ListView.Contain));
        }
    }

    ListView {
        id: tabList

        readonly property real fadePixels: 24
        readonly property real fadeAmount: width > 0 ? Math.min(0.18, fadePixels / width) : 0.08
        readonly property real minX: originX - leftMargin
        readonly property real maxX: Math.max(minX, originX + contentWidth + rightMargin - width)
        readonly property real leftFadeOpacity: maxX > minX + 1
            ? (1.0 - Math.min(1.0, Math.max(0.0, (contentX - minX) / fadePixels)))
            : 1.0
        readonly property real rightFadeOpacity: maxX > minX + 1
            ? (1.0 - Math.min(1.0, Math.max(0.0, (maxX - contentX) / fadePixels)))
            : 1.0

        property real wheelTargetX: 0
        property bool wheelSmoothing: false
        property bool _writingContentX: false

        function clampX(xVal: real): real {
            return Math.max(minX, Math.min(maxX, xVal));
        }

        anchors.fill: parent
        orientation: ListView.Horizontal
        spacing: Tokens.spacing.extraSmall
        rightMargin: (root.externalDragOver && root.externalDropIdx >= 0) ? (root.externalDragWidth + tabList.spacing) : 0
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        interactive: contentWidth > width
        model: root.tabModel

        onDraggingChanged: {
            if (dragging)
                wheelSmoothing = false;
        }
        onContentXChanged: {
            if (wheelSmoothing && !_writingContentX)
                wheelSmoothing = false;
        }
        onContentWidthChanged: {
            if (wheelSmoothing)
                wheelTargetX = clampX(wheelTargetX);
        }

        FrameAnimation {
            running: tabList.wheelSmoothing
            onTriggered: {
                const targetClamped = tabList.clampX(tabList.wheelTargetX);
                const diff = targetClamped - tabList.contentX;
                tabList._writingContentX = true;
                try {
                    if (Math.abs(diff) < 0.75) {
                        tabList.contentX = targetClamped;
                        tabList.wheelSmoothing = false;
                    } else {
                        const dt = Math.min(0.05, Math.max(0.001, frameTime));
                        const alpha = 1.0 - Math.exp(-15.0 * dt);
                        tabList.contentX = tabList.clampX(tabList.contentX + diff * alpha);
                    }
                } finally {
                    tabList._writingContentX = false;
                }
            }
        }

        WheelHandler {
            target: null
            acceptedDevices: PointerDevice.AllDevices
            onWheel: event => {
                if (tabList.maxX <= tabList.minX + 1) {
                    event.accepted = false;
                    return;
                }
                let delta = 0;
                const mult = AppController.scrollSpeed;
                if (event.angleDelta.x !== 0)
                    delta = (event.angleDelta.x / 120.0) * 145.0 * mult;
                else if (event.angleDelta.y !== 0)
                    delta = (event.angleDelta.y / 120.0) * 145.0 * mult;
                else if (Math.abs(event.pixelDelta.x) > 0)
                    delta = event.pixelDelta.x * 1.5 * mult;
                else if (Math.abs(event.pixelDelta.y) > 0)
                    delta = event.pixelDelta.y * 1.5 * mult;
                if (delta === 0) {
                    event.accepted = false;
                    return;
                }
                const base = tabList.wheelSmoothing ? tabList.wheelTargetX : tabList.contentX;
                tabList.wheelTargetX = tabList.clampX(base - delta);
                tabList.wheelSmoothing = true;
                event.accepted = true;
            }
        }

        layer.enabled: leftFadeOpacity < 0.999 || rightFadeOpacity < 0.999
        layer.effect: Mask {
            maskSource: tabMask

            Rectangle {
                id: tabMask

                anchors.fill: parent
                visible: false
                layer.enabled: tabList.layer.enabled

                gradient: Gradient {
                    orientation: Gradient.Horizontal

                    GradientStop {
                        position: 0
                        color: Qt.rgba(0, 0, 0, tabList.leftFadeOpacity)
                    }
                    GradientStop {
                        position: tabList.fadeAmount
                        color: Qt.rgba(0, 0, 0, 1)
                    }
                    GradientStop {
                        position: 1 - tabList.fadeAmount
                        color: Qt.rgba(0, 0, 0, 1)
                    }
                    GradientStop {
                        position: 1
                        color: Qt.rgba(0, 0, 0, tabList.rightFadeOpacity)
                    }
                }
            }
        }

        add: Transition {
            enabled: Tokens.animationsEnabled
            ParallelAnimation {
                NumberAnimation {
                    property: "opacity"
                    from: 0
                    to: 1
                    duration: 180
                    easing: Tokens.anim.emphasizedDecel
                }
                NumberAnimation {
                    property: "scale"
                    from: 0.92
                    to: 1
                    duration: 220
                    easing: Tokens.anim.emphasizedDecel
                }
            }
        }

        remove: Transition {
            enabled: Tokens.animationsEnabled
            ParallelAnimation {
                NumberAnimation {
                    property: "opacity"
                    to: 0
                    duration: 140
                    easing: Tokens.anim.standardAccel
                }
                NumberAnimation {
                    property: "scale"
                    to: 0.92
                    duration: 150
                    easing: Tokens.anim.standardAccel
                }
            }
        }

        Transition {
            id: tabDisplacedTransition

            NumberAnimation {
                properties: "x"
                duration: 220
                easing: Tokens.anim.emphasizedDecel
            }
        }

        move: null
        moveDisplaced: null
        displaced: (root.suppressDisplaced || !Tokens.animationsEnabled) ? null : tabDisplacedTransition

        StyledRect {
            id: tabPlaceholder

            parent: tabList.contentItem
            readonly property bool selfShow: root.draggingTab && root.dragTargetIdx >= 0 && root.dragTabWidth > 0
            readonly property bool extShow: root.externalDragOver && root.externalDropIdx >= 0 && root.externalDragWidth > 0
            visible: selfShow || extShow
            x: root.placeholderSlotX()
            y: Math.round((tabList.height - height) * 0.5)
            width: selfShow ? root.dragTabWidth : root.externalDragWidth
            height: Tokens.dp(32)
            radius: Tokens.rounding.full
            color: Qt.alpha(Colours.palette.m3primary, 0.14)
            border.width: 1.5
            border.color: Qt.alpha(Colours.palette.m3primary, 0.65)
            z: 5

            Behavior on x {
                enabled: Tokens.animationsEnabled && (root.animateTabShift || root.externalDragOver)
                NumberAnimation {
                    duration: 160
                    easing.type: Easing.OutCubic
                }
            }
        }

        delegate: Item {
            id: tabHost

            required property int index
            required property string title
            required property string path
            required property string icon
            required property bool active
            required property bool isPluginTab
            required property string iconSource
            required property bool mediaPlaying

            property bool widthAnimReady: false
            readonly property bool isDragged: root.draggingTab && root.dragFromIdx === index

            Component.onCompleted: Qt.callLater(() => widthAnimReady = true)

            TextMetrics {
                id: titleMetrics
                font: Tokens.font.label.large
                text: tabHost.title
            }

            // Smooth width animation when navigating renames the tab; other tabs follow seamlessly without spring snap
            width: Math.max(Tokens.dp(92), Math.min(Tokens.dp(240), Math.ceil(Math.max(titleMetrics.advanceWidth, titleMetrics.width)) + Tokens.dp(66)))
            height: tabList.height
            opacity: isDragged ? 0 : 1
            visible: !isDragged || root.draggingTab
            z: isDragged ? 20 : 0

            Behavior on width {
                enabled: Tokens.animationsEnabled && tabHost.widthAnimReady && !root.draggingTab
                NumberAnimation {
                    duration: 220
                    easing: Tokens.anim.emphasizedDecel
                }
            }

            transform: Translate {
                id: tabTranslate

                x: {
                    if (tabHost.isDragged)
                        return 0;
                    if (root.draggingTab && root.dragFromIdx >= 0) {
                        if (root.dragTargetIdx < 0)
                            return (tabHost.index > root.dragFromIdx) ? -(root.dragTabWidth + tabList.spacing) : 0;
                        if (tabHost.index > root.dragFromIdx && tabHost.index <= root.dragTargetIdx)
                            return -(root.dragTabWidth + tabList.spacing);
                        if (tabHost.index < root.dragFromIdx && tabHost.index >= root.dragTargetIdx)
                            return (root.dragTabWidth + tabList.spacing);
                        return 0;
                    }
                    if (root.externalDragOver && root.externalDropIdx >= 0 && tabHost.index >= root.externalDropIdx)
                        return root.externalDragWidth + tabList.spacing;
                    return 0;
                }

                Behavior on x {
                    enabled: Tokens.animationsEnabled && !tabHost.isDragged && (root.animateTabShift || root.externalDragOver)
                    NumberAnimation {
                        duration: 160
                        easing.type: Easing.OutCubic
                    }
                }
            }

            StyledRect {
                id: tabPill

                readonly property bool isDropTarget: !tabHost.isPluginTab
                    && tabHost.path !== "trash:///" && tabHost.path !== "recent:///"
                    && !AppController.isArchiveUri(tabHost.path)
                    && root.dragController !== null
                    && root.dragController.anyActive
                    && root.dragController.hoveredTargetZone === "tab"
                    && root.dragController.hoveredTargetPath === tabHost.path

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                height: Tokens.dp(32)
                radius: Tokens.rounding.full
                color: {
                    if (tabHost.isDragged || isDropTarget)
                        return Colours.palette.m3primaryContainer;
                    if (tabHost.active)
                        return Colours.palette.m3secondaryContainer;
                    return Colours.layer(Colours.palette.m3surfaceContainerHigh, 2);
                }
                border.width: isDropTarget ? 1.5 : 0
                border.color: Colours.palette.m3primary

                Behavior on radius {
                    Anim {
                        type: Anim.DefaultEffects
                    }
                }

                StateLayer {
                    id: pillMouse

                    acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                    preventStealing: true
                    radius: tabPill.radius
                    color: (tabHost.isDragged || tabPill.isDropTarget)
                        ? Colours.palette.m3onPrimaryContainer
                        : (tabHost.active ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface)

                    property real startX: 0
                    property real startY: 0
                    property real grabLocalX: 0
                    property real grabLocalY: 0
                    property real lastScrollX: 0
                    property string pressMode: "idle" // "idle" | "pending" | "scrolling" | "dragReady"
                    property bool dragStarted: false
                    property bool suppressClick: false

                    Timer {
                        id: tabHoldTimer

                        interval: 220
                        repeat: false
                        onTriggered: {
                            if (pillMouse.pressMode === "pending") {
                                pillMouse.pressMode = "dragReady";
                                pillMouse.launchNativeTabDrag(pillMouse.grabLocalX, pillMouse.grabLocalY);
                            }
                        }
                    }

                    function launchNativeTabDrag(lx: real, ly: real): void {
                        const canDrag = root.tabModel.count > 1
                            || (AppController.windowMode !== "single" && AppController.hasOtherExplorerWindow(root.windowInstanceId));
                        if (dragStarted || !canDrag)
                            return;
                        dragStarted = true;
                        suppressClick = true;
                        pressMode = "nativeDrag";
                        root.snapshotTabs();
                        const fromIdx = tabHost.index;
                        root.dragTabWidth = tabHost.width;
                        root.dragFromIdx = fromIdx;
                        root.dragTargetIdx = fromIdx;
                        root.draggingTab = true;
                        root.animateTabShift = true;

                        const basePayload = (typeof root.captureTabPayload === "function")
                            ? root.captureTabPayload(fromIdx)
                            : ({ path: tabHost.path, viewMode: root.tabModel.viewModeAt(fromIdx) });
                        const payload = Object.assign({
                            title: tabHost.title,
                            icon: tabHost.icon,
                            iconSource: tabHost.iconSource
                        }, basePayload || ({}));

                        Qt.callLater(() => {
                            const res = AppController.startTabDrag(
                                pillMouse,
                                root.windowInstanceId,
                                fromIdx,
                                payload,
                                root.dragTabWidth,
                                lx,
                                Math.max(0, Math.min(tabPill.height, ly))
                            );
                            pillMouse.dragStarted = false;
                            pillMouse.pressMode = "idle";
                            root.animateTabShift = false;
                            if (res === "detached" || res === "moved_external" || res === "moved_self") {
                                restoreDisplacedTimer.stop();
                                root.suppressDisplaced = true;
                            }
                            root.draggingTab = false;
                            root.dragFromIdx = -1;
                            root.dragTargetIdx = -1;
                            root.dragTabWidth = 0;
                            root.snapStarts = [];
                            root.snapWidths = [];
                            if (res === "detached" && root.tabModel.count > 1 && fromIdx >= 0) {
                                root.tabDetachRequested(fromIdx);
                                restoreDisplacedTimer.restart();
                            } else if (res === "moved_external" && fromIdx >= 0) {
                                if (root.closeTabGuard)
                                    root.closeTabGuard(fromIdx);
                                else
                                    root.tabModel.closeTab(fromIdx);
                                restoreDisplacedTimer.restart();
                            } else if (res === "moved_self") {
                                restoreDisplacedTimer.restart();
                            }
                        });
                    }

                    onPressed: mouse => {
                        tabHoldTimer.stop();
                        if (mouse.button === Qt.RightButton) {
                            pressMode = "idle";
                            suppressClick = true;
                            const pt = pillMouse.mapToItem(null, mouse.x, mouse.y);
                            root.tabContextRequested(pt.x, pt.y, tabHost.index);
                            return;
                        }
                        if (mouse.button === Qt.LeftButton) {
                            const ptInRoot = pillMouse.mapToItem(root, mouse.x, mouse.y);
                            startX = ptInRoot.x;
                            startY = ptInRoot.y;
                            grabLocalX = mouse.x;
                            grabLocalY = mouse.y;
                            lastScrollX = ptInRoot.x;
                            dragStarted = false;
                            suppressClick = false;
                            if (tabList.contentWidth > tabList.width) {
                                pressMode = "pending";
                                tabHoldTimer.start();
                            } else {
                                pressMode = "dragReady";
                            }
                        }
                    }

                    onPositionChanged: mouse => {
                        if ((mouse.buttons & Qt.LeftButton) === 0 || pressMode === "nativeDrag")
                            return;
                        const ptInRoot = pillMouse.mapToItem(root, mouse.x, mouse.y);
                        const dx = ptInRoot.x - startX;
                        const dy = ptInRoot.y - startY;
                        if (pressMode === "pending") {
                            if (Math.hypot(dx, dy) <= 6)
                                return;
                            tabHoldTimer.stop();
                            pressMode = "scrolling";
                            suppressClick = true;
                            lastScrollX = ptInRoot.x;
                            tabList.wheelSmoothing = false;
                        }
                        if (pressMode === "scrolling") {
                            const delta = ptInRoot.x - lastScrollX;
                            lastScrollX = ptInRoot.x;
                            tabList.contentX = tabList.clampX(tabList.contentX - delta);
                            return;
                        }
                        if (pressMode === "dragReady") {
                            const canDrag = root.tabModel.count > 1
                                || (AppController.windowMode !== "single" && AppController.hasOtherExplorerWindow(root.windowInstanceId));
                            if (canDrag && Math.hypot(dx, dy) > 6)
                                launchNativeTabDrag(grabLocalX, grabLocalY);
                        }
                    }

                    onReleased: {
                        tabHoldTimer.stop();
                        if (pressMode !== "nativeDrag")
                            pressMode = "idle";
                    }
                    onCanceled: {
                        tabHoldTimer.stop();
                        if (pressMode !== "nativeDrag")
                            pressMode = "idle";
                    }

                    onClicked: mouse => {
                        tabHoldTimer.stop();
                        if (suppressClick || mouse.button === Qt.RightButton) {
                            suppressClick = false;
                            return;
                        }
                        if (mouse.button === Qt.MiddleButton) {
                            if (root.closeTabGuard)
                                root.closeTabGuard(tabHost.index);
                            else
                                root.tabModel.closeTab(tabHost.index);
                        } else {
                            root.tabInteracted();
                            root.tabModel.activeIndex = tabHost.index;
                        }
                    }
                }

                RowLayout {
                    id: pillRow

                    anchors.fill: parent
                    anchors.leftMargin: Tokens.dp(10)
                    anchors.rightMargin: Tokens.dp(6)
                    spacing: Tokens.dp(2)

                    Image {
                        visible: tabHost.iconSource.length > 0
                        Layout.preferredWidth: Tokens.dp(16)
                        Layout.preferredHeight: Tokens.dp(16)
                        sourceSize.width: Tokens.dp(24)
                        sourceSize.height: Tokens.dp(24)
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                        asynchronous: true
                        source: tabHost.iconSource
                    }

                    MaterialIcon {
                        visible: tabHost.iconSource.length === 0
                        text: tabHost.icon
                        fill: (tabHost.active || tabHost.isDragged || tabHost.mediaPlaying) ? 1 : 0
                        fontStyle: Tokens.font.icon.small
                        color: (tabHost.isDragged || tabPill.isDropTarget)
                            ? Colours.palette.m3onPrimaryContainer
                            : ((tabHost.active || tabHost.mediaPlaying) ? Colours.palette.m3primary : Colours.palette.m3onSurfaceVariant)
                    }

                    StyledText {
                        Layout.fillWidth: true
                        text: tabHost.title
                        font: Tokens.font.label.large
                        color: (tabHost.isDragged || tabPill.isDropTarget)
                            ? Colours.palette.m3onPrimaryContainer
                            : (tabHost.active ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurfaceVariant)
                        elide: Text.ElideRight
                    }

                    IconButton {
                        id: tabCloseBtn

                        visible: true
                        implicitWidth: Tokens.dp(20)
                        implicitHeight: Tokens.dp(20)
                        icon: "close"
                        type: IconButton.Text
                        isRound: true
                        font: Tokens.font.icon.size(14 * Tokens.uiScale).build()
                        padding: 0
                        opacity: (tabHost.active || tabHost.isDragged || hovered) ? 1.0 : 0.72
                        inactiveOnColour: (tabHost.isDragged || tabPill.isDropTarget)
                            ? Colours.palette.m3onPrimaryContainer
                            : (tabHost.active ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurfaceVariant)
                        onClicked: {
                            if (root.closeTabGuard)
                                root.closeTabGuard(tabHost.index);
                            else
                                root.tabModel.closeTab(tabHost.index);
                        }

                        Behavior on opacity {
                            Anim {
                                type: Anim.FastEffects
                            }
                        }
                    }
                }
            }
        }

        footer: Item {
            width: addTabBtn.implicitWidth + Tokens.spacing.extraSmall
            height: tabList.height

            transform: Translate {
                x: {
                    if (root.externalDragOver && root.externalDropIdx >= 0)
                        return root.externalDragWidth + tabList.spacing;
                    if (root.draggingTab && root.dragFromIdx >= 0 && root.dragTargetIdx < 0)
                        return -(root.dragTabWidth + tabList.spacing);
                    return 0;
                }

                Behavior on x {
                    enabled: Tokens.animationsEnabled && (root.animateTabShift || root.externalDragOver)
                    NumberAnimation {
                        duration: 160
                        easing.type: Easing.OutCubic
                    }
                }
            }

            IconButton {
                id: addTabBtn

                anchors.verticalCenter: parent.verticalCenter
                anchors.left: parent.left
                anchors.leftMargin: Tokens.spacing.extraSmall
                implicitWidth: Tokens.dp(32)
                implicitHeight: Tokens.dp(32)
                icon: "add"
                type: IconButton.Text
                isRound: true
                padding: 0
                onClicked: {
                    root.tabInteracted();
                    root.tabModel.addTab(AppController.homePath(), true);
                }
            }
        }
    }

    // Native Drag & Drop DropArea for in-window & cross-window tab reordering
    DropArea {
        id: tabDropArea

        anchors.fill: parent
        z: 30
        keys: ["application/x-nest-tab"]

        function resolveInfo(evt: var): var {
            const active = AppController.activeTabDrag;
            if (active && active.active)
                return active;
            const fmts = evt && evt.formats ? evt.formats : [];
            if (fmts.indexOf("application/x-nest-tab") >= 0) {
                const raw = evt.getDataAsString("application/x-nest-tab");
                const parsed = AppController.parseTabDropData(raw);
                if (parsed && parsed.path)
                    return parsed;
            }
            return null;
        }

        function updateFromDrag(drag: var): void {
            const info = resolveInfo(drag);
            const isSelf = root.draggingTab || (info && String(info.sourceInstanceId || "") === root.windowInstanceId);
            const cpt = tabList.contentItem.mapFromItem(tabDropArea, drag.x, drag.y);
            if (root.snapStarts.length !== tabList.count)
                root.snapshotTabs();
            const slot = root.computeSlotForContentX(cpt.x, isSelf);
            if (isSelf) {
                root.dragTargetIdx = slot;
            } else {
                root.externalDragWidth = Math.max(Tokens.dp(92), Number(info ? (info.tabWidth || 140) : 140));
                root.externalDropIdx = slot;
                root.externalDragOver = true;
            }
        }

        onEntered: drag => {
            drag.accept(Qt.MoveAction);
            updateFromDrag(drag);
        }

        onPositionChanged: drag => {
            drag.accept(Qt.MoveAction);
            updateFromDrag(drag);
        }

        onExited: {
            if (root.draggingTab)
                root.dragTargetIdx = -1;
            root.externalDragOver = false;
            root.externalDropIdx = -1;
        }

        onDropped: drop => {
            const fmts = drop.formats || [];
            let payload = null;
            if (fmts.indexOf("application/x-nest-tab") >= 0)
                payload = AppController.parseTabDropData(drop.getDataAsString("application/x-nest-tab"));
            if (!payload || !payload.path)
                payload = AppController.activeTabDrag;

            const srcId = payload ? String(payload.sourceInstanceId || "") : "";
            const isSelf = root.draggingTab || (srcId.length > 0 && srcId === root.windowInstanceId);
            const cpt = tabList.contentItem.mapFromItem(tabDropArea, drop.x, drop.y);
            if (root.snapStarts.length !== tabList.count)
                root.snapshotTabs();
            const targetIdx = root.computeSlotForContentX(cpt.x, isSelf);

            AppController.markTabDropAccepted(root.windowInstanceId);
            drop.accept(Qt.MoveAction);

            if (isSelf) {
                const fromIdx = (payload && typeof payload.tabIndex === "number") ? payload.tabIndex : root.dragFromIdx;
                if (fromIdx >= 0 && targetIdx >= 0 && fromIdx !== targetIdx) {
                    restoreDisplacedTimer.stop();
                    root.suppressDisplaced = true;
                    root.tabModel.moveTab(fromIdx, targetIdx);
                }
            } else if (payload && payload.path) {
                root.externalDragOver = false;
                root.externalDropIdx = -1;
                restoreDisplacedTimer.stop();
                root.suppressDisplaced = true;
                root.externalTabDropped(payload, targetIdx);
                restoreDisplacedTimer.restart();
            }
        }
    }
}
