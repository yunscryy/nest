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

    property bool alive: false
    readonly property bool dirPickerOnly: winCfg.pickerMode === "open" && winCfg.pickerDirectory
    property bool restoringScroll: false
    property var lastSavedModel: null
    property bool draggingSelection: false
    property real rubberStartCX: 0
    property real rubberStartCY: 0
    property real rubberEndX: 0
    property real rubberEndY: 0
    property var rubberBaseIndices: []
    property string typeAheadQuery: ""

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
                root.selectAndScrollSmooth(i);
                return;
            }
            if (subMatch < 0 && nameLow.indexOf(q) >= 0)
                subMatch = i;
        }
        if (subMatch >= 0)
            root.selectAndScrollSmooth(subMatch);
    }

    readonly property int rowHeight: Tokens.dp(48)
    readonly property int rowGap: 2
    readonly property int colTypeWidth: AppController.showFileTypeColumn ? Tokens.dp(156) : 0
    readonly property int colSizeWidth: Tokens.dp(96)
    readonly property int colDateWidth: Tokens.dp(132)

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
        root.typeAheadQuery = "";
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
        running: root.draggingSelection || (root.dragController !== null && root.dragController.anyActive)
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
                if (pt.x >= 0 && pt.x <= listView.width) {
                    let dy = 0;
                    if (pt.y >= 0 && pt.y < 32)
                        dy = -Math.max(4, (32 - pt.y) * 0.45);
                    else if (pt.y <= listView.height && pt.y > listView.height - 32)
                        dy = Math.max(4, (pt.y - (listView.height - 32)) * 0.45);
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
            Layout.fillWidth: true
            Layout.leftMargin: Tokens.padding.medium
            Layout.rightMargin: Tokens.padding.medium
            implicitHeight: Tokens.dp(28)
            radius: 0
            color: "transparent"

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 0
                anchors.rightMargin: 4
                spacing: 8

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    HeaderBtn {
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        maxWidth: parent.width
                        label: Tr.empty + Tr.tr("col_name")
                        active: root.fileModel.sortField === FileModel.Name
                        ascending: root.fileModel.sortOrder === FileModel.Ascending
                        onClicked: root.toggleSort(FileModel.Name)
                    }
                }

                Item {
                    visible: AppController.showFileTypeColumn
                    Layout.preferredWidth: root.colTypeWidth
                    Layout.fillHeight: true

                    HeaderBtn {
                        anchors.centerIn: parent
                        maxWidth: parent.width
                        label: Tr.empty + Tr.tr("col_type")
                        active: root.fileModel.sortField === FileModel.Type
                        ascending: root.fileModel.sortOrder === FileModel.Ascending
                        onClicked: root.toggleSort(FileModel.Type)
                    }
                }

                Item {
                    Layout.preferredWidth: root.colSizeWidth
                    Layout.fillHeight: true

                    HeaderBtn {
                        anchors.centerIn: parent
                        maxWidth: parent.width
                        label: Tr.empty + Tr.tr("col_size")
                        active: root.fileModel.sortField === FileModel.Size
                        ascending: root.fileModel.sortOrder === FileModel.Ascending
                        onClicked: root.toggleSort(FileModel.Size)
                    }
                }

                Item {
                    Layout.preferredWidth: root.colDateWidth + 10
                    Layout.fillHeight: true

                    HeaderBtn {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        maxWidth: parent.width
                        label: Tr.empty + Tr.tr("col_modified")
                        active: root.fileModel.sortField === FileModel.Modified
                        ascending: root.fileModel.sortOrder === FileModel.Ascending
                        onClicked: root.toggleSort(FileModel.Modified)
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
                cacheBuffer: 480

                model: root.fileModel

                onContentYChanged: {
                    if (!root.restoringScroll && root.fileModel && root.fileModel === root.lastSavedModel
                            && root.fileModel.hasLoadedOnce && !root.fileModel.loading) {
                        const minY = listView.originY - listView.topMargin;
                        root.fileModel.savedScrollY = Math.max(0, listView.contentY - minY);
                    }
                }

                SmoothWheelHandler {
                    id: listSmoothWheel
                    flickable: listView
                }

                add: Transition {
                    Anim {
                        property: "opacity"
                        from: 0
                        to: 1
                        type: Anim.DefaultEffects
                    }
                }
                remove: Transition {
                    Anim {
                        property: "opacity"
                        to: 0
                        type: Anim.DefaultEffects
                    }
                }
                displaced: Transition {
                    Anim {
                        properties: "y"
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
                    const cur = root.currentNavIndex();
                    const next = cur < 0 ? 0 : Math.min(root.fileModel.count - 1, cur + 1);
                    root.selectAndScrollSmooth(next);
                }
                Keys.onLeftPressed: event => {
                    if (event.modifiers !== Qt.NoModifier || root.renamingPath.length > 0)
                        return;
                    event.accepted = true;
                    root.goUpRequested();
                }
                Keys.onRightPressed: event => {
                    if (!root.fileModel || root.fileModel.count <= 0 || root.renamingPath.length > 0)
                        return;
                    if (event.modifiers !== Qt.NoModifier)
                        return;
                    const paths = root.fileModel.selectedPaths();
                    if (paths.length === 1) {
                        const idx = root.fileModel.indexOfPath(paths[0]);
                        if (idx >= 0) {
                            const entry = root.fileModel.get(idx);
                            if (entry && entry.isDir) {
                                event.accepted = true;
                                root.itemActivated(idx, entry);
                            }
                        }
                    }
                }
                Keys.onPressed: event => root.handleTypeAheadKey(event)

                delegate: StyledRect {
                    id: rowCard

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
                    required property bool selected

                    ListView.delayRemove: rowState.pressMode === "rubber"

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
                    readonly property bool isContextTarget: root.contextTargetIndex === index
                    readonly property bool isBeingDragged: root.dragController !== null && root.dragController.anyActive
                        && root.dragController.effectivePaths.includes(path)
                    readonly property bool isDropTarget: isDir && !root.fileModel.isTrash && !root.fileModel.isArchive && !root.fileModel.isRecent
                        && root.dragController !== null && root.dragController.anyActive
                        && root.dragController.hoveredTargetPath === path
                    readonly property alias thumbVisualItem: listIconBox

                    width: listView.width
                    height: root.rowHeight
                    opacity: (isCut || isBeingDragged) ? 0.45 : 1.0
                    scale: rowState.pressMode === "dragReady" ? 0.985 : 1.0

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
                        return AppController.showItemBackground ? Colours.layer(Colours.palette.m3surfaceContainerHigh, 1) : "transparent";
                    }
                    border.width: (isDropTarget || isContextTarget) ? 1.5 : 0
                    border.color: isDropTarget
                        ? Colours.palette.m3primary
                        : Qt.alpha(Colours.palette.m3primary, 0.7)

                    topLeftRadius: rowState.pressed ? Tokens.rounding.medium : selected ? Tokens.rounding.large : isFirst ? Tokens.rounding.large : Tokens.rounding.extraSmall
                    topRightRadius: rowState.pressed ? Tokens.rounding.medium : selected ? Tokens.rounding.large : isFirst ? Tokens.rounding.large : Tokens.rounding.extraSmall
                    bottomLeftRadius: rowState.pressed ? Tokens.rounding.medium : selected ? Tokens.rounding.large : isLast ? Tokens.rounding.large : Tokens.rounding.extraSmall
                    bottomRightRadius: rowState.pressed ? Tokens.rounding.medium : selected ? Tokens.rounding.large : isLast ? Tokens.rounding.large : Tokens.rounding.extraSmall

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
                        cursorShape: Qt.ArrowCursor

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
                                if (rowState.pressMode === "unselectedPending")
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
                                if (rowCard.selected) {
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
                                if (dist <= 6)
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
                            if (pressMode === "dragReady" && dist > 6 && !root.fileModel.isTrash && root.dragController) {
                                suppressClick = true;
                                pressMode = "idle";
                                if (!rowCard.selected) {
                                    if ((pressModifiers & Qt.ControlModifier) !== 0)
                                        root.fileModel.selectItem(rowCard.index, false, true);
                                    else
                                        root.fileModel.selectOnly(rowCard.index);
                                }
                                const dragPaths = root.fileModel.selectedPaths();
                                root.dragController.startNativeDrag(dragPaths);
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
                                root.fileModel.selectItem(rowCard.index, ctrl, shift);
                            } else if (mouse.button === Qt.MiddleButton) {
                                root.itemMiddleClicked(rowCard.index, root.fileModel.get(rowCard.index));
                            }
                        }

                        onDoubleClicked: mouse => {
                            rowDragHoldTimer.stop();
                            pressMode = "idle";
                            if (rowCard.isDirPickerDisabled)
                                return;
                            if (mouse.button === Qt.LeftButton)
                                root.itemActivated(rowCard.index, root.fileModel.get(rowCard.index));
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

                            readonly property bool thumbReady: rowCard.isThumbnailable && rowThumb.status === Image.Ready
                            readonly property bool videoThumbPending: rowCard.isVideo && rowCard.isThumbnailable && rowCard.size > 0
                                && rowThumb.status !== Image.Ready && rowThumb.status !== Image.Error

                            Layout.preferredWidth: Tokens.dp(28)
                            Layout.preferredHeight: Tokens.dp(28)
                            opacity: rowCard.isHidden ? 0.52 : 1.0

                            Image {
                                id: rowIconImg

                                readonly property bool shouldShow: !listIconBox.thumbReady && !listIconBox.videoThumbPending && status === Image.Ready

                                anchors.centerIn: parent
                                width: Tokens.dp(26)
                                height: Tokens.dp(26)
                                asynchronous: true
                                cache: true
                                smooth: true
                                fillMode: Image.PreserveAspectFit
                                sourceSize.width: 32
                                sourceSize.height: 32
                                opacity: shouldShow ? 1 : 0
                                visible: opacity > 0

                                Behavior on opacity {
                                    enabled: rowCard.isVideo
                                    Anim {
                                        type: Anim.FastEffects
                                    }
                                }

                                source: "image://nest-icon/" + encodeURIComponent(rowCard.iconName)
                                    + "?v=" + AppController.iconThemeRevision
                                    + (AppController.isNestIconThemeActive && rowCard.isDir
                                        ? "&a=" + encodeURIComponent(Colours.palette.m3primary.toString())
                                        : "")
                            }

                            MaterialIcon {
                                readonly property bool shouldShow: !listIconBox.thumbReady && !listIconBox.videoThumbPending && rowIconImg.status !== Image.Ready

                                anchors.centerIn: parent
                                opacity: shouldShow ? 1 : 0
                                visible: opacity > 0
                                text: rowCard.isDir ? "folder" : "note"
                                fill: 1
                                fontStyle: Tokens.font.icon.medium
                                color: rowCard.isDir ? Colours.palette.m3primary : Colours.palette.m3onSurfaceVariant

                                Behavior on opacity {
                                    enabled: rowCard.isVideo
                                    Anim {
                                        type: Anim.FastEffects
                                    }
                                }
                            }

                            StyledClippingRect {
                                id: rowThumbClip

                                anchors.fill: parent
                                radius: Tokens.rounding.small
                                opacity: listIconBox.thumbReady ? 1 : 0
                                visible: opacity > 0

                                Behavior on opacity {
                                    enabled: rowCard.isVideo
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
                                    fillMode: Image.PreserveAspectCrop
                                    sourceSize.width: 48
                                    sourceSize.height: 48
                                    source: (rowCard.isThumbnailable && rowCard.size > 0)
                                        ? ("image://nest-thumb/" + encodeURIComponent(rowCard.path)
                                           + "?s=" + rowCard.size
                                           + "&m=" + (rowCard.modified ? rowCard.modified.getTime() : 0))
                                        : ""
                                }

                                StyledRect {
                                    anchors.centerIn: parent
                                    width: Tokens.dp(16)
                                    height: Tokens.dp(16)
                                    radius: Tokens.rounding.full
                                    visible: (rowCard.isVideo || rowCard.isAudio) && listIconBox.thumbReady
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
                                readonly property color hlCol: Colours.palette.m3primary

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
                                        - (symIcon.visible ? (symIcon.implicitWidth + 4) : 0)))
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

                        StyledText {
                            visible: AppController.showFileTypeColumn
                            Layout.preferredWidth: root.colTypeWidth
                            leftPadding: 6
                            rightPadding: 6
                            horizontalAlignment: Text.AlignHCenter
                            text: AppController.showFileTypeColumn ? rowCard.mimeDescription : ""
                            font: Tokens.font.label.small
                            color: rowCard.selected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurfaceVariant
                            elide: Text.ElideRight
                        }

                        StyledText {
                            Layout.preferredWidth: root.colSizeWidth
                            leftPadding: 4
                            rightPadding: 4
                            horizontalAlignment: Text.AlignHCenter
                            text: rowCard.formattedSize
                            font: Tokens.font.mono.small
                            color: rowCard.selected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurfaceVariant
                        }

                        StyledText {
                            Layout.preferredWidth: root.colDateWidth
                            leftPadding: 4
                            horizontalAlignment: Text.AlignRight
                            text: rowCard.formattedDate
                            font: Tokens.font.label.small
                            color: rowCard.selected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3outline
                            elide: Text.ElideRight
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
                color: hdrBtn.active ? Colours.palette.m3primary : Colours.palette.m3onSurfaceVariant
                elide: Text.ElideRight
            }

            MaterialIcon {
                visible: hdrBtn.active
                text: hdrBtn.ascending ? "arrow_upward" : "arrow_downward"
                fontStyle: Tokens.font.icon.size(13).build()
                color: Colours.palette.m3primary
            }
        }
    }
}
