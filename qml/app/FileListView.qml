pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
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
    signal goUpRequested()
    signal scaleNoticeRequested(string text)

    property int _hdrSortField: fileModel ? fileModel.sortField : FileModel.Name
    property int _hdrSortOrder: fileModel ? fileModel.sortOrder : FileModel.Ascending
    property bool _hdrIsTrash: fileModel ? fileModel.isTrash : false

    Connections {
        target: root.fileModel
        function onModelResetCompleted(): void {
            if (!root.fileModel)
                return;
            root._hdrSortField = root.fileModel.sortField;
            root._hdrSortOrder = root.fileModel.sortOrder;
            root._hdrIsTrash = root.fileModel.isTrash;
        }
        function onSortFieldChanged(): void {
            if (root.fileModel && !root.fileModel.loading)
                root._hdrSortField = root.fileModel.sortField;
        }
        function onSortOrderChanged(): void {
            if (root.fileModel && !root.fileModel.loading)
                root._hdrSortOrder = root.fileModel.sortOrder;
        }
        function onPathChanged(): void {
            if (root.fileModel && !root.fileModel.loading)
                root._hdrIsTrash = root.fileModel.isTrash;
        }
    }

    property bool alive: false
    readonly property bool dirPickerOnly: winCfg.pickerMode === "open" && winCfg.pickerDirectory
    readonly property real targetContentScale: AppController.listScale / 100.0
    property real contentScale: targetContentScale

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

    function escHtml(s: string): string {
        return String(s || "").replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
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

    readonly property int rowHeight: Math.round(48 * Tokens.uiScale * root.contentScale)
    readonly property int rowGap: 2
    readonly property int iconBoxSize: Math.round(28 * Tokens.uiScale * root.contentScale)
    readonly property bool treeActive: root.fileModel !== null && root.fileModel.treeEnabled && !root.fileModel.isTrash && !root.fileModel.isArchive
    readonly property real indentPerLevel: Math.round(24 * Tokens.uiScale * root.contentScale)
    readonly property int metaColWidth: Math.round(118 * Tokens.uiScale)
    readonly property var visibleCols: {
        const cfg = AppController.listColumnsConfig || [];
        const out = [];
        for (let i = 0; i < cfg.length; ++i) {
            const c = cfg[i];
            if (c && c.enabled)
                out.push(c);
        }
        return out;
    }

    function colAlignment(cIdx: int, total: int): int {
        if (cIdx === total - 1)
            return Text.AlignRight;
        if (total >= 3 && cIdx === 0)
            return Text.AlignLeft;
        return Text.AlignHCenter;
    }

    function colSortField(colId: string): int {
        if (colId === "size")
            return FileModel.Size;
        if (colId === "type")
            return FileModel.Type;
        return FileModel.Modified;
    }

    function focusListOrGrid(): void {
        if (root.renamingPath.length === 0)
            listView.forceActiveFocus();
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
        const cur = AppController.listScale;
        const next = Math.max(70, Math.min(160, Math.round((cur + stepDir) / 10) * 10));
        if (next !== cur)
            AppController.listScale = next;
        root.scaleNoticeRequested(next + "%");
    }

    function centerIndexSmooth(idx: int): void {
        if (!root.fileModel || idx < 0 || idx >= root.fileModel.count)
            return;
        const step = root.rowHeight + root.rowGap;
        const itemTop = listView.originY + idx * step;
        const centerY = itemTop + root.rowHeight * 0.5 - listView.height * 0.5;
        listSmoothWheel.targetY = listSmoothWheel.clampY(centerY);
        listSmoothWheel.smoothing = true;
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
        listSmoothWheel.smoothing = false;
        const minY = listView.originY - listView.topMargin;
        const maxY = Math.max(minY, listView.originY + listView.contentHeight + listView.bottomMargin - listView.height);
        listView.contentY = Math.max(minY, Math.min(maxY, minY + Math.max(0, offsetY)));
    }

    function scrollToIndex(idx: int): void {
        if (!root.fileModel || idx < 0 || idx >= root.fileModel.count)
            return;
        listView.positionViewAtIndex(idx, ListView.Contain);
        const minY = listView.originY - listView.topMargin;
        root.fileModel.savedScrollY = Math.max(0, listView.contentY - minY);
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
        const step = root.rowHeight + root.rowGap;
        const itemTop = listView.originY + idx * step;
        const itemBottom = itemTop + root.rowHeight;
        const curY = listSmoothWheel.smoothing ? listSmoothWheel.targetY : listView.contentY;
        const topEdge = curY + listView.topMargin;
        const bottomEdge = curY + listView.height - Tokens.padding.small;
        if (itemTop < topEdge) {
            listSmoothWheel.targetY = listSmoothWheel.clampY(itemTop - listView.topMargin);
            listSmoothWheel.smoothing = true;
        } else if (itemBottom > bottomEdge) {
            listSmoothWheel.targetY = listSmoothWheel.clampY(itemBottom - listView.height + Tokens.padding.small);
            listSmoothWheel.smoothing = true;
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
        if (listView.contentHeight <= 0 && m.count > 0)
            Qt.callLater(applyNow);
    }

    onFileModelChanged: {
        if (root.fileModel && !root.fileModel.loading) {
            root._hdrSortField = root.fileModel.sortField;
            root._hdrSortOrder = root.fileModel.sortOrder;
            root._hdrIsTrash = root.fileModel.isTrash;
        }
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
                const minY = listView.originY - listView.topMargin;
                root.fileModel.savedScrollY = Math.max(0, listView.contentY - minY);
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
        const lpt = listView.mapFromItem(null, wx, wy);
        if (lpt.x < 0 || lpt.y < 0 || lpt.x > listView.width || lpt.y > listView.height)
            return null;
        const cpt = listView.contentItem.mapFromItem(null, wx, wy);
        const idx = listView.indexAt(cpt.x, cpt.y);
        if (idx < 0)
            return null;
        const entry = root.fileModel.get(idx);
        if (entry && entry.isDir)
            return { path: entry.path, label: entry.name };
        return null;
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
        const minY = listView.originY - listView.topMargin;
        const maxY = Math.max(minY, listView.originY + listView.contentHeight + listView.bottomMargin - listView.height);
        if (maxY <= minY)
            return false;
        const next = Math.max(minY, Math.min(maxY, listView.contentY + dy));
        if (Math.abs(next - listView.contentY) < 0.5)
            return false;
        listView.contentY = next;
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

    function toggleSort(field: int): void {
        if (fileModel.sortField === field) {
            fileModel.sortOrder = (fileModel.sortOrder === FileModel.Ascending) ? FileModel.Descending : FileModel.Ascending;
        } else {
            fileModel.sortField = field;
            fileModel.sortOrder = FileModel.Ascending;
        }
    }

    function updateRubberSelection(): void {
        const endC = listView.contentItem.mapFromItem(listArea, root.rubberEndX, root.rubberEndY);
        const minX = Math.min(root.rubberStartCX, endC.x);
        const maxX = Math.max(root.rubberStartCX, endC.x);
        const minY = Math.min(root.rubberStartCY, endC.y);
        const maxY = Math.max(root.rubberStartCY, endC.y);

        const combined = root.rubberBaseIndices ? root.rubberBaseIndices.slice() : [];
        const seen = {};
        for (let b = 0; b < combined.length; ++b)
            seen[combined[b]] = true;

        if (maxX >= 0 && minX <= listView.width && root.fileModel.count > 0) {
            const stride = root.rowHeight + root.rowGap;
            const oy = listView.originY;
            const firstIdx = Math.max(0, Math.floor((minY - oy) / stride));
            const lastIdx = Math.min(root.fileModel.count - 1, Math.floor((maxY - oy) / stride));
            for (let i = firstIdx; i <= lastIdx; ++i) {
                if (root.dirPickerOnly) {
                    const e = root.fileModel.get(i);
                    if (!e || !e.isDir)
                        continue;
                }
                const ry = oy + i * stride;
                if (ry <= maxY && ry + root.rowHeight >= minY) {
                    if (!seen[i]) {
                        seen[i] = true;
                        combined.push(i);
                    }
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
                else if (root.rubberEndY > listArea.height - 28)
                    dy = Math.max(4, (root.rubberEndY - (listArea.height - 28)) * 0.45);
                if (dy !== 0 && root.scrollBy(dy))
                    root.updateRubberSelection();
            } else if (root.dragController && root.dragController.anyActive && root.dragController.hasPointerPos) {
                const pt = listView.mapFromItem(null, root.dragController.winX, root.dragController.winY);
                if (pt.x >= -Tokens.dp(12) && pt.x <= listView.width + Tokens.dp(12)) {
                    const edgeZone = Tokens.dp(52);
                    const topOut = Tokens.dp(40);
                    const botOut = Tokens.dp(40);
                    let dy = 0;
                    if (pt.y >= -topOut && pt.y < edgeZone) {
                        const t = Math.max(0, Math.min(1, (edgeZone - pt.y) / (edgeZone + topOut * 0.5)));
                        dy = -(3.0 + t * t * 18.0);
                    } else if (pt.y > listView.height - edgeZone && pt.y <= listView.height + botOut) {
                        const t = Math.max(0, Math.min(1, (pt.y - (listView.height - edgeZone)) / (edgeZone + botOut * 0.5)));
                        dy = 3.0 + t * t * 18.0;
                    }
                    if (dy !== 0 && root.scrollBy(dy))
                        root.dragController.updateHover(root.dragController.winX, root.dragController.winY);
                }
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 2

        // Clean borderless column headers without capsule backdrop
        StyledRect {
            visible: AppController.showListColumnHeader
            Layout.fillWidth: true
            Layout.leftMargin: Tokens.padding.medium
            Layout.rightMargin: Tokens.padding.medium
            implicitHeight: Tokens.dp(28)
            radius: 0
            color: "transparent"

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 14
                spacing: 8

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    HeaderBtn {
                        anchors.left: parent.left
                        anchors.leftMargin: -8
                        anchors.verticalCenter: parent.verticalCenter
                        maxWidth: parent.width
                        label: Tr.empty + Tr.tr("col_name")
                        active: root._hdrSortField === FileModel.Name
                        ascending: root._hdrSortOrder === FileModel.Ascending
                        onClicked: root.toggleSort(FileModel.Name)
                    }
                }

                Repeater {
                    model: root.visibleCols

                    Item {
                        id: hdrColWrap

                        required property int index
                        required property var modelData
                        readonly property int align: root.colAlignment(index, root.visibleCols.length)
                        readonly property int field: root.colSortField(String(modelData.id || ""))
                        readonly property string colLabel: {
                            if (modelData.id === "modified" && root._hdrIsTrash)
                                return Tr.empty + Tr.tr("col_deleted");
                            return String(modelData.label || "");
                        }

                        Layout.preferredWidth: root.metaColWidth
                        Layout.fillHeight: true

                        HeaderBtn {
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: hdrColWrap.align === Text.AlignLeft ? parent.left : undefined
                            anchors.leftMargin: hdrColWrap.align === Text.AlignLeft ? -8 : 0
                            anchors.horizontalCenter: hdrColWrap.align === Text.AlignHCenter ? parent.horizontalCenter : undefined
                            anchors.right: hdrColWrap.align === Text.AlignRight ? parent.right : undefined
                            anchors.rightMargin: hdrColWrap.align === Text.AlignRight ? -8 : 0
                            maxWidth: parent.width + 16
                            label: hdrColWrap.colLabel
                            active: root._hdrSortField === hdrColWrap.field
                            ascending: root._hdrSortOrder === FileModel.Ascending
                            onClicked: root.toggleSort(hdrColWrap.field)
                        }
                    }
                }
            }
        }

        // Connected M3E Card List
        Item {
            id: listArea

            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            // Empty space rubber-band & context menu (sibling behind listView so interactive:false passes empty-space events here cleanly)
            MouseArea {
                id: bgListMouse

                anchors.fill: parent
                preventStealing: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton

                onPressed: mouse => {
                    listView.forceActiveFocus();
                    root._lastClickMs = 0;
                    root._lastClickIdx = -1;
                    if (mouse.button === Qt.RightButton) {
                        const pt = bgListMouse.mapToItem(null, mouse.x, mouse.y);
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
                    const cpt = listView.contentItem.mapFromItem(listArea, mouse.x, mouse.y);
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
                    const startPt = listArea.mapFromItem(listView.contentItem, root.rubberStartCX, root.rubberStartCY);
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

            VerticalFadeListView {
                id: listView

                anchors.fill: parent
                anchors.leftMargin: Tokens.padding.medium
                anchors.rightMargin: Tokens.padding.medium
                topMargin: 2
                bottomMargin: Tokens.padding.extraExtraLarge
                spacing: root.rowGap
                clip: true
                focus: true
                interactive: false
                boundsBehavior: Flickable.StopAtBounds
                cacheBuffer: AppController.performanceProfile === "low_memory" ? 160 : 360

                model: root.fileModel

                Timer {
                    id: listSaveScrollTimer
                    interval: 120
                    repeat: false
                    onTriggered: {
                        if (!root.restoringScroll && root.fileModel && root.fileModel === root.lastSavedModel
                                && root.fileModel.hasLoadedOnce && !root.fileModel.loading) {
                            const minY = listView.originY - listView.topMargin;
                            root.fileModel.savedScrollY = Math.max(0, listView.contentY - minY);
                        }
                    }
                }

                onContentYChanged: {
                    if (!root.restoringScroll && root.fileModel && root.fileModel === root.lastSavedModel
                            && root.fileModel.hasLoadedOnce && !root.fileModel.loading) {
                        listSaveScrollTimer.restart();
                    }
                    if (root.visible && root.dragController && root.dragController.anyActive && root.dragController.hasPointerPos)
                        root.dragController.updateHover(root.dragController.winX, root.dragController.winY);
                }

                SmoothWheelHandler {
                    id: listSmoothWheel
                    flickable: listView
                    onControlWheel: (angleY, pixelY) => root.handleScaleWheel(angleY, pixelY)
                }

                add: Transition {
                    NumberAnimation {
                        property: "opacity"
                        from: 0
                        to: 1
                        duration: Tokens.animationsEnabled ? 160 : 0
                        easing.type: Easing.OutCubic
                    }
                }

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
                Keys.onUpPressed: event => {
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
                Keys.onDownPressed: event => {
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
                Keys.onLeftPressed: event => {
                    if (event.modifiers !== Qt.NoModifier || root.renamingPath.length > 0)
                        return;
                    event.accepted = true;
                    if (event.isAutoRepeat)
                        return;
                    if (root.treeActive && root.fileModel && root.fileModel.count > 0) {
                        const paths = root.fileModel.selectedPaths();
                        if (paths.length === 1) {
                            const idx = root.fileModel.indexOfPath(paths[0]);
                            if (idx >= 0) {
                                const entry = root.fileModel.get(idx);
                                if (entry && entry.isDir && entry.isExpanded) {
                                    root.fileModel.collapseFolder(idx);
                                    return;
                                }
                                if (entry && entry.treeDepth > 0) {
                                    for (let p = idx - 1; p >= 0; --p) {
                                        const pe = root.fileModel.get(p);
                                        if (pe && pe.treeDepth < entry.treeDepth) {
                                            root.selectAndScrollSmooth(p);
                                            return;
                                        }
                                    }
                                }
                            }
                        }
                    }
                    root.goUpRequested();
                }
                Keys.onRightPressed: event => {
                    if (!root.fileModel || root.fileModel.count <= 0 || root.renamingPath.length > 0)
                        return;
                    if (event.modifiers !== Qt.NoModifier)
                        return;
                    if (event.isAutoRepeat) {
                        event.accepted = true;
                        return;
                    }
                    const paths = root.fileModel.selectedPaths();
                    if (paths.length === 1) {
                        const idx = root.fileModel.indexOfPath(paths[0]);
                        if (idx >= 0) {
                            const entry = root.fileModel.get(idx);
                            if (entry && entry.isDir) {
                                event.accepted = true;
                                if (root.treeActive) {
                                    if (!entry.isExpanded)
                                        root.fileModel.expandFolder(idx);
                                    else if (idx + 1 < root.fileModel.count) {
                                        const nextEntry = root.fileModel.get(idx + 1);
                                        if (nextEntry && nextEntry.treeDepth > entry.treeDepth)
                                            root.selectAndScrollSmooth(idx + 1);
                                    }
                                } else {
                                    root.itemActivated(idx, entry);
                                }
                            }
                        }
                    }
                }
                Keys.onPressed: event => root.handleTypeAheadKey(event)

                delegate: Item {
                    id: rowHost

                    required property int index
                    required property string name
                    required property string displayName
                    required property string baseName
                    required property string extension
                    required property string path
                    required property double size
                    required property var modified
                    required property string formattedSize
                    required property string formattedDate
                    required property string mimeType
                    required property string mimeDescription
                    required property string iconName
                    required property bool isDir
                    required property bool isSymlink
                    required property bool isHidden
                    required property bool isThumbnailable
                    required property bool isPartialDownload
                    required property bool isDownloadingActively
                    required property bool selected
                    required property int treeDepth
                    required property bool isExpanded
                    required property bool hasChildren
                    required property bool isGroupFirst
                    required property bool isGroupLast
                    required property bool selectedPrev
                    required property bool selectedNext

                    ListView.delayRemove: rowState.pressMode === "rubber"
                    width: listView.width
                    height: root.rowHeight

                    readonly property real indentX: root.treeActive ? (Math.max(0, treeDepth) * root.indentPerLevel) : 0
                    readonly property alias thumbVisualItem: listIconBox

                    StyledRect {
                        id: rowCard

                        readonly property int index: rowHost.index
                        readonly property string name: rowHost.name
                        readonly property string displayName: rowHost.displayName
                        readonly property string baseName: rowHost.baseName
                        readonly property string extension: rowHost.extension
                        readonly property string path: rowHost.path
                        readonly property double size: rowHost.size
                        readonly property var modified: rowHost.modified
                        readonly property string formattedSize: rowHost.formattedSize
                        readonly property string formattedDate: rowHost.formattedDate
                        readonly property string mimeType: rowHost.mimeType
                        readonly property string mimeDescription: rowHost.mimeDescription
                        readonly property string iconName: rowHost.iconName
                        readonly property bool isDir: rowHost.isDir
                        readonly property bool isSymlink: rowHost.isSymlink
                        readonly property bool isHidden: rowHost.isHidden
                        readonly property bool isThumbnailable: rowHost.isThumbnailable
                        readonly property bool isPartialDownload: rowHost.isPartialDownload
                        readonly property bool isDownloadingActively: rowHost.isDownloadingActively
                        readonly property bool selected: rowHost.selected
                        readonly property int treeDepth: rowHost.treeDepth
                        readonly property bool isExpanded: rowHost.isExpanded
                        readonly property bool hasChildren: rowHost.hasChildren
                        readonly property bool isGroupFirst: rowHost.isGroupFirst
                        readonly property bool isGroupLast: rowHost.isGroupLast
                        readonly property bool selectedPrev: rowHost.selectedPrev
                        readonly property bool selectedNext: rowHost.selectedNext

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
                        readonly property bool isFirst: index === 0
                        readonly property bool isLast: index === listView.count - 1
                        readonly property bool isDirPickerDisabled: root.dirPickerOnly && !isDir
                        readonly property bool isCut: AppController.hasClipboardFiles && AppController.isPathCut(path)
                        readonly property bool isRenaming: root.renamingPath === path
                        readonly property bool isContextTarget: index >= 0 && root.contextTargetIndex === index
                        readonly property bool isBeingDragged: root.dragController !== null && root.dragController.anyActive
                            && root.dragController.effectivePaths.includes(path)
                        readonly property bool isDropTarget: isDir && !root.fileModel.isTrash && !root.fileModel.isArchive && !root.fileModel.isRecent
                            && root.dragController !== null && root.dragController.anyActive
                            && root.dragController.hoveredTargetZone === "folder"
                            && root.dragController.hoveredTargetPath === path
                        readonly property alias thumbVisualItem: listIconBox

                        x: rowHost.indentX
                        width: Math.max(Tokens.dp(120), rowHost.width - rowHost.indentX)
                        height: rowHost.height
                        opacity: (isCut || isBeingDragged) ? 0.45 : 1.0
                        scale: rowState.pressMode === "dragReady" ? 0.985 : 1.0

                        Behavior on x {
                            NumberAnimation {
                                duration: Tokens.animationsEnabled ? 180 : 0
                                easing.type: Easing.OutCubic
                            }
                        }

                    Behavior on scale {
                        Anim {
                            type: Anim.FastSpatial
                        }
                    }

                    color: {
                        if (isDropTarget)
                            return Colours.palette.m3primaryContainer;
                        if (selected)
                            return Colours.palette.m3secondaryContainer;
                        return AppController.showItemBackground ? Colours.ui.fileItemBg : "transparent";
                    }
                    border.width: (isDropTarget || isContextTarget) ? 1.5 : 0
                    border.color: isDropTarget
                        ? Colours.palette.m3primary
                        : Qt.alpha(Colours.palette.m3primary, 0.7)

                    topLeftRadius: rowState.pressed ? Tokens.rounding.medium : selected ? (selectedPrev ? Tokens.rounding.extraSmall : Tokens.rounding.large) : isGroupFirst ? Tokens.rounding.large : Tokens.rounding.extraSmall
                    topRightRadius: rowState.pressed ? Tokens.rounding.medium : selected ? (selectedPrev ? Tokens.rounding.extraSmall : Tokens.rounding.large) : isGroupFirst ? Tokens.rounding.large : Tokens.rounding.extraSmall
                    bottomLeftRadius: rowState.pressed ? Tokens.rounding.medium : selected ? (selectedNext ? Tokens.rounding.extraSmall : Tokens.rounding.large) : isGroupLast ? Tokens.rounding.large : Tokens.rounding.extraSmall
                    bottomRightRadius: rowState.pressed ? Tokens.rounding.medium : selected ? (selectedNext ? Tokens.rounding.extraSmall : Tokens.rounding.large) : isGroupLast ? Tokens.rounding.large : Tokens.rounding.extraSmall

                    RadiusBehavior on topLeftRadius {}
                    RadiusBehavior on topRightRadius {}
                    RadiusBehavior on bottomLeftRadius {}
                    RadiusBehavior on bottomRightRadius {}

                    StateLayer {
                        id: rowState

                        anchors.fill: parent
                        topLeftRadius: parent.topLeftRadius
                        topRightRadius: parent.topRightRadius
                        bottomLeftRadius: parent.bottomLeftRadius
                        bottomRightRadius: parent.bottomRightRadius

                        acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                        preventStealing: true
                        showHoverBackground: !rowCard.isDirPickerDisabled
                        color: rowCard.selected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface
                        cursorShape: (AppController.singleClickOpen && !rowCard.isDirPickerDisabled) ? Qt.PointingHandCursor : Qt.ArrowCursor

                        property real dragStartX: 0
                        property real dragStartY: 0
                        property int pressModifiers: 0
                        property string pressMode: "idle" // "idle" | "unselectedPending" | "dragReady" | "rubber"
                        property bool suppressClick: false

                        Timer {
                            id: rowDragHoldTimer

                            interval: 220
                            repeat: false
                            onTriggered: {
                                if (rowState.pressMode === "unselectedPending" && (rowState.pressModifiers & Qt.ControlModifier) === 0)
                                    rowState.pressMode = "dragReady";
                            }
                        }

                        onPressed: mouse => {
                            listView.forceActiveFocus();
                            rowDragHoldTimer.stop();
                            if (rowCard.isDirPickerDisabled) {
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
                                const pt = rowState.mapToItem(null, mouse.x, mouse.y);
                                root.contextMenuRequested(pt.x, pt.y, rowCard.index);
                                return;
                            }
                            if (mouse.button === Qt.LeftButton) {
                                if ((mouse.modifiers & Qt.ControlModifier) !== 0) {
                                    pressMode = "unselectedPending";
                                } else if (rowCard.selected) {
                                    pressMode = "dragReady";
                                } else {
                                    pressMode = "unselectedPending";
                                    rowDragHoldTimer.start();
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
                                rowDragHoldTimer.stop();
                                suppressClick = true;
                                pressMode = "rubber";
                                if ((pressModifiers & Qt.ControlModifier) !== 0) {
                                    root.rubberBaseIndices = root.snapshotSelectedIndices();
                                } else {
                                    root.rubberBaseIndices = [];
                                    root.fileModel.clearSelection();
                                }
                                const cpt = listView.contentItem.mapFromItem(rowState, dragStartX, dragStartY);
                                const apt = rowState.mapToItem(listArea, mouse.x, mouse.y);
                                root.rubberStartCX = cpt.x;
                                root.rubberStartCY = cpt.y;
                                root.rubberEndX = apt.x;
                                root.rubberEndY = apt.y;
                                root.draggingSelection = true;
                                root.updateRubberSelection();
                                return;
                            }
                            if (pressMode === "rubber") {
                                const apt = rowState.mapToItem(listArea, mouse.x, mouse.y);
                                root.rubberEndX = apt.x;
                                root.rubberEndY = apt.y;
                                root.updateRubberSelection();
                                return;
                            }
                            if (pressMode === "dragReady" && dist > 8 && !root.fileModel.isTrash && root.dragController) {
                                suppressClick = true;
                                pressMode = "idle";
                                root._lastClickMs = 0;
                                root._lastClickIdx = -1;
                                if (!rowCard.selected) {
                                    if ((pressModifiers & Qt.ControlModifier) !== 0)
                                        root.fileModel.selectItem(rowCard.index, false, true);
                                    else
                                        root.fileModel.selectOnly(rowCard.index);
                                }
                                const dragPaths = root.fileModel.selectedPaths();
                                const wpt = rowState.mapToItem(null, mouse.x, mouse.y);
                                root.dragController.startNativeDrag(dragPaths, wpt.x, wpt.y);
                            }
                        }

                        onReleased: {
                            rowDragHoldTimer.stop();
                            if (pressMode === "rubber")
                                root.draggingSelection = false;
                            pressMode = "idle";
                        }
                        onCanceled: {
                            rowDragHoldTimer.stop();
                            if (pressMode === "rubber")
                                root.draggingSelection = false;
                            pressMode = "idle";
                        }

                        onClicked: mouse => {
                            rowDragHoldTimer.stop();
                            const wasSuppressed = suppressClick;
                            suppressClick = false;
                            if (rowCard.isDirPickerDisabled)
                                return;
                            if (!wasSuppressed && mouse.button === Qt.LeftButton) {
                                const ctrl = (mouse.modifiers & Qt.ControlModifier) !== 0;
                                const shift = (mouse.modifiers & Qt.ShiftModifier) !== 0;
                                if (AppController.singleClickOpen && !ctrl && !shift && !root.dirPickerOnly) {
                                    root._lastClickMs = 0;
                                    root._lastClickIdx = -1;
                                    root.fileModel.selectOnly(rowCard.index);
                                    root.itemActivated(rowCard.index, root.fileModel.get(rowCard.index));
                                } else {
                                    const nowMs = Date.now();
                                    const wpt = rowState.mapToItem(null, mouse.x, mouse.y);
                                    const isDouble = !ctrl && !shift
                                            && root._lastClickIdx === rowCard.index
                                            && (nowMs - root._lastClickMs) <= 360
                                            && Math.hypot(wpt.x - root._lastClickX, wpt.y - root._lastClickY) <= 10;
                                    if (isDouble) {
                                        root._lastClickMs = 0;
                                        root._lastClickIdx = -1;
                                        root.itemActivated(rowCard.index, root.fileModel.get(rowCard.index));
                                    } else {
                                        root._lastClickMs = nowMs;
                                        root._lastClickIdx = rowCard.index;
                                        root._lastClickX = wpt.x;
                                        root._lastClickY = wpt.y;
                                        root.fileModel.selectItem(rowCard.index, ctrl, shift);
                                    }
                                }
                            } else if (mouse.button === Qt.MiddleButton) {
                                root.itemMiddleClicked(rowCard.index, root.fileModel.get(rowCard.index));
                            }
                        }
                    }

                    Item {
                        id: rowDragAnchor
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 14
                        spacing: 8
                        opacity: rowCard.isDirPickerDisabled ? 0.52 : 1.0

                        Item {
                            id: listIconBox

                            readonly property bool isIconThumb: {
                                if (rowCard.isDir)
                                    return false;
                                const low = rowCard.name.toLowerCase();
                                return low.endsWith(".exe") || low.endsWith(".dll") || low.endsWith(".scr") || low.endsWith(".ocx")
                                    || low.endsWith(".desktop") || low.endsWith(".apk") || low.endsWith(".ico")
                                    || low.endsWith(".icns") || low.endsWith(".cur") || low.endsWith(".svg") || low.endsWith(".svgz");
                            }
                            readonly property bool allowThumb: AppController.showThumbnails && rowCard.isThumbnailable && rowCard.size > 0 && !rowCard.isPartialDownload
                            readonly property bool thumbReady: allowThumb && rowThumb.status === Image.Ready
                            readonly property bool showDownloadSpinner: rowCard.isPartialDownload && rowCard.isDownloadingActively

                            Layout.preferredWidth: root.iconBoxSize
                            Layout.preferredHeight: root.iconBoxSize
                            opacity: rowCard.isHidden ? 0.52 : 1.0

                            Image {
                                id: rowIconImg

                                readonly property bool shouldShow: !rowCard.isPartialDownload && (!listIconBox.allowThumb || rowThumb.status === Image.Error) && status === Image.Ready

                                anchors.centerIn: parent
                                width: Math.round(26 * Tokens.uiScale * root.contentScale)
                                height: Math.round(26 * Tokens.uiScale * root.contentScale)
                                asynchronous: true
                                cache: false
                                smooth: true
                                mipmap: true
                                fillMode: Image.PreserveAspectFit
                                sourceSize.width: 64
                                sourceSize.height: 64
                                opacity: shouldShow ? 1 : 0
                                visible: opacity > 0

                                Behavior on opacity {
                                    Anim {
                                        type: Anim.FastEffects
                                    }
                                }

                                source: (!listIconBox.allowThumb || rowThumb.status === Image.Error) && !rowCard.isPartialDownload
                                    ? ("image://nest-icon/" + encodeURIComponent(rowCard.iconName)
                                        + "?v=" + AppController.iconThemeRevision
                                        + (AppController.isNestIconThemeActive
                                            ? ((rowCard.isDir ? ("&a=" + encodeURIComponent(Colours.palette.m3primary.toString())) : "")
                                                + (Colours.light ? "&l=1" : ""))
                                            : ""))
                                    : ""
                            }

                            // Lazy partial download visual (zero LoadingIndicator/FrameAnimation overhead on normal files)
                            Loader {
                                anchors.fill: parent
                                active: rowCard.isPartialDownload
                                asynchronous: false
                                sourceComponent: Item {
                                    anchors.fill: parent

                                    Image {
                                        anchors.centerIn: parent
                                        width: Math.round(26 * Tokens.uiScale * root.contentScale)
                                        height: Math.round(26 * Tokens.uiScale * root.contentScale)
                                        asynchronous: true
                                        cache: false
                                        smooth: true
                                        fillMode: Image.PreserveAspectFit
                                        sourceSize.width: 48
                                        sourceSize.height: 48
                                        source: "image://nest-icon/application-x-partial-download?v=" + AppController.iconThemeRevision
                                            + (AppController.isNestIconThemeActive && Colours.light ? "&l=1" : "")
                                        opacity: !listIconBox.showDownloadSpinner ? 1 : 0
                                        scale: !listIconBox.showDownloadSpinner ? 1 : 0.85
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
                                        implicitSize: Math.round(22 * Tokens.uiScale * root.contentScale)
                                        animated: listIconBox.showDownloadSpinner
                                        opacity: listIconBox.showDownloadSpinner ? 1 : 0
                                        scale: listIconBox.showDownloadSpinner ? 1 : 0.85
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
                                readonly property bool shouldShow: !rowCard.isPartialDownload && (!listIconBox.allowThumb || rowThumb.status === Image.Error) && rowIconImg.status !== Image.Ready

                                anchors.centerIn: parent
                                opacity: shouldShow ? 1 : 0
                                visible: opacity > 0
                                text: rowCard.isDir ? "folder" : "note"
                                fill: 1
                                fontStyle: Tokens.font.icon.medium
                                color: rowCard.isDir ? Colours.palette.m3primary : Colours.palette.m3onSurfaceVariant

                                Behavior on opacity {
                                    Anim {
                                        type: Anim.FastEffects
                                    }
                                }
                            }

                            // Zero-FBO thumbnail (pre-rounded in C++ ThumbnailProvider; .exe stays unclipped PreserveAspectFit)
                            Item {
                                id: rowThumbClip

                                anchors.fill: parent
                                opacity: listIconBox.thumbReady ? 1 : 0
                                visible: opacity > 0

                                Behavior on opacity {
                                    Anim {
                                        type: Anim.FastEffects
                                    }
                                }

                                Image {
                                    id: rowThumb

                                    anchors.fill: parent
                                    asynchronous: true
                                    cache: false
                                    smooth: true
                                    mipmap: true
                                    fillMode: listIconBox.isIconThumb ? Image.PreserveAspectFit : Image.PreserveAspectCrop
                                    sourceSize.width: 96
                                    sourceSize.height: 96
                                    source: listIconBox.allowThumb
                                        ? ("image://nest-thumb/" + encodeURIComponent(rowCard.path)
                                           + "?s=" + rowCard.size
                                           + "&m=" + (rowCard.modified ? rowCard.modified.getTime() : 0)
                                           + "&r=1")
                                        : ""
                                }

                                StyledRect {
                                    anchors.centerIn: parent
                                    width: Math.round(16 * Tokens.uiScale * Math.max(0.85, root.contentScale))
                                    height: Math.round(16 * Tokens.uiScale * Math.max(0.85, root.contentScale))
                                    radius: Tokens.rounding.full
                                    visible: AppController.showMediaBadges && (rowCard.isVideo || rowCard.isAudio) && listIconBox.thumbReady
                                    color: Qt.alpha("#000000", 0.58)

                                    MaterialIcon {
                                        anchors.centerIn: parent
                                        text: rowCard.isVideo ? "play_arrow" : "music_note"
                                        fill: 1
                                        fontStyle: Tokens.font.icon.size(11 * Tokens.uiScale).build()
                                        color: "#ffffff"
                                    }
                                }
                            }
                        }

                        Item {
                            id: nameBox

                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            Row {
                                readonly property string baseText: rowCard.extension.length > 0 ? rowCard.baseName : rowCard.displayName
                                readonly property string fullText: baseText + rowCard.extension
                                readonly property int matchStart: root.typeAheadQuery.length > 0
                                    ? fullText.toLowerCase().indexOf(root.typeAheadQuery.toLowerCase()) : -1
                                readonly property int matchEnd: matchStart >= 0 ? (matchStart + root.typeAheadQuery.length) : -1
                                readonly property color hlCol: Colours.ui.searchHighlight

                                visible: !rowCard.isRenaming
                                anchors.left: parent.left
                                anchors.verticalCenter: parent.verticalCenter
                                width: Math.min(implicitWidth, nameBox.width)
                                spacing: 0

                                StyledText {
                                    readonly property bool hasMatch: parent.matchStart >= 0 && parent.matchStart < parent.baseText.length

                                    anchors.verticalCenter: parent.verticalCenter
                                    width: Math.min(implicitWidth, Math.max(0, nameBox.width
                                        - (extLbl.visible ? extLbl.implicitWidth : 0)
                                        - (symIcon.visible ? (symIcon.implicitWidth + 4) : 0)
                                        - (treeChevronBtn.visible ? (treeChevronBtn.width + Tokens.dp(4)) : 0)))
                                    textFormat: hasMatch ? Text.StyledText : Text.PlainText
                                    text: hasMatch
                                        ? root.highlightSliceHtml(parent.baseText, 0, parent.matchStart, parent.matchEnd, String(parent.hlCol))
                                        : parent.baseText
                                    font: Tokens.font.body.small
                                    color: rowCard.selected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface
                                    elide: Text.ElideRight
                                }

                                StyledText {
                                    id: extLbl

                                    readonly property bool hasMatch: parent.matchStart >= 0 && parent.matchEnd > parent.baseText.length

                                    anchors.verticalCenter: parent.verticalCenter
                                    visible: rowCard.extension.length > 0
                                    textFormat: hasMatch ? Text.StyledText : Text.PlainText
                                    text: hasMatch
                                        ? root.highlightSliceHtml(rowCard.extension, parent.baseText.length, parent.matchStart, parent.matchEnd, String(parent.hlCol))
                                        : rowCard.extension
                                    font: Tokens.font.body.small
                                    color: Qt.alpha(rowCard.selected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface, 0.58)
                                }

                                Item {
                                    width: 4
                                    height: 1
                                    visible: symIcon.visible
                                }

                                MaterialIcon {
                                    id: symIcon

                                    anchors.verticalCenter: parent.verticalCenter
                                    visible: rowCard.isSymlink && !(rowCard.isDir && AppController.isNestIconThemeActive)
                                    text: "link"
                                    fontStyle: Tokens.font.icon.small
                                    color: Colours.palette.m3primary
                                }

                                Item {
                                    width: Tokens.dp(4)
                                    height: 1
                                    visible: treeChevronBtn.visible
                                }

                                StyledRect {
                                    id: treeChevronBtn

                                    readonly property bool shown: rowCard.isExpanded || rowState.containsMouse || treeBtnState.containsMouse

                                    anchors.verticalCenter: parent.verticalCenter
                                    visible: root.treeActive && rowCard.isDir && rowCard.hasChildren && !rowCard.isRenaming
                                    width: Tokens.dp(24)
                                    height: Tokens.dp(24)
                                    radius: Tokens.rounding.full
                                    color: rowCard.isExpanded
                                        ? Qt.alpha(Colours.ui.treeExpandedAccent, rowCard.selected ? 0.16 : 0.12)
                                        : "transparent"
                                    opacity: shown ? 1 : 0
                                    enabled: shown

                                    Behavior on opacity {
                                        NumberAnimation {
                                            duration: Tokens.animationsEnabled ? 150 : 0
                                            easing.type: Easing.OutCubic
                                        }
                                    }

                                    StateLayer {
                                        id: treeBtnState

                                        radius: parent.radius
                                        acceptedButtons: Qt.LeftButton
                                        hoverEnabled: true
                                        color: rowCard.isExpanded ? Colours.ui.treeExpandedAccent : (rowCard.selected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface)
                                        onPressed: mouse => {
                                            mouse.accepted = true;
                                            press(mouse.x, mouse.y);
                                        }
                                        onClicked: mouse => {
                                            mouse.accepted = true;
                                            root.fileModel.toggleExpanded(rowCard.index);
                                        }
                                    }

                                    MaterialIcon {
                                        anchors.centerIn: parent
                                        text: "chevron_right"
                                        fontStyle: Tokens.font.icon.small
                                        color: rowCard.isExpanded ? Colours.ui.treeExpandedAccent : (rowCard.selected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurfaceVariant)
                                        rotation: rowCard.isExpanded ? 90 : 0

                                        Behavior on rotation {
                                            NumberAnimation {
                                                duration: Tokens.animationsEnabled ? 180 : 0
                                                easing.type: Easing.OutCubic
                                            }
                                        }
                                    }
                                }
                            }

                            Loader {
                                active: rowCard.isRenaming
                                anchors.fill: parent
                                anchors.topMargin: 4
                                anchors.bottomMargin: 4
                                sourceComponent: StyledTextField {
                                    text: rowCard.name
                                    font: Tokens.font.body.small
                                    Component.onCompleted: {
                                        forceActiveFocus();
                                        const dot = text.lastIndexOf(".");
                                        if (!rowCard.isDir && dot > 0)
                                            select(0, dot);
                                        else
                                            selectAll();
                                    }
                                    onAccepted: root.renameCommitted(rowCard.path, text)
                                    Keys.onEscapePressed: root.renameCancelled()
                                    onActiveFocusChanged: {
                                        if (!activeFocus && rowCard.isRenaming)
                                            root.renameCancelled();
                                    }
                                }
                            }
                        }

                        Repeater {
                            model: root.visibleCols

                            StyledText {
                                required property int index
                                required property var modelData
                                readonly property string colId: String(modelData.id || "")

                                Layout.preferredWidth: root.metaColWidth
                                leftPadding: 0
                                rightPadding: 0
                                horizontalAlignment: root.colAlignment(index, root.visibleCols.length)
                                text: {
                                    if (colId === "size")
                                        return rowCard.formattedSize;
                                    if (colId === "type")
                                        return rowCard.mimeDescription;
                                    return rowCard.formattedDate;
                                }
                                font: colId === "size" ? Tokens.font.mono.small : Tokens.font.label.small
                                color: rowCard.selected
                                    ? Colours.palette.m3onSecondaryContainer
                                    : (colId === "size" ? Colours.palette.m3onSurfaceVariant : Colours.palette.m3outline)
                                elide: Text.ElideRight
                            }
                        }
                    }
                }
            }
        }

            StyledScrollBar {
                flickable: listView
                standalone: true
                orientation: Qt.Vertical
                anchors.left: listView.right
                anchors.leftMargin: 2
                anchors.top: listView.top
                anchors.topMargin: listView.topMargin
                anchors.bottom: listView.bottom
                anchors.bottomMargin: Tokens.padding.small
            }

            // Marquee Rubber-band Selection Box
            StyledRect {
                readonly property point startPt: {
                    const _y = listView.contentY;
                    return listArea.mapFromItem(listView.contentItem, root.rubberStartCX, root.rubberStartCY);
                }
                readonly property real clampedEndX: Math.max(0, Math.min(listArea.width, root.rubberEndX))
                readonly property real clampedEndY: Math.max(0, Math.min(listArea.height, root.rubberEndY))
                readonly property real clampedStartX: Math.max(0, Math.min(listArea.width, startPt.x))
                readonly property real clampedStartY: Math.max(0, Math.min(listArea.height, startPt.y))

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
    }

    component RadiusBehavior: Behavior {
        Anim {
            type: Anim.DefaultEffects
        }
    }

    component HeaderBtn: StyledRect {
        id: hdrBtn

        required property string label
        required property bool active
        required property bool ascending
        property real maxWidth: 200

        signal clicked()

        implicitHeight: 28
        implicitWidth: Math.min(maxWidth, hdrRow.implicitWidth + 16)
        radius: Tokens.rounding.full
        color: "transparent"

        StateLayer {
            radius: hdrBtn.radius
            onClicked: hdrBtn.clicked()
        }

        RowLayout {
            id: hdrRow

            anchors.centerIn: parent
            spacing: 4

            StyledText {
                text: hdrBtn.label
                font: Tokens.font.label.medium
                color: hdrBtn.active ? Colours.ui.listSortActive : Colours.palette.m3onSurfaceVariant
                elide: Text.ElideRight
            }

            MaterialIcon {
                visible: hdrBtn.active
                text: hdrBtn.ascending ? "arrow_upward" : "arrow_downward"
                fontStyle: Tokens.font.icon.size(13).build()
                color: Colours.ui.listSortActive
            }
        }
    }
}
