pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nest.Core
import Nest.Components

Item {
    id: root

    required property TabModel tabModel
    required property FileOpsManager fileOps
    required property MimeApps mimeApps
    property var dragController: null
    property var winCfg: AppController

    property string renamingPath: ""
    property string lastTrackedViewMode: ""
    property int contextTargetIndex: -1
    property string pickerMode: ""
    property bool pickerExtractMode: false
    property bool blockFileActivation: false
    property bool pickerDirectoryMode: false
    property real pendingMotionX: 0
    property real pendingMotionY: 0
    property bool hasPendingMotion: false
    property bool pendingFocusOnLoad: false
    property bool canAutoFocusView: true
    property bool showLoader: false

    signal contextMenuRequested(real winX, real winY, int index)
    signal emptyTrashRequested()
    signal openVisualMediaRequested(var items, string startPath)
    signal openAudioMediaRequested(var tracks, string startPath)
    signal openTextFileRequested(string filePath)
    signal openPluginViewerRequested(string viewerKey, string filePath)
    signal openArchiveEntryRequested(string archivePath, string innerPath, string name)
    signal openArchiveRequested(string archivePath)
    signal openFolderInNewTabRequested(string path)
    signal openFileInNewTabRequested(var entry)
    signal pickerEntryHighlighted(string path, string name, bool isDir)
    signal scaleNoticeRequested(string text)

    readonly property FileModel activeModel: tabModel.activeModel
    readonly property bool typeAheadActive: viewLoader.item ? Boolean(viewLoader.item.typeAheadQuery && viewLoader.item.typeAheadQuery.length > 0) : false

    function syncTreeEnabled(): void {
        if (root.activeModel)
            root.activeModel.treeEnabled = AppController.treeViewEnabled && root.tabModel.activeViewMode === "list";
    }

    function focusViewIfSafe(): void {
        if (!root.visible || !root.enabled || !root.canAutoFocusView || root.renamingPath.length > 0 || !viewLoader.item)
            return;
        // qmllint disable missing-property
        if (typeof viewLoader.item.focusListOrGrid === "function")
            viewLoader.item.focusListOrGrid();
        // qmllint enable missing-property
    }

    onActiveModelChanged: {
        syncTreeEnabled();
        Qt.callLater(focusViewIfSafe);
    }
    onVisibleChanged: if (visible) Qt.callLater(focusViewIfSafe)
    onCanAutoFocusViewChanged: if (canAutoFocusView) Qt.callLater(focusViewIfSafe)

    Connections {
        target: AppController
        function onSettingsChanged(): void {
            root.syncTreeEnabled();
        }
    }

    Connections {
        target: root.activeModel

        function onLoadingChanged(): void {
            if (root.activeModel && root.activeModel.loading) {
                loaderDelay.restart();
            } else {
                loaderDelay.stop();
                root.showLoader = false;
            }
        }

        function onModelResetCompleted(): void {
            if (root.hasPendingMotion) {
                root.hasPendingMotion = false;
                root.triggerPageMotion(root.pendingMotionX, root.pendingMotionY);
            } else if (pageCanvas.opacity < 0.99 && !pageAnim.running) {
                root.triggerPageMotion(0, Tokens.padding.large);
            }
        }

        function onSelectionChanged(): void {
            if (root.pickerMode.length > 0 && root.activeModel && root.activeModel.selectedCount === 1) {
                const paths = root.activeModel.selectedPaths();
                if (paths.length === 1) {
                    const idx = root.activeModel.indexOfPath(paths[0]);
                    if (idx >= 0) {
                        const e = root.activeModel.get(idx);
                        root.pickerEntryHighlighted(e.path, e.name, Boolean(e.isDir));
                    }
                }
            }
        }
    }

    function revealPath(targetPath: string): void {
        if (!activeModel || !targetPath)
            return;
        activeModel.pendingScrollPath = targetPath;
        if (activeModel.hasLoadedOnce && !activeModel.loading) {
            const idx = activeModel.indexOfPath(targetPath);
            if (idx >= 0) {
                activeModel.selectOnly(idx);
                if (viewLoader.item) {
                    // qmllint disable missing-property
                    if (typeof viewLoader.item.ensureIndexVisibleSmooth === "function")
                        viewLoader.item.ensureIndexVisibleSmooth(idx);
                    else if (typeof viewLoader.item.scrollToIndex === "function")
                        viewLoader.item.scrollToIndex(idx);
                    // qmllint enable missing-property
                }
                activeModel.clearPendingScrollPath();
                return;
            }
        }
        activeModel.selectPathsWhenLoaded([targetPath]);
    }

    function scrollToOffset(yPx: real): void {
        if (viewLoader.item) {
            // qmllint disable missing-property
            if (typeof viewLoader.item.scrollToY === "function")
                viewLoader.item.scrollToY(yPx);
            // qmllint enable missing-property
        }
    }

    function hitTestDropTarget(wx: real, wy: real): var {
        if (!viewLoader.item)
            return null;
        // qmllint disable missing-property
        if (typeof viewLoader.item.hitTestDropTarget === "function")
            return viewLoader.item.hitTestDropTarget(wx, wy);
        // qmllint enable missing-property
        return null;
    }

    Component.onCompleted: {
        lastTrackedViewMode = tabModel.activeViewMode;
    }

    function triggerPageMotion(offsetX: real, offsetY: real): void {
        pageAnim.stop();
        pageTranslate.x = offsetX;
        pageTranslate.y = offsetY;
        pageCanvas.opacity = 0;
        pageAnim.start();
    }

    function startRenameSelected(): void {
        if (!activeModel || activeModel.isTrash || activeModel.isArchive || activeModel.isRecent)
            return;
        const paths = activeModel.selectedPaths();
        if (paths.length === 1)
            renamingPath = paths[0];
    }

    function startRenamePath(targetPath: string): void {
        if (!activeModel || activeModel.isTrash || activeModel.isArchive || activeModel.isRecent || !targetPath)
            return;
        renamingPath = targetPath;
    }

    function openEntryInBuiltin(entryPath: string): bool {
        if (!activeModel || !entryPath)
            return false;
        if (AppController.isVisualMediaFile(entryPath)) {
            const items = activeModel.mediaEntries("visual");
            if (items && items.length > 0 && items.some(it => it.path === entryPath)) {
                root.openVisualMediaRequested(items, entryPath);
                return true;
            }
        } else if (AppController.isAudioMediaFile(entryPath)) {
            const tracks = activeModel.mediaEntries("audio");
            if (tracks && tracks.length > 0 && tracks.some(it => it.path === entryPath)) {
                root.openAudioMediaRequested(tracks, entryPath);
                return true;
            }
        } else if (AppController.isTextFile(entryPath)) {
            root.openTextFileRequested(entryPath);
            return true;
        }
        return false;
    }

    function activateEntry(index: int, entry: var): void {
        if (!entry)
            return;
        if (entry.isDir) {
            if (activeModel && activeModel.isTrash)
                return;
            tabModel.navigate(entry.path);
            return;
        }
        if (!activeModel || activeModel.isTrash)
            return;

        if (root.blockFileActivation || root.pickerDirectoryMode) {
            if (root.blockFileActivation && !root.pickerDirectoryMode
                    && AppController.isAudioMediaFile(entry.path)
                    && AppController.windowMode !== "multi"
                    && AppController.audioPlayerView !== "full") {
                openEntryInBuiltin(entry.path);
            }
            return;
        }

        if (root.pickerMode === "save") {
            root.pickerEntryHighlighted(entry.path, entry.name, false);
            return;
        }

        if (activeModel.isArchive) {
            const parts = AppController.parseArchiveUri(entry.path);
            if (parts.valid)
                root.openArchiveEntryRequested(parts.archivePath, parts.innerPath, entry.name);
            return;
        }

        if (AppController.isArchiveFile(entry.path)) {
            root.openArchiveRequested(entry.path);
            return;
        }

        if (root.pickerMode === "open") {
            const ovrPlug = PluginManager.matchViewerForPath(entry.path, true);
            if (ovrPlug && ovrPlug.key) {
                root.openPluginViewerRequested(String(ovrPlug.key), entry.path);
                return;
            }
            if (openEntryInBuiltin(entry.path))
                return;
            const customPlug = PluginManager.matchViewerForPath(entry.path, false);
            if (customPlug && customPlug.key)
                root.openPluginViewerRequested(String(customPlug.key), entry.path);
            return;
        }

        const mime = mimeApps.mimeTypeForPath(entry.path);
        const overrideId = AppController.mimeDefaultOverride(mime);
        if (overrideId.startsWith("__nest_plugin__:")) {
            const explicitKey = overrideId.substring("__nest_plugin__:".length);
            const info = PluginManager.viewerInfoByKey(explicitKey);
            if (info && info.key) {
                root.openPluginViewerRequested(String(info.key), entry.path);
                return;
            }
        }
        if (overrideId === "__nest_builtin__") {
            if (openEntryInBuiltin(entry.path))
                return;
        } else if (overrideId.length > 0 && !overrideId.startsWith("__nest_plugin__:")) {
            if (!AppController.ignoreDefaultViewerInExplorer) {
                mimeApps.openFile(entry.path);
                return;
            }
        }

        const ovrViewer = PluginManager.matchViewerForPath(entry.path, true);
        if (ovrViewer && ovrViewer.key) {
            root.openPluginViewerRequested(String(ovrViewer.key), entry.path);
            return;
        }

        if (AppController.isVisualMediaFile(entry.path) || AppController.isAudioMediaFile(entry.path)
                || AppController.isAutoInAppTextFile(entry.path)) {
            if (!AppController.ignoreDefaultViewerInExplorer && overrideId !== "__nest_builtin__" &&
                    mimeApps.hasExternalDefaultAppForPath(entry.path)) {
                mimeApps.openFile(entry.path);
                return;
            }
            if (openEntryInBuiltin(entry.path))
                return;
        }

        const anyViewer = PluginManager.matchViewerForPath(entry.path, false);
        if (anyViewer && anyViewer.key) {
            root.openPluginViewerRequested(String(anyViewer.key), entry.path);
            return;
        }
        mimeApps.openFile(entry.path);
    }

    function handleDrop(paths: var, targetDir: string, copyMode: bool): void {
        if (!paths || paths.length === 0 || !targetDir)
            return;
        AppController.transferOrExtractPaths(paths, targetDir, fileOps, copyMode);
    }

    Connections {
        target: root.tabModel

        function onNavigationTriggered(direction: int): void {
            root.renamingPath = "";
            root.lastTrackedViewMode = root.tabModel.activeViewMode;
            root.syncTreeEnabled();
            Qt.callLater(root.focusViewIfSafe);
            const dx = direction === 1 ? Tokens.dp(24) : (direction === -1 ? -Tokens.dp(24) : 0);
            const dy = direction === -2 ? -Tokens.padding.large : ((direction === 0 || direction === 2) ? Tokens.padding.large : 0);
            if (root.activeModel && root.activeModel.loading) {
                root.pendingMotionX = dx;
                root.pendingMotionY = dy;
                root.hasPendingMotion = true;
                pageAnim.stop();
                loaderDelay.restart();
            } else {
                root.hasPendingMotion = false;
                root.triggerPageMotion(dx, dy);
            }
        }

        function onActiveStateChanged(): void {
            root.syncTreeEnabled();
            if (root.tabModel.activeViewMode !== root.lastTrackedViewMode) {
                root.lastTrackedViewMode = root.tabModel.activeViewMode;
                if (!pageAnim.running)
                    root.triggerPageMotion(0, Tokens.padding.large);
            }
        }
    }

    Timer {
        id: loaderDelay

        interval: 220
        repeat: false
        onTriggered: root.showLoader = root.activeModel !== null && root.activeModel.loading
    }

    ParallelAnimation {
        id: pageAnim

        Anim {
            target: pageCanvas
            property: "opacity"
            to: 1
            type: Anim.DefaultEffects
        }
        Anim {
            target: pageTranslate
            properties: "x,y"
            to: 0
            type: Anim.DefaultEffects
        }
    }

    // Transparent canvas directly over MainWindow's translucent m3surface cutout
    ColumnLayout {
        anchors.fill: parent
        spacing: Tokens.spacing.small

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            Item {
                id: pageCanvas

                anchors.fill: parent
                transform: Translate {
                    id: pageTranslate
                    x: 0
                    y: 0
                }

                Loader {
                    id: viewLoader

                    anchors.fill: parent
                    focus: true
                    active: root.activeModel !== null
                    sourceComponent: root.tabModel.activeViewMode === "list" ? listComp : gridComp
                    onLoaded: Qt.callLater(root.focusViewIfSafe)
                }
            }

            Component {
                id: gridComp

                FileGridView {
                    fileModel: root.activeModel
                    fileOps: root.fileOps
                    dragController: root.dragController
                    winCfg: root.winCfg
                    renamingPath: root.renamingPath
                    contextTargetIndex: root.contextTargetIndex
                    onItemActivated: (idx, entry) => root.activateEntry(idx, entry)
                    onItemMiddleClicked: (idx, entry) => {
                        if (!entry || root.blockFileActivation || root.pickerMode !== "")
                            return;
                        if (entry.isDir) {
                            root.openFolderInNewTabRequested(String(entry.path || ""));
                        } else if (root.activeModel && !root.activeModel.isTrash && !root.activeModel.isArchive) {
                            root.openFileInNewTabRequested(entry);
                        }
                    }
                    onContextMenuRequested: (wx, wy, idx) => root.contextMenuRequested(wx, wy, idx)
                    onRenameCommitted: (p, newName) => {
                        root.renamingPath = "";
                        if (newName && newName.trim().length > 0)
                            root.fileOps.renameItem(p, newName);
                    }
                    onRenameCancelled: root.renamingPath = ""
                    onFilesDropped: (paths, targetDir, copyMode) => root.handleDrop(paths, targetDir, copyMode)
                    onScaleNoticeRequested: msg => root.scaleNoticeRequested(msg)
                }
            }

            Component {
                id: listComp

                FileListView {
                    fileModel: root.activeModel
                    fileOps: root.fileOps
                    dragController: root.dragController
                    winCfg: root.winCfg
                    renamingPath: root.renamingPath
                    contextTargetIndex: root.contextTargetIndex
                    onItemActivated: (idx, entry) => root.activateEntry(idx, entry)
                    onItemMiddleClicked: (idx, entry) => {
                        if (!entry || root.blockFileActivation || root.pickerMode !== "")
                            return;
                        if (entry.isDir) {
                            root.openFolderInNewTabRequested(String(entry.path || ""));
                        } else if (root.activeModel && !root.activeModel.isTrash && !root.activeModel.isArchive) {
                            root.openFileInNewTabRequested(entry);
                        }
                    }
                    onContextMenuRequested: (wx, wy, idx) => root.contextMenuRequested(wx, wy, idx)
                    onRenameCommitted: (p, newName) => {
                        root.renamingPath = "";
                        if (newName && newName.trim().length > 0)
                            root.fileOps.renameItem(p, newName);
                    }
                    onRenameCancelled: root.renamingPath = ""
                    onFilesDropped: (paths, targetDir, copyMode) => root.handleDrop(paths, targetDir, copyMode)
                    onGoUpRequested: root.tabModel.goUp(true)
                    onScaleNoticeRequested: msg => root.scaleNoticeRequested(msg)
                }
            }

            // Empty folder / Error state (only after async listing completes so tabs never flash empty)
            Loader {
                asynchronous: true
                anchors.centerIn: parent
                active: root.activeModel !== null && root.activeModel.hasLoadedOnce && !root.activeModel.loading &&
                        (root.activeModel.count === 0 || root.activeModel.errorString.length > 0)
                opacity: active ? 1 : 0

                Behavior on opacity {
                    Anim {
                        type: Anim.DefaultEffects
                    }
                }

                sourceComponent: ColumnLayout {
                    spacing: Tokens.spacing.small

                    MaterialIcon {
                        Layout.alignment: Qt.AlignHCenter
                        text: {
                            if (root.activeModel.archiveNeedsPassword)
                                return "lock";
                            if (root.activeModel.errorString.length > 0)
                                return "lock";
                            if (root.activeModel.isTrash)
                                return "delete_outline";
                            if (root.activeModel.isRecent)
                                return "history";
                            if (root.activeModel.isArchive)
                                return "folder_zip";
                            if (root.activeModel.filterQuery.length > 0)
                                return "search_off";
                            return "folder_open";
                        }
                        color: Colours.palette.m3outline
                        fontStyle: Tokens.font.icon.builders.extraLarge.scale(1.8).weight(Font.Medium).build()
                    }

                    StyledText {
                        Layout.alignment: Qt.AlignHCenter
                        text: {
                            if (root.activeModel.archiveNeedsPassword)
                                return Tr.empty + Tr.tr("archive_pass_title");
                            if (root.activeModel.errorString.length > 0)
                                return root.activeModel.errorString;
                            if (root.activeModel.isTrash)
                                return Tr.empty + Tr.tr("empty_trash_state");
                            if (root.activeModel.isRecent)
                                return Tr.empty + Tr.tr("empty_recent");
                            if (root.activeModel.filterQuery.length > 0)
                                return Tr.empty + Tr.tr("empty_search");
                            return Tr.empty + Tr.tr("empty_folder");
                        }
                        color: Colours.palette.m3outline
                        font: Tokens.font.body.large
                    }
                }
            }

            // Morphing loading indicator
            LoadingIndicator {
                anchors.centerIn: parent
                implicitSize: Tokens.dp(46)
                visible: root.showLoader && root.activeModel !== null && root.activeModel.loading && root.activeModel.count === 0
                animated: visible
            }
        }
    }
}
