pragma ComponentBehavior: Bound

import QtQuick
import Nest.Core
import Nest.Components

Item {
    id: root

    required property FileModel fileModel
    required property FileOpsManager fileOps
    property var dragController: null
    property var winCfg: AppController
    property string renamingPath: ""
    property int contextTargetIndex: -1

    signal itemActivated(int index, var entry)
    signal itemMiddleClicked(int index, var entry)
    signal contextMenuRequested(real winX, real winY, int index)
    signal renameCommitted(string path, string newName)
    signal renameCancelled()
    signal filesDropped(var paths, string targetDir, bool copyMode)
    signal scaleNoticeRequested(string text)

    property bool alive: false
    readonly property bool dirPickerOnly: winCfg.pickerMode === "open" && winCfg.pickerDirectory
    readonly property real targetContentScale: (AppController.gridScale / 100.0) * 0.9
    property real contentScale: targetContentScale

    FontMetrics {
        id: rootGridFontMetrics
        font: Tokens.font.body.small
    }

    readonly property int iconTopMargin: Math.max(4, Math.round(10 * Tokens.uiScale))
    readonly property int iconBoxSize: Math.round(56 * Tokens.uiScale * root.contentScale)
    readonly property int targetIconBoxSize: Math.round(56 * Tokens.uiScale * root.targetContentScale)
    readonly property int labelTopGap: Math.max(3, Math.round(4 * Tokens.uiScale))
    readonly property int twoLineTextH: Math.ceil(Math.max(1, rootGridFontMetrics.height) + Math.max(rootGridFontMetrics.height, rootGridFontMetrics.lineSpacing))
    readonly property int labelBottomPad: Math.max(6, Math.round(8 * Tokens.uiScale))
    readonly property int liveCellH: root.iconTopMargin + root.iconBoxSize + root.labelTopGap + root.twoLineTextH + root.labelBottomPad + 6
    readonly property int targetCellH: root.iconTopMargin + root.targetIconBoxSize + root.labelTopGap + root.twoLineTextH + root.labelBottomPad + 6

    Behavior on contentScale {
        NumberAnimation {
            duration: Tokens.animationsEnabled ? 180 : 0
            easing.type: Easing.OutCubic
        }
    }
    property real _scaleWheelAccum: 0
    property bool restoringScroll: false
    property var lastSavedModel: null
    property bool draggingSelection: false
    property real rubberStartCX: 0
    property real rubberStartCY: 0
    property real rubberEndX: 0
    property real rubberEndY: 0
    property var rubberBaseIndices: []
    property string typeAheadQuery: ""
    property double _lastArrowRepeatMs: 0
    property double _lastClickMs: 0
    property int _lastClickIdx: -1
    property real _lastClickX: 0
    property real _lastClickY: 0

    function canStepArrowRepeat(event: var): bool {
        if (!event.isAutoRepeat)
            return true;
        const now = Date.now();
        if (now - root._lastArrowRepeatMs < 72)
            return false;
        root._lastArrowRepeatMs = now;
        return true;
    }

    Timer {
        id: typeAheadResetTimer

        interval: 1100
        repeat: false
        onTriggered: root.typeAheadQuery = ""
    }

    function highlightSliceHtml(txt: string, pieceStart: int, gStart: int, gEnd: int, hlCol: string): string {
        const pieceEnd = pieceStart + txt.length;
        if (gStart < 0 || gEnd <= pieceStart || gStart >= pieceEnd)
            return escHtml(txt);
        const s = Math.max(0, gStart - pieceStart);
        const e = Math.min(txt.length, gEnd - pieceStart);
        return escHtml(txt.substring(0, s))
            + "<font color=\"" + hlCol + "\"><b>" + escHtml(txt.substring(s, e)) + "</b></font>"
            + escHtml(txt.substring(e));
    }

    function handleTypeAheadKey(event: var): void {
        if (!root.fileModel || root.fileModel.count <= 0 || root.renamingPath.length > 0)
            return;
        if ((event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) !== 0)
            return;
        if (event.key === Qt.Key_Escape && typeAheadQuery.length > 0) {
            typeAheadQuery = "";
            typeAheadResetTimer.stop();
            event.accepted = true;
            return;
        }
        if (event.key === Qt.Key_Backspace && typeAheadQuery.length > 0) {
            typeAheadQuery = typeAheadQuery.substring(0, typeAheadQuery.length - 1);
            if (typeAheadQuery.length > 0)
                typeAheadResetTimer.restart();
            else
                typeAheadResetTimer.stop();
            event.accepted = true;
        } else if (event.text && event.text.length === 1 && !/[\x00-\x1f\x7f]/.test(event.text)) {
            if (typeAheadQuery.length === 0 && event.text === " ")
                return;
            typeAheadQuery += event.text;
            typeAheadResetTimer.restart();
            event.accepted = true;
        } else {
            return;
        }
        if (typeAheadQuery.length === 0)
            return;
        const q = typeAheadQuery.toLowerCase();
        let subMatch = -1;
        const n = root.fileModel.count;
        for (let i = 0; i < n; ++i) {
            const entry = root.fileModel.get(i);
            if (!entry)
                continue;
            const nameLow = String(entry.displayName || entry.name || "").toLowerCase();
            if (nameLow.startsWith(q)) {
                root.selectAndCenterSmooth(i);
                return;
            }
            if (subMatch < 0 && nameLow.indexOf(q) >= 0)
                subMatch = i;
        }
        if (subMatch >= 0)
            root.selectAndCenterSmooth(subMatch);
    }

    readonly property int columns: Math.max(1, Math.floor(grid.width / Math.max(1, root.targetCellH)))
    readonly property real itemCellW: grid.width / columns

    function focusListOrGrid(): void {
        if (root.renamingPath.length === 0)
            grid.forceActiveFocus();
    }

    function handleScaleWheel(angleY: real, pixelY: real): void {
        const raw = angleY !== 0 ? angleY : pixelY * 2;
        if (raw === 0)
            return;
        root._scaleWheelAccum += raw;
        if (Math.abs(root._scaleWheelAccum) < 120)
            return;
        const stepDir = root._scaleWheelAccum > 0 ? 10 : -10;
        root._scaleWheelAccum = 0;
        const cur = AppController.gridScale;
        const next = Math.max(70, Math.min(160, Math.round((cur + stepDir) / 10) * 10));
        if (next !== cur)
            AppController.gridScale = next;
        root.scaleNoticeRequested(next + "%");
    }

    function centerIndexSmooth(idx: int): void {
        if (!root.fileModel || idx < 0 || idx >= root.fileModel.count)
            return;
        const row = Math.floor(idx / root.columns);
        const itemTop = grid.originY + row * grid.cellHeight;
        const centerY = itemTop + grid.cellHeight * 0.5 - grid.height * 0.5;
        gridSmoothWheel.targetY = gridSmoothWheel.clampY(centerY);
        gridSmoothWheel.smoothing = true;
    }

    function selectAndCenterSmooth(idx: int): void {
        if (!root.fileModel || idx < 0 || idx >= root.fileModel.count)
            return;
        if (root.dirPickerOnly) {
            const e = root.fileModel.get(idx);
            if (!e || !e.isDir)
                return;
        }
        root.fileModel.selectOnly(idx);
        centerIndexSmooth(idx);
    }

    function scrollToY(offsetY: real): void {
        gridSmoothWheel.smoothing = false;
        const minY = grid.originY - grid.topMargin;
        const maxY = Math.max(minY, grid.originY + grid.contentHeight + grid.bottomMargin - grid.height);
        grid.contentY = Math.max(minY, Math.min(maxY, minY + Math.max(0, offsetY)));
    }

    function scrollToIndex(idx: int): void {
        if (!root.fileModel || idx < 0 || idx >= root.fileModel.count)
            return;
        grid.positionViewAtIndex(idx, GridView.Contain);
        const minY = grid.originY - grid.topMargin;
        root.fileModel.savedScrollY = Math.max(0, grid.contentY - minY);
    }

    function currentNavIndex(): int {
        if (!root.fileModel || root.fileModel.count <= 0)
            return -1;
        if (root.fileModel.anchorIndex >= 0 && root.fileModel.anchorIndex < root.fileModel.count)
            return root.fileModel.anchorIndex;
        const sel = root.fileModel.selectedPaths();
        if (sel && sel.length > 0) {
            const idx = root.fileModel.indexOfPath(sel[0]);
            if (idx >= 0)
                return idx;
        }
        return -1;
    }

    function ensureIndexVisibleSmooth(idx: int): void {
        if (!root.fileModel || idx < 0 || idx >= root.fileModel.count)
            return;
        const row = Math.floor(idx / root.columns);
        const itemTop = grid.originY + row * grid.cellHeight;
        const itemBottom = itemTop + grid.cellHeight;
        const curY = gridSmoothWheel.smoothing ? gridSmoothWheel.targetY : grid.contentY;
        const topEdge = curY + grid.topMargin;
        const bottomEdge = curY + grid.height - Tokens.padding.small;
        if (itemTop < topEdge) {
            gridSmoothWheel.targetY = gridSmoothWheel.clampY(itemTop - grid.topMargin);
            gridSmoothWheel.smoothing = true;
        } else if (itemBottom > bottomEdge) {
            gridSmoothWheel.targetY = gridSmoothWheel.clampY(itemBottom - grid.height + Tokens.padding.small);
            gridSmoothWheel.smoothing = true;
        }
    }

    function selectAndScrollSmooth(idx: int): void {
        if (!root.fileModel || idx < 0 || idx >= root.fileModel.count)
            return;
        if (root.dirPickerOnly) {
            const e = root.fileModel.get(idx);
            if (!e || !e.isDir)
                return;
        }
        root.fileModel.selectOnly(idx);
        ensureIndexVisibleSmooth(idx);
    }

    function syncScrollState(): void {
        if (!root.alive)
            return;
        const m = root.fileModel;
        if (!m) {
            root.restoringScroll = false;
            root.lastSavedModel = null;
            return;
        }
        const sameModel = (root.lastSavedModel === m);
        root.restoringScroll = true;
        const applyNow = () => {
            if (!root || root.alive !== true || root.fileModel !== m)
                return;
            if (m.pendingScrollPath && m.pendingScrollPath.length > 0) {
                const idx = m.indexOfPath(m.pendingScrollPath);
                if (idx >= 0) {
                    m.clearPendingScrollPath();
                    if (sameModel) {
                        root.scrollToY(m.savedScrollY);
                        root.lastSavedModel = m;
                        root.restoringScroll = false;
                        Qt.callLater(() => root.ensureIndexVisibleSmooth(idx));
                    } else {
                        root.scrollToIndex(idx);
                        root.lastSavedModel = m;
                        root.restoringScroll = false;
                    }
                    return;
                }
            }
            root.scrollToY(m.savedScrollY);
            root.lastSavedModel = m;
            root.restoringScroll = false;
        };
        applyNow();
        if (grid.contentHeight <= 0 && m.count > 0)
            Qt.callLater(applyNow);
    }

    onFileModelChanged: {
        root.typeAheadQuery = "";
        root._lastClickMs = 0;
        root._lastClickIdx = -1;
        root.restoringScroll = true;
        if (root.alive)
            syncScrollState();
    }

    Component.onCompleted: {
        root.alive = true;
        syncScrollState();
    }
    Component.onDestruction: root.alive = false

    Connections {
        target: root.fileModel

        function onModelAboutToBeReset(): void {
            if (!root.restoringScroll && root.fileModel && root.lastSavedModel === root.fileModel && root.fileModel.hasLoadedOnce) {
                const minY = grid.originY - grid.topMargin;
                root.fileModel.savedScrollY = Math.max(0, grid.contentY - minY);
            }
            root.restoringScroll = true;
        }

        function onModelResetCompleted(): void {
            root.typeAheadQuery = "";
            root.syncScrollState();
        }

        function onPendingScrollPathChanged(): void {
            const m = root.fileModel;
            if (!m || !m.hasLoadedOnce || m.loading || !m.pendingScrollPath || m.pendingScrollPath.length === 0)
                return;
            const idx = m.indexOfPath(m.pendingScrollPath);
            if (idx >= 0) {
                m.clearPendingScrollPath();
                Qt.callLater(() => root.ensureIndexVisibleSmooth(idx));
            }
        }
    }

    function hitTestDropTarget(wx: real, wy: real): var {
        if (!root.fileModel || root.fileModel.isTrash || root.fileModel.isArchive || root.fileModel.isRecent)
            return null;
        const gpt = grid.mapFromItem(null, wx, wy);
        if (gpt.x < 0 || gpt.y < 0 || gpt.x > grid.width || gpt.y > grid.height)
            return null;
        const cpt = grid.contentItem.mapFromItem(null, wx, wy);
        const idx = grid.indexAt(cpt.x, cpt.y);
        if (idx < 0)
            return null;
        const entry = root.fileModel.get(idx);
        if (entry && entry.isDir)
            return { path: entry.path, label: entry.name };
        return null;
    }

    function escHtml(s: string): string {
        return String(s || "").replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
    }

    function snapshotSelectedIndices(): var {
        const res = [];
        if (!root.fileModel)
            return res;
        for (let i = 0; i < root.fileModel.count; ++i) {
            if (root.fileModel.isSelected(i))
                res.push(i);
        }
        return res;
    }

    function scrollBy(dy: real): bool {
        const minY = grid.originY - grid.topMargin;
        const maxY = Math.max(minY, grid.originY + grid.contentHeight + grid.bottomMargin - grid.height);
        if (maxY <= minY)
            return false;
        const next = Math.max(minY, Math.min(maxY, grid.contentY + dy));
        if (Math.abs(next - grid.contentY) < 0.5)
            return false;
        grid.contentY = next;
        return true;
    }

    function parentDirOf(p: string): string {
        const clean = p.replace(/\/+$/, "");
        const slash = clean.lastIndexOf("/");
        return slash <= 0 ? "/" : clean.substring(0, slash);
    }

    function allFromCurrentDir(paths: var): bool {
        if (!paths || paths.length === 0)
            return true;
        const cur = root.fileModel.path.replace(/\/+$/, "") || "/";
        for (let i = 0; i < paths.length; ++i) {
            if (parentDirOf(paths[i]) !== cur)
                return false;
        }
        return true;
    }

    function updateRubberSelection(): void {
        const endC = grid.contentItem.mapFromItem(root, root.rubberEndX, root.rubberEndY);
        const minX = Math.min(root.rubberStartCX, endC.x);
        const maxX = Math.max(root.rubberStartCX, endC.x);
        const minY = Math.min(root.rubberStartCY, endC.y);
        const maxY = Math.max(root.rubberStartCY, endC.y);

        const combined = root.rubberBaseIndices ? root.rubberBaseIndices.slice() : [];
        const seen = {};
        for (let b = 0; b < combined.length; ++b)
            seen[combined[b]] = true;

        const ox = grid.originX;
        const oy = grid.originY;
        const total = root.fileModel.count;
        for (let i = 0; i < total; ++i) {
            if (root.dirPickerOnly) {
                const e = root.fileModel.get(i);
                if (!e || !e.isDir)
                    continue;
            }
            const col = i % root.columns;
            const row = Math.floor(i / root.columns);
            const ix = ox + col * root.itemCellW + 4;
            const iy = oy + row * grid.cellHeight + 4;
            const iw = root.itemCellW - 8;
            const ih = grid.cellHeight - 8;
            if (ix <= maxX && ix + iw >= minX && iy <= maxY && iy + ih >= minY) {
                if (!seen[i]) {
                    seen[i] = true;
                    combined.push(i);
                }
            }
        }
        root.fileModel.selectIndices(combined, false);
    }

    Timer {
        id: autoScrollTimer

        interval: 16
        repeat: true
        running: root.visible && (root.draggingSelection || (root.dragController !== null && root.dragController.anyActive))
        onTriggered: {
            if (root.draggingSelection) {
                let dy = 0;
                if (root.rubberEndY < 28)
                    dy = -Math.max(4, (28 - root.rubberEndY) * 0.45);
                else if (root.rubberEndY > root.height - 28)
                    dy = Math.max(4, (root.rubberEndY - (root.height - 28)) * 0.45);
                if (dy !== 0 && root.scrollBy(dy))
                    root.updateRubberSelection();
            } else if (root.dragController && root.dragController.anyActive && root.dragController.hasPointerPos) {
                const pt = grid.mapFromItem(null, root.dragController.winX, root.dragController.winY);
                if (pt.x >= -Tokens.dp(12) && pt.x <= grid.width + Tokens.dp(12)) {
                    const edgeZone = Tokens.dp(52);
                    const topOut = Tokens.dp(18);
                    const botOut = Tokens.dp(40);
                    let dy = 0;
                    if (pt.y >= -topOut && pt.y < edgeZone) {
                        const t = Math.max(0, Math.min(1, (edgeZone - pt.y) / (edgeZone + topOut * 0.5)));
                        dy = -(3.0 + t * t * 18.0);
                    } else if (pt.y > grid.height - edgeZone && pt.y <= grid.height + botOut) {
                        const t = Math.max(0, Math.min(1, (pt.y - (grid.height - edgeZone)) / (edgeZone + botOut * 0.5)));
                        dy = 3.0 + t * t * 18.0;
                    }
                    if (dy !== 0 && root.scrollBy(dy))
                        root.dragController.updateHover(root.dragController.winX, root.dragController.winY);
                }
            }
        }
    }

    // Empty-space click / marquee rubber band / right click (placed BEFORE GridView so interactive:false lets empty-space events reach it cleanly)
    MouseArea {
        id: bgMouse

        anchors.fill: parent
        preventStealing: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton

        onPressed: mouse => {
            grid.forceActiveFocus();
            root._lastClickMs = 0;
            root._lastClickIdx = -1;
            if (mouse.button === Qt.RightButton) {
                const pt = bgMouse.mapToItem(null, mouse.x, mouse.y);
                root.contextMenuRequested(pt.x, pt.y, -1);
                return;
            }
            const additive = (mouse.modifiers & Qt.ControlModifier) !== 0;
            if (additive) {
                root.rubberBaseIndices = root.snapshotSelectedIndices();
            } else {
                root.rubberBaseIndices = [];
                root.fileModel.clearSelection();
            }
            const cpt = grid.contentItem.mapFromItem(root, mouse.x, mouse.y);
            root.draggingSelection = false;
            root.rubberStartCX = cpt.x;
            root.rubberStartCY = cpt.y;
            root.rubberEndX = mouse.x;
            root.rubberEndY = mouse.y;
        }

        onPositionChanged: mouse => {
            if ((mouse.buttons & Qt.LeftButton) === 0)
                return;
            root.rubberEndX = mouse.x;
            root.rubberEndY = mouse.y;
            const startPt = root.mapFromItem(grid.contentItem, root.rubberStartCX, root.rubberStartCY);
            if (!root.draggingSelection &&
                (Math.abs(mouse.x - startPt.x) > 5 || Math.abs(mouse.y - startPt.y) > 5)) {
                root.draggingSelection = true;
            }
            if (root.draggingSelection)
                root.updateRubberSelection();
        }

        onReleased: {
            root.draggingSelection = false;
        }

        onCanceled: {
            root.draggingSelection = false;
        }
    }

    VerticalFadeGridView {
        id: grid

        anchors.fill: parent
        anchors.leftMargin: Tokens.padding.medium
        anchors.rightMargin: Tokens.padding.medium
        topMargin: Tokens.padding.small
        bottomMargin: Tokens.padding.extraExtraLarge
        leftMargin: 0
        rightMargin: 0
        cellWidth: root.itemCellW
        cellHeight: root.liveCellH
        clip: true
        focus: true
        interactive: false
        boundsBehavior: Flickable.StopAtBounds
        cacheBuffer: AppController.performanceProfile === "low_memory" ? 160 : 360

        model: root.fileModel

        Timer {
            id: gridSaveScrollTimer
            interval: 120
            repeat: false
            onTriggered: {
                if (!root.restoringScroll && root.fileModel && root.fileModel === root.lastSavedModel
                        && root.fileModel.hasLoadedOnce && !root.fileModel.loading) {
                    const minY = grid.originY - grid.topMargin;
                    root.fileModel.savedScrollY = Math.max(0, grid.contentY - minY);
                }
            }
        }

        onContentYChanged: {
            if (!root.restoringScroll && root.fileModel && root.fileModel === root.lastSavedModel
                    && root.fileModel.hasLoadedOnce && !root.fileModel.loading) {
                gridSaveScrollTimer.restart();
            }
            if (root.visible && root.dragController && root.dragController.anyActive && root.dragController.hasPointerPos)
                root.dragController.updateHover(root.dragController.winX, root.dragController.winY);
        }

        SmoothWheelHandler {
            id: gridSmoothWheel
            flickable: grid
            onControlWheel: (angleY, pixelY) => root.handleScaleWheel(angleY, pixelY)
        }

        // Official Caelestia FolderContents spring transitions
        add: Transition {
            Anim {
                properties: "opacity,scale"
                from: 0
                to: 1
            }
        }
        remove: Transition {
            Anim {
                type: Anim.DefaultEffects
                property: "opacity"
                to: 0
            }
            Anim {
                property: "scale"
                to: 0.6
            }
        }
        displaced: Transition {
            Anim {
                type: Anim.DefaultEffects
                properties: "opacity,scale"
                to: 1
                easing: Tokens.anim.standardDecel
            }
            Anim {
                properties: "x,y"
            }
        }

        // Navigation & selection keyboard support

        Keys.onReturnPressed: {
            const paths = root.fileModel.selectedPaths();
            if (paths.length === 1) {
                const idx = root.fileModel.indexOfPath(paths[0]);
                if (idx >= 0)
                    root.itemActivated(idx, root.fileModel.get(idx));
            }
        }
        Keys.onEnterPressed: {
            const paths = root.fileModel.selectedPaths();
            if (paths.length === 1) {
                const idx = root.fileModel.indexOfPath(paths[0]);
                if (idx >= 0)
                    root.itemActivated(idx, root.fileModel.get(idx));
            }
        }
        Keys.onLeftPressed: event => {
            if (!root.fileModel || root.fileModel.count <= 0 || root.renamingPath.length > 0)
                return;
            if (event.modifiers !== Qt.NoModifier)
                return;
            event.accepted = true;
            if (!root.canStepArrowRepeat(event))
                return;
            const cur = root.currentNavIndex();
            const next = cur < 0 ? 0 : Math.max(0, cur - 1);
            root.selectAndScrollSmooth(next);
        }
        Keys.onRightPressed: event => {
            if (!root.fileModel || root.fileModel.count <= 0 || root.renamingPath.length > 0)
                return;
            if (event.modifiers !== Qt.NoModifier)
                return;
            event.accepted = true;
            if (!root.canStepArrowRepeat(event))
                return;
            const cur = root.currentNavIndex();
            const next = cur < 0 ? 0 : Math.min(root.fileModel.count - 1, cur + 1);
            root.selectAndScrollSmooth(next);
        }
        Keys.onUpPressed: event => {
            if (!root.fileModel || root.fileModel.count <= 0 || root.renamingPath.length > 0)
                return;
            if (event.modifiers !== Qt.NoModifier)
                return;
            event.accepted = true;
            if (!root.canStepArrowRepeat(event))
                return;
            const cur = root.currentNavIndex();
            const next = cur < 0 ? 0 : Math.max(0, cur - root.columns);
            root.selectAndScrollSmooth(next);
        }
        Keys.onDownPressed: event => {
            if (!root.fileModel || root.fileModel.count <= 0 || root.renamingPath.length > 0)
                return;
            if (event.modifiers !== Qt.NoModifier)
                return;
            event.accepted = true;
            if (!root.canStepArrowRepeat(event))
                return;
            const cur = root.currentNavIndex();
            const next = cur < 0 ? 0 : Math.min(root.fileModel.count - 1, cur + root.columns);
            root.selectAndScrollSmooth(next);
        }
        Keys.onPressed: event => root.handleTypeAheadKey(event)

        delegate: Item {
            id: cellHost

            width: grid.cellWidth
            height: grid.cellHeight

            required property int index
            required property string name
            required property string displayName
            required property string baseName
            required property string extension
            required property string path
            required property double size
            required property var modified
            required property string mimeType
            required property bool isDir
            required property bool isSymlink
            required property bool isHidden
            required property string iconName
            required property bool isThumbnailable
            required property bool isPartialDownload
            required property bool isDownloadingActively
            required property bool selected
            readonly property bool isIconThumb: {
                if (isDir)
                    return false;
                const low = name.toLowerCase();
                return low.endsWith(".exe") || low.endsWith(".dll") || low.endsWith(".scr") || low.endsWith(".ocx")
                    || low.endsWith(".desktop") || low.endsWith(".apk") || low.endsWith(".ico")
                    || low.endsWith(".icns") || low.endsWith(".cur") || low.endsWith(".svg") || low.endsWith(".svgz");
            }

            GridView.delayRemove: cardMouse.pressMode === "rubber"

            readonly property bool isVideo: {
                if (isDir)
                    return false;
                if (mimeType.toLowerCase().startsWith("video/"))
                    return true;
                const low = name.toLowerCase();
                const dot = low.lastIndexOf(".");
                if (dot < 0)
                    return false;
                return ["mp4", "mkv", "webm", "mov", "avi", "m4v", "wmv", "flv"].includes(low.substring(dot + 1));
            }
            readonly property bool isAudio: {
                if (isDir || isVideo)
                    return false;
                if (mimeType.toLowerCase().startsWith("audio/"))
                    return true;
                const low = name.toLowerCase();
                const dot = low.lastIndexOf(".");
                if (dot < 0)
                    return false;
                return ["mp3", "flac", "ogg", "oga", "opus", "wav", "m4a", "aac", "alac", "wma", "aiff"].includes(low.substring(dot + 1));
            }
            readonly property bool isCut: AppController.hasClipboardFiles && AppController.isPathCut(path)
            readonly property bool isRenaming: root.renamingPath === path
            readonly property bool isContextTarget: index >= 0 && root.contextTargetIndex === index
            readonly property bool isDirPickerDisabled: root.dirPickerOnly && !isDir
            readonly property bool isBeingDragged: root.dragController !== null && root.dragController.anyActive
                && root.dragController.effectivePaths.includes(path)
            readonly property bool isDropTarget: isDir && !root.fileModel.isTrash && !root.fileModel.isArchive && !root.fileModel.isRecent
                && root.dragController !== null && root.dragController.anyActive
                && root.dragController.hoveredTargetZone === "folder"
                && root.dragController.hoveredTargetPath === path

            StyledRect {
                id: card

                anchors.fill: parent
                anchors.margins: 3
                radius: Tokens.rounding.large
                clip: true
                color: {
                    if (cellHost.isDropTarget)
                        return Colours.palette.m3primaryContainer;
                    if (cellHost.selected)
                        return Colours.palette.m3secondaryContainer;
                    return AppController.showItemBackground ? Colours.ui.fileItemBg : "transparent";
                }
                border.width: (cellHost.isDropTarget || cellHost.isContextTarget) ? 1.5 : 0
                border.color: cellHost.isDropTarget
                    ? Colours.palette.m3primary
                    : Qt.alpha(Colours.palette.m3primary, 0.7)
                opacity: (cellHost.isCut || cellHost.isBeingDragged) ? 0.45 : 1.0
                scale: cardMouse.pressMode === "dragReady" ? 0.96 : 1.0

                Behavior on scale {
                    Anim {
                        type: Anim.FastSpatial
                    }
                }

                StateLayer {
                    id: cardMouse

                    acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                    preventStealing: true
                    showHoverBackground: !cellHost.isDirPickerDisabled
                    radius: card.radius
                    color: cellHost.selected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface
                    cursorShape: (AppController.singleClickOpen && !cellHost.isDirPickerDisabled) ? Qt.PointingHandCursor : Qt.ArrowCursor

                    property real dragStartX: 0
                    property real dragStartY: 0
                    property int pressModifiers: 0
                    property string pressMode: "idle" // "idle" | "unselectedPending" | "dragReady" | "rubber"
                    property bool suppressClick: false

                    Timer {
                        id: cardDragHoldTimer

                        interval: 220
                        repeat: false
                        onTriggered: {
                            if (cardMouse.pressMode === "unselectedPending" && (cardMouse.pressModifiers & Qt.ControlModifier) === 0)
                                cardMouse.pressMode = "dragReady";
                        }
                    }

                    onPressed: mouse => {
                        grid.forceActiveFocus();
                        cardDragHoldTimer.stop();
                        if (cellHost.isDirPickerDisabled) {
                            pressMode = "idle";
                            suppressClick = true;
                            return;
                        }
                        dragStartX = mouse.x;
                        dragStartY = mouse.y;
                        pressModifiers = mouse.modifiers;
                        pressMode = "idle";
                        suppressClick = false;
                        if (mouse.button === Qt.RightButton) {
                            // Never mutate persistent selection on right-click
                            const pt = cardMouse.mapToItem(null, mouse.x, mouse.y);
                            root.contextMenuRequested(pt.x, pt.y, cellHost.index);
                            return;
                        }
                        if (mouse.button === Qt.LeftButton) {
                            if ((mouse.modifiers & Qt.ControlModifier) !== 0) {
                                pressMode = "unselectedPending";
                            } else if (cellHost.selected) {
                                pressMode = "dragReady";
                            } else {
                                pressMode = "unselectedPending";
                                cardDragHoldTimer.start();
                            }
                        }
                    }

                    onPositionChanged: mouse => {
                        if ((mouse.buttons & Qt.LeftButton) === 0)
                            return;
                        const dist = Math.hypot(mouse.x - dragStartX, mouse.y - dragStartY);
                        if (pressMode === "unselectedPending") {
                            if (dist <= 8)
                                return;
                            cardDragHoldTimer.stop();
                            suppressClick = true;
                            pressMode = "rubber";
                            if ((pressModifiers & Qt.ControlModifier) !== 0) {
                                root.rubberBaseIndices = root.snapshotSelectedIndices();
                            } else {
                                root.rubberBaseIndices = [];
                                root.fileModel.clearSelection();
                            }
                            const cpt = grid.contentItem.mapFromItem(cardMouse, dragStartX, dragStartY);
                            const rpt = cardMouse.mapToItem(root, mouse.x, mouse.y);
                            root.rubberStartCX = cpt.x;
                            root.rubberStartCY = cpt.y;
                            root.rubberEndX = rpt.x;
                            root.rubberEndY = rpt.y;
                            root.draggingSelection = true;
                            root.updateRubberSelection();
                            return;
                        }
                        if (pressMode === "rubber") {
                            const rpt = cardMouse.mapToItem(root, mouse.x, mouse.y);
                            root.rubberEndX = rpt.x;
                            root.rubberEndY = rpt.y;
                            root.updateRubberSelection();
                            return;
                        }
                        if (pressMode === "dragReady" && dist > 8 && !root.fileModel.isTrash && root.dragController) {
                            suppressClick = true;
                            pressMode = "idle";
                            root._lastClickMs = 0;
                            root._lastClickIdx = -1;
                            if (!cellHost.selected) {
                                if ((pressModifiers & Qt.ControlModifier) !== 0)
                                    root.fileModel.selectItem(cellHost.index, false, true);
                                else
                                    root.fileModel.selectOnly(cellHost.index);
                            }
                            const dragPaths = root.fileModel.selectedPaths();
                            const wpt = cardMouse.mapToItem(null, mouse.x, mouse.y);
                            root.dragController.startNativeDrag(dragPaths, wpt.x, wpt.y);
                        }
                    }

                    onReleased: {
                        cardDragHoldTimer.stop();
                        if (pressMode === "rubber")
                            root.draggingSelection = false;
                        pressMode = "idle";
                    }
                    onCanceled: {
                        cardDragHoldTimer.stop();
                        if (pressMode === "rubber")
                            root.draggingSelection = false;
                        pressMode = "idle";
                    }

                    onClicked: mouse => {
                        cardDragHoldTimer.stop();
                        const wasSuppressed = suppressClick;
                        suppressClick = false;
                        if (cellHost.isDirPickerDisabled)
                            return;
                        if (!wasSuppressed && mouse.button === Qt.LeftButton) {
                            const ctrl = (mouse.modifiers & Qt.ControlModifier) !== 0;
                            const shift = (mouse.modifiers & Qt.ShiftModifier) !== 0;
                            if (AppController.singleClickOpen && !ctrl && !shift && !root.dirPickerOnly) {
                                root._lastClickMs = 0;
                                root._lastClickIdx = -1;
                                root.fileModel.selectOnly(cellHost.index);
                                root.itemActivated(cellHost.index, root.fileModel.get(cellHost.index));
                            } else {
                                const nowMs = Date.now();
                                const wpt = cardMouse.mapToItem(null, mouse.x, mouse.y);
                                const isDouble = !ctrl && !shift
                                        && root._lastClickIdx === cellHost.index
                                        && (nowMs - root._lastClickMs) <= 360
                                        && Math.hypot(wpt.x - root._lastClickX, wpt.y - root._lastClickY) <= 10;
                                if (isDouble) {
                                    root._lastClickMs = 0;
                                    root._lastClickIdx = -1;
                                    root.itemActivated(cellHost.index, root.fileModel.get(cellHost.index));
                                } else {
                                    root._lastClickMs = nowMs;
                                    root._lastClickIdx = cellHost.index;
                                    root._lastClickX = wpt.x;
                                    root._lastClickY = wpt.y;
                                    root.fileModel.selectItem(cellHost.index, ctrl, shift);
                                }
                            }
                        } else if (mouse.button === Qt.MiddleButton) {
                            root.itemMiddleClicked(cellHost.index, root.fileModel.get(cellHost.index));
                        }
                    }
                }

                Item {
                    id: cardHostHelper
                }
                readonly property alias thumbVisualItem: visualBox

                // Icon or Thumbnail
                Item {
                    id: visualBox

                    readonly property bool allowThumb: AppController.showThumbnails && cellHost.isThumbnailable && cellHost.size > 0 && !cellHost.isPartialDownload
                    readonly property bool thumbReady: allowThumb && thumbImg.status === Image.Ready
                    readonly property bool thumbPending: allowThumb && thumbImg.status !== Image.Ready && thumbImg.status !== Image.Error
                    readonly property bool showDownloadSpinner: cellHost.isPartialDownload && cellHost.isDownloadingActively

                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.top: parent.top
                    anchors.topMargin: root.iconTopMargin
                    width: root.iconBoxSize
                    height: root.iconBoxSize
                    opacity: (cellHost.isHidden || cellHost.isDirPickerDisabled) ? 0.52 : 1.0

                    Image {
                        id: iconImg

                        readonly property bool shouldShow: !cellHost.isPartialDownload && (!visualBox.allowThumb || thumbImg.status === Image.Error) && status === Image.Ready

                        anchors.centerIn: parent
                        width: Math.round(52 * Tokens.uiScale * root.contentScale)
                        height: Math.round(52 * Tokens.uiScale * root.contentScale)
                        asynchronous: true
                        cache: false
                        smooth: true
                        mipmap: true
                        fillMode: Image.PreserveAspectFit
                        sourceSize.width: 96
                        sourceSize.height: 96
                        opacity: shouldShow ? 1 : 0
                        visible: opacity > 0

                        Behavior on opacity {
                            Anim {
                                type: Anim.FastEffects
                            }
                        }

                        source: (!visualBox.allowThumb || thumbImg.status === Image.Error) && !visualBox.showDownloadSpinner
                            ? ("image://nest-icon/" + encodeURIComponent(cellHost.iconName)
                                + "?v=" + AppController.iconThemeRevision
                                + (AppController.isNestIconThemeActive
                                    ? ((cellHost.isDir ? ("&a=" + encodeURIComponent(Colours.palette.m3primary.toString())) : "")
                                        + (Colours.light ? "&l=1" : ""))
                                    : ""))
                            : ""
                    }

                    // Lazy partial download visual (zero LoadingIndicator/FrameAnimation overhead on normal files)
                    Loader {
                        anchors.fill: parent
                        active: cellHost.isPartialDownload
                        asynchronous: false
                        sourceComponent: Item {
                            anchors.fill: parent

                            Image {
                                anchors.centerIn: parent
                                width: Math.round(52 * Tokens.uiScale * root.contentScale)
                                height: Math.round(52 * Tokens.uiScale * root.contentScale)
                                asynchronous: true
                                cache: false
                                smooth: true
                                fillMode: Image.PreserveAspectFit
                                sourceSize.width: 64
                                sourceSize.height: 64
                                source: "image://nest-icon/application-x-partial-download?v=" + AppController.iconThemeRevision
                                    + (AppController.isNestIconThemeActive && Colours.light ? "&l=1" : "")
                                opacity: !visualBox.showDownloadSpinner ? 1 : 0
                                scale: !visualBox.showDownloadSpinner ? 1 : 0.85
                                visible: opacity > 0.01

                                Behavior on opacity {
                                    enabled: Tokens.animationsEnabled
                                    NumberAnimation { duration: Math.round(180 * Tokens.anim.durations.scale); easing.type: Easing.OutCubic }
                                }
                                Behavior on scale {
                                    enabled: Tokens.animationsEnabled
                                    NumberAnimation { duration: Math.round(180 * Tokens.anim.durations.scale); easing.type: Easing.OutCubic }
                                }
                            }

                            LoadingIndicator {
                                anchors.centerIn: parent
                                implicitSize: Math.round(36 * Tokens.uiScale * root.contentScale)
                                animated: visualBox.showDownloadSpinner
                                opacity: visualBox.showDownloadSpinner ? 1 : 0
                                scale: visualBox.showDownloadSpinner ? 1 : 0.85
                                visible: opacity > 0.01

                                Behavior on opacity {
                                    enabled: Tokens.animationsEnabled
                                    NumberAnimation { duration: Math.round(180 * Tokens.anim.durations.scale); easing.type: Easing.OutCubic }
                                }
                                Behavior on scale {
                                    enabled: Tokens.animationsEnabled
                                    NumberAnimation { duration: Math.round(180 * Tokens.anim.durations.scale); easing.type: Easing.OutCubic }
                                }
                            }
                        }
                    }

                    MaterialIcon {
                        readonly property bool shouldShow: !cellHost.isPartialDownload && (!visualBox.allowThumb || thumbImg.status === Image.Error) && iconImg.status !== Image.Ready

                        anchors.centerIn: parent
                        opacity: shouldShow ? 1 : 0
                        visible: opacity > 0
                        text: cellHost.isDir ? "folder" : "note"
                        fill: 1
                        color: cellHost.isDir ? Colours.palette.m3primary : Colours.palette.m3onSurfaceVariant
                        fontStyle: Tokens.font.icon.builders.extraLarge.scale(1.15).build()

                        Behavior on opacity {
                            Anim {
                                type: Anim.FastEffects
                            }
                        }
                    }

                    // Zero-FBO thumbnail (pre-rounded in C++ ThumbnailProvider; .exe stays unclipped PreserveAspectFit)
                    Item {
                        id: thumbClip

                        anchors.fill: parent
                        opacity: visualBox.thumbReady ? 1 : 0
                        visible: opacity > 0

                        Behavior on opacity {
                            Anim {
                                type: Anim.FastEffects
                            }
                        }

                        Image {
                            id: thumbImg

                            anchors.fill: parent
                            asynchronous: true
                            cache: false
                            smooth: true
                            mipmap: true
                            fillMode: cellHost.isIconThumb ? Image.PreserveAspectFit : Image.PreserveAspectCrop
                            sourceSize.width: 160
                            sourceSize.height: 160
                            source: visualBox.allowThumb
                                ? ("image://nest-thumb/" + encodeURIComponent(cellHost.path)
                                   + "?s=" + cellHost.size
                                   + "&m=" + (cellHost.modified ? cellHost.modified.getTime() : 0)
                                   + "&r=1")
                                : ""
                        }

                        StyledRect {
                            anchors.centerIn: parent
                            width: Math.round(26 * Tokens.uiScale * Math.max(0.85, root.contentScale))
                            height: Math.round(26 * Tokens.uiScale * Math.max(0.85, root.contentScale))
                            radius: Tokens.rounding.full
                            visible: AppController.showMediaBadges && (cellHost.isVideo || cellHost.isAudio) && visualBox.thumbReady
                            color: Qt.alpha("#000000", 0.56)

                            MaterialIcon {
                                anchors.centerIn: parent
                                text: cellHost.isVideo ? "play_arrow" : "music_note"
                                fill: 1
                                fontStyle: Tokens.font.icon.size(16 * Tokens.uiScale).build()
                                color: "#ffffff"
                            }
                        }
                    }

                    // Symlink badge
                    StyledRect {
                        visible: cellHost.isSymlink && !(cellHost.isDir && AppController.isNestIconThemeActive)
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        implicitWidth: Math.round(18 * Tokens.uiScale)
                        implicitHeight: Math.round(18 * Tokens.uiScale)
                        radius: Tokens.rounding.full
                        color: Colours.palette.m3surfaceContainerHighest

                        MaterialIcon {
                            anchors.centerIn: parent
                            text: "link"
                            fontStyle: Tokens.font.icon.size(11 * Tokens.uiScale).build()
                            color: Colours.palette.m3primary
                        }
                    }
                }

                // Pixel-exact grapheme- & emoji-aware filename layout; keeps extension tag intact on line 2 if wrapped
                StyledText {
                    id: nameLbl

                    readonly property color fgCol: cellHost.selected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface
                    readonly property color extCol: Qt.alpha(fgCol, 0.58)
                    readonly property string formattedLabel: {
                        const baseRaw = cellHost.extension.length > 0 ? cellHost.baseName : cellHost.displayName;
                        const extRaw = cellHost.extension;
                        const fullRaw = baseRaw + extRaw;
                        const availW = Math.max(40, width);
                        const layout = AppController.layoutGridFileName(
                            baseRaw, extRaw, rootGridFontMetrics.font, availW, 2);
                        const lines = layout.lines || [];
                        const q = root.typeAheadQuery;
                        const mStart = q.length > 0 ? fullRaw.toLowerCase().indexOf(q.toLowerCase()) : -1;
                        const mEnd = mStart >= 0 ? (mStart + q.length) : -1;
                        const hlCol = String(Colours.ui.searchHighlight);

                        const fmtPiece = (txt, pieceOffset) => {
                            if (txt.length === 0)
                                return "";
                            return mStart >= 0
                                ? root.highlightSliceHtml(txt, pieceOffset, mStart, mEnd, hlCol)
                                : root.escHtml(txt);
                        };

                        let searchFrom = 0;
                        const outHtmlLines = [];
                        for (let i = 0; i < lines.length; ++i) {
                            const ln = lines[i];
                            const bTxt = String((ln && ln.base) || "");
                            const eTxt = String((ln && ln.ext) || "");
                            let html = "";
                            if (bTxt.length > 0) {
                                if (bTxt.endsWith("…")) {
                                    const rawPrefix = bTxt.slice(0, -1);
                                    const foundAt = rawPrefix.length > 0 ? baseRaw.indexOf(rawPrefix, searchFrom) : -1;
                                    if (mStart >= 0 && foundAt >= 0) {
                                        html += root.highlightSliceHtml(rawPrefix, foundAt, mStart, mEnd, hlCol)
                                            + root.escHtml("…");
                                    } else {
                                        html += root.escHtml(bTxt);
                                    }
                                    if (foundAt >= 0)
                                        searchFrom = foundAt + rawPrefix.length;
                                } else {
                                    const foundAt = baseRaw.indexOf(bTxt, searchFrom);
                                    html += fmtPiece(bTxt, foundAt >= 0 ? foundAt : searchFrom);
                                    if (foundAt >= 0)
                                        searchFrom = foundAt + bTxt.length;
                                }
                            }
                            if (eTxt.length > 0)
                                html += "<font color=\"" + String(extCol) + "\">" + fmtPiece(eTxt, baseRaw.length) + "</font>";
                            if (html.length > 0)
                                outHtmlLines.push(html);
                        }
                        return outHtmlLines.join("<br/>");
                    }

                    visible: !cellHost.isRenaming
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: visualBox.bottom
                    anchors.topMargin: root.labelTopGap
                    anchors.leftMargin: Math.max(4, Math.round(6 * Tokens.uiScale))
                    anchors.rightMargin: Math.max(4, Math.round(6 * Tokens.uiScale))
                    clip: true

                    textFormat: Text.StyledText
                    text: formattedLabel
                    font: Tokens.font.body.small
                    color: fgCol
                    opacity: cellHost.isDirPickerDisabled ? 0.52 : 1.0
                    horizontalAlignment: Text.AlignHCenter
                    maximumLineCount: 2
                    wrapMode: Text.NoWrap
                    elide: Text.ElideNone
                }

                // Inline Rename Field
                Loader {
                    active: cellHost.isRenaming
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: visualBox.bottom
                    anchors.topMargin: 4
                    anchors.leftMargin: 4
                    anchors.rightMargin: 4

                    sourceComponent: StyledTextField {
                        id: renameField

                        text: cellHost.name
                        font: Tokens.font.body.small
                        horizontalAlignment: TextInput.AlignHCenter
                        Component.onCompleted: {
                            forceActiveFocus();
                            const dot = text.lastIndexOf(".");
                            if (!cellHost.isDir && dot > 0)
                                select(0, dot);
                            else
                                selectAll();
                        }
                        onAccepted: root.renameCommitted(cellHost.path, text)
                        Keys.onEscapePressed: root.renameCancelled()
                        onActiveFocusChanged: {
                            if (!activeFocus && cellHost.isRenaming)
                                root.renameCancelled();
                        }
                    }
                }
            }
        }
    }

    StyledScrollBar {
        flickable: grid
        standalone: true
        orientation: Qt.Vertical
        anchors.left: grid.right
        anchors.leftMargin: 2
        anchors.top: grid.top
        anchors.topMargin: grid.topMargin
        anchors.bottom: grid.bottom
        anchors.bottomMargin: Tokens.padding.small
    }

    // M3E Marquee Rubber-band Selection Box
    StyledRect {
        readonly property point startPt: {
            const _x = grid.contentX;
            const _y = grid.contentY;
            return root.mapFromItem(grid.contentItem, root.rubberStartCX, root.rubberStartCY);
        }
        readonly property real clampedEndX: Math.max(0, Math.min(root.width, root.rubberEndX))
        readonly property real clampedEndY: Math.max(0, Math.min(root.height, root.rubberEndY))
        readonly property real clampedStartX: Math.max(0, Math.min(root.width, startPt.x))
        readonly property real clampedStartY: Math.max(0, Math.min(root.height, startPt.y))

        visible: root.draggingSelection
        z: 20
        x: Math.min(clampedStartX, clampedEndX)
        y: Math.min(clampedStartY, clampedEndY)
        width: Math.abs(clampedEndX - clampedStartX)
        height: Math.abs(clampedEndY - clampedStartY)
        radius: Tokens.rounding.small
        color: Qt.alpha(Colours.palette.m3primary, 0.14)
        border.width: 1.5
        border.color: Colours.palette.m3primary
    }
}
