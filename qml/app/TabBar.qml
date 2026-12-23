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
    property bool suppressDisplaced: false
    property bool _readyForAnim: false
    property int dragFromIdx: -1
    property int dragTargetIdx: -1
    property real dragTabWidth: 0
    property real dragOffsetX: 0
    property var snapStarts: []
    property var snapWidths: []
    property real animTabsEnd: 0
    property int _prevTabCount: 0
    property bool _pendingCountAnim: false

    Component.onCompleted: {
        root._prevTabCount = tabList.count;
        root.animTabsEnd = tabList.contentWidth;
        Qt.callLater(() => root._readyForAnim = true);
    }

    onVisibleChanged: {
        if (visible) {
            addBtnMoveAnim.stop();
            root.animTabsEnd = tabList.contentWidth;
            root._prevTabCount = tabList.count;
            root._pendingCountAnim = false;
        }
    }

    Anim {
        id: addBtnMoveAnim

        target: root
        property: "animTabsEnd"
    }

    Timer {
        id: restoreDisplacedTimer

        interval: 60
        repeat: false
        onTriggered: root.suppressDisplaced = false
    }

    signal tabInteracted()
    signal tabContextRequested(real wx, real wy, int tabIndex)
    signal emptyAreaContextRequested(real wx, real wy)

    function dampOvershoot(overshoot: real, maxOvershoot: real): real {
        return overshoot / (1 + overshoot / maxOvershoot);
    }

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

    function computeSlotForDrag(fromIdx: int, clampedDx: real): int {
        const starts = root.snapStarts;
        const widths = root.snapWidths;
        const n = Math.min(starts.length, widths.length);
        if (n <= 0 || fromIdx < 0 || fromIdx >= n)
            return Math.max(0, fromIdx);
        const dragW = widths[fromIdx];
        const baseX = starts[fromIdx];
        const dragLeft = baseX + clampedDx;
        const dragRight = dragLeft + dragW;
        if (clampedDx < 0) {
            for (let i = 0; i < fromIdx; ++i) {
                if (dragLeft < starts[i] + widths[i] * 0.5)
                    return i;
            }
        } else if (clampedDx > 0) {
            for (let i = n - 1; i > fromIdx; --i) {
                if (dragRight > starts[i] + widths[i] * 0.5)
                    return i;
            }
        }
        return fromIdx;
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

        z: root.draggingTab ? 10 : 1
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        anchors.rightMargin: addTabBtn.implicitWidth + Tokens.spacing.extraSmall
        orientation: ListView.Horizontal
        spacing: Tokens.spacing.extraSmall
        clip: contentWidth > width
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
        onCountChanged: {
            if (count !== root._prevTabCount)
                root._pendingCountAnim = true;
        }
        onContentWidthChanged: {
            if (wheelSmoothing)
                wheelTargetX = clampX(wheelTargetX);
            const countChanged = root._pendingCountAnim || (count !== root._prevTabCount);
            root._pendingCountAnim = false;
            root._prevTabCount = count;
            if (countChanged && root.visible && root.opacity > 0.5 && root._readyForAnim && Tokens.animationsEnabled && !root.suppressDisplaced) {
                addBtnMoveAnim.stop();
                addBtnMoveAnim.from = root.animTabsEnd;
                addBtnMoveAnim.to = contentWidth;
                addBtnMoveAnim.start();
            } else if (addBtnMoveAnim.running) {
                addBtnMoveAnim.stop();
                addBtnMoveAnim.from = root.animTabsEnd;
                addBtnMoveAnim.to = contentWidth;
                addBtnMoveAnim.start();
            } else {
                root.animTabsEnd = contentWidth;
            }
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
            enabled: Tokens.animationsEnabled && root._readyForAnim
            ParallelAnimation {
                NumberAnimation {
                    property: "opacity"
                    from: 0
                    to: 1
                    duration: Math.round(220 * Tokens.anim.durations.scale)
                    easing.type: Easing.OutCubic
                }
                NumberAnimation {
                    property: "scale"
                    from: 0.92
                    to: 1
                    duration: Math.round(220 * Tokens.anim.durations.scale)
                    easing.type: Easing.OutCubic
                }
            }
        }

        remove: Transition {
            enabled: Tokens.animationsEnabled && root._readyForAnim
            ParallelAnimation {
                NumberAnimation {
                    property: "opacity"
                    to: 0
                    duration: Math.round(170 * Tokens.anim.durations.scale)
                    easing.type: Easing.InCubic
                }
                NumberAnimation {
                    property: "scale"
                    to: 0.92
                    duration: Math.round(170 * Tokens.anim.durations.scale)
                    easing.type: Easing.InCubic
                }
            }
        }

        Transition {
            id: tabDisplacedTransition

            NumberAnimation {
                properties: "x"
                duration: Math.round(220 * Tokens.anim.durations.scale)
                easing.type: Easing.OutCubic
            }
        }

        Transition {
            id: tabMoveTransition

            Anim {
                properties: "opacity"
                type: Anim.DefaultEffects
                to: 1
            }
            Anim {
                properties: "x"
            }
        }

        move: (root.suppressDisplaced || !Tokens.animationsEnabled) ? null : tabMoveTransition
        moveDisplaced: null
        displaced: (root.suppressDisplaced || !Tokens.animationsEnabled) ? null : tabMoveTransition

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
            property bool held: false
            property point pressPos: Qt.point(0, 0)
            property real lastMoveX: 0
            readonly property bool isFirst: index === 0
            readonly property bool isLast: index === tabList.count - 1
            readonly property bool isDragged: held

            Component.onCompleted: Qt.callLater(() => widthAnimReady = true)

            TextMetrics {
                id: titleMetrics
                font: Tokens.font.body.medium
                text: tabHost.title
            }

            width: Math.max(Tokens.dp(92), Math.min(Tokens.dp(240), Math.ceil(Math.max(titleMetrics.advanceWidth, titleMetrics.width)) + Tokens.dp(66)))
            height: tabList.height
            z: (held || tabReturnAnim.running) ? 20 : 0

            Behavior on width {
                enabled: Tokens.animationsEnabled && tabHost.widthAnimReady && !root.draggingTab
                NumberAnimation {
                    duration: Math.round(220 * Tokens.anim.durations.scale)
                    easing.type: Easing.OutCubic
                }
            }

            StyledRect {
                id: tabPlaceholder

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                height: Tokens.dp(32)
                topLeftRadius: tabHost.isFirst ? Tokens.rounding.large : Tokens.rounding.extraSmall
                bottomLeftRadius: tabHost.isFirst ? Tokens.rounding.large : Tokens.rounding.extraSmall
                topRightRadius: tabHost.isLast ? Tokens.rounding.large : Tokens.rounding.extraSmall
                bottomRightRadius: tabHost.isLast ? Tokens.rounding.large : Tokens.rounding.extraSmall
                color: Colours.palette.m3primary
                opacity: tabHost.held ? 0.1 : 0

                RadiusBehavior on topLeftRadius {}
                RadiusBehavior on bottomLeftRadius {}
                RadiusBehavior on topRightRadius {}
                RadiusBehavior on bottomRightRadius {}

                Behavior on opacity {
                    Anim {
                        type: Anim.SlowEffects
                    }
                }
            }

            MouseArea {
                id: pillMouse

                        anchors.fill: parent
                acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                preventStealing: true

                property bool dragStarted: false
                property bool suppressClick: false

                function finishTabDrag(): void {
                    if (!dragStarted)
                        return;
                    dragStarted = false;
                    tabContent.x = tabContent.x;
                    tabContent.y = tabContent.y;
                    tabReturnAnim.start();
                    tabHost.held = false;
                    root.draggingTab = false;
                    root.dragFromIdx = -1;
                    root.dragTargetIdx = -1;
                    root.dragOffsetX = 0;
                    root.dragTabWidth = 0;
                }

                onPressed: mouse => {
                    if (mouse.button === Qt.RightButton) {
                        suppressClick = true;
                        const pt = pillMouse.mapToItem(null, mouse.x, mouse.y);
                        root.tabContextRequested(pt.x, pt.y, tabHost.index);
                        return;
                    }
                    if (mouse.button === Qt.LeftButton) {
                        tabReturnAnim.stop();
                        tabHost.pressPos = Qt.point(mouse.x, mouse.y);
                        tabHost.lastMoveX = tabHost.x;
                        dragStarted = false;
                        suppressClick = false;
                    }
                }

                onPositionChanged: mouse => {
                    if ((mouse.buttons & Qt.LeftButton) === 0 || tabList.count <= 1 || (root.dragController && root.dragController.anyActive))
                        return;
                    const dx = mouse.x - tabHost.pressPos.x;
                    const dy = mouse.y - tabHost.pressPos.y;
                    if (!dragStarted && (Math.abs(dx) > 6 || Math.abs(dy) > 6)) {
                        dragStarted = true;
                        suppressClick = true;
                        tabHost.lastMoveX = tabHost.x;
                        tabHost.held = true;
                        root.draggingTab = true;
                        tabContent.y = Qt.binding(() => {
                            const maxOvershoot = Tokens.padding.large;
                            const mdy = pillMouse.mouseY - tabHost.pressPos.y;
                            return root.dampOvershoot(Math.abs(mdy), maxOvershoot) * Math.sign(mdy);
                        });
                        tabContent.x = Qt.binding(() => {
                            const maxOvershoot = Tokens.padding.extraLarge;
                            const xDiff = tabHost.x - tabHost.lastMoveX;
                            const mdx = pillMouse.mouseX - tabHost.pressPos.x - xDiff;
                            const absX = tabHost.mapToItem(tabList.contentItem, mdx, 0).x;
                            const minX = tabList.originX;
                            const maxX = Math.max(minX, tabList.originX + tabList.contentWidth - tabHost.width);
                            if (absX < minX)
                                return mdx - (absX - minX) - root.dampOvershoot(minX - absX, maxOvershoot);
                            if (absX > maxX)
                                return mdx - absX + maxX + root.dampOvershoot(absX - maxX, maxOvershoot);
                            return mdx;
                        });
                    }
                    if (dragStarted) {
                        tabHost.lastMoveX = tabHost.x;
                        const absX = tabHost.mapToItem(tabList.contentItem, mouse.x, 0).x;
                        const swap = tabList.itemAt(absX, tabHost.height * 0.5);
                        if (swap && swap !== tabHost) {
                            const idx = tabHost.index;
                            const swapIdx = swap.index;
                            if (idx >= 0 && swapIdx >= 0 && idx !== swapIdx && swapIdx < tabList.count)
                                root.tabModel.moveTab(idx, swapIdx);
                        }
                    }
                }

                onReleased: finishTabDrag()
                onCanceled: finishTabDrag()

                onClicked: mouse => {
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

            Anim {
                id: tabReturnAnim

                target: tabContent
                properties: "x,y"
                to: 0
            }

            Item {
                id: tabContent

                width: tabHost.width
                height: tabHost.height

                Elevation {
                    anchors.fill: tabPill
                    radius: tabPill.topLeftRadius
                    level: 3
                    opacity: tabHost.held ? 1 : 0

                    Behavior on opacity {
                        Anim {
                            type: Anim.SlowEffects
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
                        && root.dragController.hoveredTabIndex === tabHost.index
                    readonly property real outerR: Tokens.rounding.large
                    readonly property real innerR: Tokens.rounding.extraSmall
                    readonly property real dragR: Tokens.rounding.small

                    width: parent.width
                    anchors.verticalCenter: parent.verticalCenter
                    height: Tokens.dp(32)
                    color: {
                        if (tabHost.isDragged || isDropTarget)
                            return Colours.palette.m3primaryContainer;
                        if (tabHost.active)
                            return Colours.palette.m3secondaryContainer;
                        return Colours.ui.tabInactiveBg;
                    }
                    border.width: isDropTarget ? 1.5 : 0
                    border.color: Colours.palette.m3primary

                    topLeftRadius: pillMouse.pressed ? dragR : (tabHost.isDragged ? Tokens.rounding.medium : (tabHost.active || tabHost.isFirst ? outerR : innerR))
                    bottomLeftRadius: pillMouse.pressed ? dragR : (tabHost.isDragged ? Tokens.rounding.medium : (tabHost.active || tabHost.isFirst ? outerR : innerR))
                    topRightRadius: pillMouse.pressed ? dragR : (tabHost.isDragged ? Tokens.rounding.medium : (tabHost.active || tabHost.isLast ? outerR : innerR))
                    bottomRightRadius: pillMouse.pressed ? dragR : (tabHost.isDragged ? Tokens.rounding.medium : (tabHost.active || tabHost.isLast ? outerR : innerR))

                    RadiusBehavior on topLeftRadius {}
                    RadiusBehavior on bottomLeftRadius {}
                    RadiusBehavior on topRightRadius {}
                    RadiusBehavior on bottomRightRadius {}

                    MouseArea {
                                        anchors.fill: parent
                        acceptedButtons: Qt.NoButton
                        hoverEnabled: true
                        cursorShape: pillMouse.pressed ? Qt.ClosedHandCursor : Qt.PointingHandCursor

                        StyledRect {
                                                anchors.fill: parent
                            topLeftRadius: tabPill.topLeftRadius
                            bottomLeftRadius: tabPill.bottomLeftRadius
                            topRightRadius: tabPill.topRightRadius
                            bottomRightRadius: tabPill.bottomRightRadius
                            color: (tabHost.isDragged || tabPill.isDropTarget)
                                ? Colours.palette.m3onPrimaryContainer
                                : (tabHost.active ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface)
                            opacity: parent.containsMouse && !tabHost.held ? 0.08 : 0

                            Behavior on opacity {
                                Anim {
                                    type: Anim.DefaultEffects
                                }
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
                            : (tabHost.mediaPlaying ? Colours.ui.mediaPlayingTabIcon : (tabHost.active ? Colours.palette.m3primary : Colours.palette.m3onSurfaceVariant))
                    }

                    StyledText {
                        Layout.fillWidth: true
                        text: tabHost.title
                        font: Tokens.font.body.medium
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
        }
    }

    IconButton {
        id: addTabBtn

        z: root.draggingTab ? 0 : 5
        anchors.verticalCenter: parent.verticalCenter
        x: Math.min(tabList.width, Math.max(0, tabList.originX + root.animTabsEnd - tabList.contentX)) + Tokens.spacing.extraSmall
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

    component RadiusBehavior: Behavior {
        Anim {
            type: Anim.DefaultEffects
        }
    }
}
