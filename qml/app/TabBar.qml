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

    property bool draggingTab: false
    property bool animateTabShift: false
    property bool suppressDisplaced: false
    property int dragFromIdx: -1
    property int dragTargetIdx: -1
    property real dragDeltaX: 0
    property real dragTabWidth: 0
    property var snapStarts: []
    property var snapWidths: []

    Timer {
        id: restoreDisplacedTimer

        interval: 60
        repeat: false
        onTriggered: root.suppressDisplaced = false
    }

    signal tabInteracted()
    signal tabContextRequested(real wx, real wy, int tabIndex)
    signal emptyAreaContextRequested(real wx, real wy)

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
            root.win.startSystemMove();
        }
        onDoubleClicked: mouse => {
            if (mouse.button !== Qt.LeftButton)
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

        delegate: Item {
            id: tabHost

            required property int index
            required property string title
            required property string path
            required property string icon
            required property bool active
            required property bool isPluginTab
            required property string iconSource

            property bool widthAnimReady: false
            readonly property bool isDragged: root.draggingTab && root.dragFromIdx === index

            Component.onCompleted: Qt.callLater(() => widthAnimReady = true)

            TextMetrics {
                id: titleMetrics
                font: Tokens.font.label.large
                text: tabHost.title
            }

            // Smooth width animation when navigating renames the tab; other tabs follow seamlessly without spring snap
            width: Math.max(92, Math.min(240, Math.ceil(Math.max(titleMetrics.advanceWidth, titleMetrics.width)) + 66))
            height: tabList.height
            z: isDragged ? 20 : 0
            scale: isDragged ? 1.03 : 1.0

            Behavior on scale {
                enabled: Tokens.animationsEnabled
                NumberAnimation {
                    duration: 120
                    easing.type: Easing.OutCubic
                }
            }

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
                        return root.dragDeltaX;
                    if (!root.draggingTab || root.dragFromIdx < 0 || root.dragTargetIdx < 0)
                        return 0;
                    if (tabHost.index > root.dragFromIdx && tabHost.index <= root.dragTargetIdx)
                        return -(root.dragTabWidth + tabList.spacing);
                    if (tabHost.index < root.dragFromIdx && tabHost.index >= root.dragTargetIdx)
                        return (root.dragTabWidth + tabList.spacing);
                    return 0;
                }

                Behavior on x {
                    enabled: Tokens.animationsEnabled && !tabHost.isDragged && root.animateTabShift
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
                    && root.dragController.hoveredTargetPath === tabHost.path

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                height: 32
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
                                pillMouse.beginTabReorder();
                            }
                        }
                    }

                    function beginTabReorder(): void {
                        if (dragStarted || root.tabModel.count <= 1)
                            return;
                        dragStarted = true;
                        suppressClick = true;
                        const starts = [];
                        const widths = [];
                        const n = tabList.count;
                        for (let i = 0; i < n; ++i) {
                            const it = tabList.itemAtIndex(i);
                            starts.push(it ? it.x : (starts.length > 0 ? starts[starts.length - 1] + widths[widths.length - 1] + tabList.spacing : 0));
                            widths.push(it ? it.width : tabHost.width);
                        }
                        root.snapStarts = starts;
                        root.snapWidths = widths;
                        root.dragTabWidth = tabHost.width;
                        root.dragFromIdx = tabHost.index;
                        root.dragTargetIdx = tabHost.index;
                        root.dragDeltaX = 0;
                        root.draggingTab = true;
                        root.animateTabShift = true;
                    }

                    function finishTabDrag(commit: bool): void {
                        tabHoldTimer.stop();
                        pressMode = "idle";
                        if (!dragStarted)
                            return;
                        dragStarted = false;
                        root.animateTabShift = false;
                        const fromIdx = root.dragFromIdx;
                        const toIdx = root.dragTargetIdx;
                        const willMove = commit && fromIdx >= 0 && toIdx >= 0 && fromIdx !== toIdx;
                        if (willMove) {
                            restoreDisplacedTimer.stop();
                            root.suppressDisplaced = true;
                        }
                        root.draggingTab = false;
                        root.dragFromIdx = -1;
                        root.dragTargetIdx = -1;
                        root.dragDeltaX = 0;
                        root.dragTabWidth = 0;
                        root.snapStarts = [];
                        root.snapWidths = [];
                        if (willMove) {
                            root.tabModel.moveTab(fromIdx, toIdx);
                            restoreDisplacedTimer.restart();
                        }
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
                        if ((mouse.buttons & Qt.LeftButton) === 0)
                            return;
                        const ptInRoot = pillMouse.mapToItem(root, mouse.x, mouse.y);
                        const dx = ptInRoot.x - startX;
                        if (pressMode === "pending") {
                            if (Math.abs(dx) <= 6)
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
                        if (pressMode === "dragReady" && root.tabModel.count > 1) {
                            if (!dragStarted && Math.abs(dx) > 6)
                                beginTabReorder();
                            if (dragStarted && root.snapStarts.length > tabHost.index) {
                                const starts = root.snapStarts;
                                const widths = root.snapWidths;
                                const fromIdx = root.dragFromIdx;
                                const n = starts.length;
                                const minDx = starts[0] - starts[fromIdx];
                                const maxDx = (starts[n - 1] + widths[n - 1]) - (starts[fromIdx] + widths[fromIdx]);
                                const clampedDx = Math.max(minDx, Math.min(maxDx, dx));
                                root.dragDeltaX = clampedDx;

                                const dragLeft = starts[fromIdx] + clampedDx;
                                const dragRight = starts[fromIdx] + widths[fromIdx] + clampedDx;
                                let nextTarget = fromIdx;
                                if (clampedDx < 0) {
                                    for (let i = 0; i < fromIdx; ++i) {
                                        if (dragLeft < starts[i] + widths[i] * 0.5) {
                                            nextTarget = i;
                                            break;
                                        }
                                    }
                                } else if (clampedDx > 0) {
                                    for (let i = n - 1; i > fromIdx; --i) {
                                        if (dragRight > starts[i] + widths[i] * 0.5) {
                                            nextTarget = i;
                                            break;
                                        }
                                    }
                                }
                                root.dragTargetIdx = nextTarget;
                            }
                        }
                    }

                    onReleased: finishTabDrag(true)
                    onCanceled: finishTabDrag(false)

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
                    anchors.leftMargin: 10
                    anchors.rightMargin: 6
                    spacing: 2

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
                        fill: (tabHost.active || tabHost.isDragged) ? 1 : 0
                        fontStyle: Tokens.font.icon.small
                        color: (tabHost.isDragged || tabPill.isDropTarget)
                            ? Colours.palette.m3onPrimaryContainer
                            : (tabHost.active ? Colours.palette.m3primary : Colours.palette.m3onSurfaceVariant)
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
                        implicitWidth: 20
                        implicitHeight: 20
                        icon: "close"
                        type: IconButton.Text
                        isRound: true
                        font: Tokens.font.icon.size(14).build()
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

            IconButton {
                id: addTabBtn

                anchors.verticalCenter: parent.verticalCenter
                anchors.left: parent.left
                anchors.leftMargin: Tokens.spacing.extraSmall
                implicitWidth: 32
                implicitHeight: 32
                icon: "add"
                type: IconButton.Text
                isRound: true
                padding: 0
                onClicked: {
                    root.tabInteracted();
                    root.tabModel.addTab((root.tabModel.activePath === "trash:///" || root.tabModel.activePath === "recent:///")
                        ? AppController.homePath() : root.tabModel.activePath, true);
                }
            }
        }
    }
}
