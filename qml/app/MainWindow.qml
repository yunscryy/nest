pragma ComponentBehavior: Bound

import QtQml
import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import Nest.Blobs
import Nest.Core
import Nest.Components

Window {
    id: win

    property var winCfg: AppController
    readonly property bool frameless: !AppController.nativeTilingWm
    readonly property int outerPad: Tokens.padding.large
    readonly property int sidebarWidth: Math.min(285, Math.max(230, Math.round(rootContainer.width * 0.24)))
    property bool standaloneMediaMode: win.winCfg.startupMediaPath.length > 0 && win.winCfg.windowRole === "media"
    property bool standaloneTextMode: win.winCfg.startupTextPath.length > 0 && win.winCfg.windowRole === "media"
    property bool standaloneAudioMode: win.winCfg.startupAudioStandalone && win.winCfg.windowRole === "media"
    property bool standalonePluginViewerMode: win.winCfg.startupPluginViewerId.length > 0 && win.winCfg.startupPluginFilePath.length > 0 && (win.winCfg.startupStandalonePlugin || win.winCfg.windowRole === "plugin")
    property bool standalonePluginPageMode: win.winCfg.startupPluginPageUri.length > 0 && win.winCfg.startupStandalonePlugin
    readonly property bool standaloneMode: standaloneMediaMode || standaloneTextMode || standaloneAudioMode || standalonePluginViewerMode || standalonePluginPageMode
    property bool sidebarHidden: false
    property double lastPhotoArrowMs: 0
    property double lastVideoArrowMs: 0

    property bool pluginViewerOpen: false
    property string pluginViewerKey: ""
    property string pluginViewerPluginId: ""
    property string pluginViewerFilePath: ""
    property string pluginViewerUrl: ""
    property string pluginViewerDockUrl: ""
    property string pluginViewerError: ""
    property var _pendingPluginViewerState: null

    property bool pluginPageOpen: false
    property string pluginPageUri: ""
    property string pluginPagePluginId: ""
    property string pluginPageId: ""
    property string pluginPageTitle: ""
    property string pluginPageUrl: ""
    property string pluginPageDockUrl: ""
    property bool pluginPageShowNavBar: false
    property bool pluginPageShowTabBar: true
    property bool pluginPageShowSidebar: true
    property string pluginPageSurfaceMode: "tab"
    property var pluginPageParams: ({})
    property string pluginPageError: ""
    property var _pendingPluginPageState: null
    property bool builtInTerminalOpen: false
    property string builtInTerminalPendingDir: ""
    property bool forceClosing: false
    property bool settingsOpen: false
    property int contextMenuIndex: -1
    property int preFullscreenVisibility: Window.Windowed
    readonly property bool fullscreenActive: mediaViewer.open && mediaViewer.isFullscreen
    readonly property bool chromeHidden: standaloneMode || fullscreenActive
    readonly property bool hideSidebarForPluginTab: !settingsOpen && shownStage === "plugin_page" && !pluginPageShowSidebar && tabModel.activeIsPluginTab
    readonly property bool hideTabBarForPluginTab: !settingsOpen && shownStage === "plugin_page" && !pluginPageShowTabBar && tabModel.activeIsPluginTab
    readonly property bool anyModalOpen: confirmDialog.open || inputDialog.open || conflictDialog.open ||
                                        compressDialog.open || formatDialog.open || propertiesDialog.open ||
                                        openWithDialog.open || ctxMenu.expanded
    readonly property bool shortcutsBlocked: win.anyModalOpen || (win.settingsOpen && settingsPage.item && Boolean(settingsPage.item.capturingShortcut))

    property string pendingStartupAudio: win.winCfg.startupAudioPath
    property string cornerNoticeText: ""
    property bool closingViaLastTab: false
    property var pickerActiveFilters: {
        const f = win.winCfg.pickerFilters || [];
        const idx = win.winCfg.pickerInitialFilterIndex;
        return (win.winCfg.pickerMode === "open" && idx >= 0 && idx < f.length)
            ? (f[idx].extensions || []) : [];
    }

    function showCornerNotice(msg: string): void {
        const clean = String(msg || "").trim();
        if (!clean)
            return;
        cornerNoticeText = clean;
        cornerNoticeTimer.restart();
    }

    function promptUnlockDrive(drv: var): void {
        if (!drv || !drv.dbusObjectPath)
            return;
        inputDialog.openPasswordPrompt(
            Tr.tr("dlg_unlock_title"),
            Tr.arg1("dlg_unlock_prompt", String(drv.name || "")),
            Tr.tr("dlg_unlock_confirm"),
            pass => placesModel.unlockEncryptedDrive(String(drv.dbusObjectPath), pass)
        );
    }

    function requestEjectDrive(drv: var): void {
        if (!drv || !drv.dbusObjectPath)
            return;
        const objPath = String(drv.dbusObjectPath);
        if (!Boolean(drv.isUsbOrCard)) {
            placesModel.unmountDrive(objPath);
            return;
        }
        confirmDialog.openConfirm(
            Tr.tr("dlg_eject_title"),
            Tr.arg1("dlg_eject_body", String(drv.name || "")),
            Tr.tr("dlg_eject_confirm"),
            false,
            () => placesModel.safelyRemoveDrive(objPath)
        );
    }

    function openInExplorerFromViewer(kind: string, filePath: string): void {
        if (AppController.windowMode === "multi") {
            if (filePath && filePath.length > 0) {
                if (!AppController.revealFileInExplorer(filePath, win.winCfg.windowInstanceId)) {
                    const dir = AppController.parentDir(filePath) || AppController.homePath();
                    AppController.openNewExplorerWindow(dir, "", { _revealPath: filePath });
                }
            }
            return;
        }
        if (AppController.windowMode !== "single" && AppController.hasOtherExplorerWindow(win.winCfg.windowInstanceId)) {
            win.moveStandaloneToMainWindow(kind);
            return;
        }
        // No explorer window is open: show explorer chrome in this window
        if (kind === "media") {
            win.standaloneMediaMode = false;
            win.winCfg.windowRole = "explorer";
            if (tabModel.count === 0 && filePath) {
                const dir = AppController.parentDir(filePath) || AppController.homePath();
                tabModel.addTab(dir, true);
            }
        } else if (kind === "text") {
            win.standaloneTextMode = false;
            win.winCfg.windowRole = "explorer";
            if (tabModel.count === 0 && filePath) {
                const dir = AppController.parentDir(filePath) || AppController.homePath();
                tabModel.addTab(dir, true);
            }
        } else if (kind === "audio") {
            win.standaloneAudioMode = false;
            win.winCfg.windowRole = "explorer";
            if (tabModel.count === 0 && filePath) {
                const dir = AppController.parentDir(filePath) || AppController.homePath();
                tabModel.addTab(dir, true);
            }
            if (AppController.audioPlayerView === "full")
                win.audioFullTabId = tabModel.activeTabId;
        }
    }

    function closeMediaViewer(): void {
        if (!mediaViewer.open)
            return;
        const lastPath = mediaViewer.currentPath;
        const wasVid = mediaViewer.isVideo;
        mediaViewer.close();
        if (wasVid)
            bottomDock.fadeInAfterVideo();
        if (lastPath && lastPath.length > 0)
            folderView.revealPath(lastPath);
    }

    property bool _pendingCloseAfterVideoHandoff: false
    property bool _pendingCloseAfterAudioHandoff: false

    function completeVideoHandoff(): void {
        videoHandoffTimer.stop();
        const shouldClose = _pendingCloseAfterVideoHandoff;
        _pendingCloseAfterVideoHandoff = false;
        if (mediaViewer.open) {
            mediaViewer.close();
            if (!shouldClose)
                bottomDock.fadeInAfterVideo();
        }
        if (shouldClose) {
            win.forceClosing = true;
            win.close();
        }
    }

    function completeAudioHandoff(): void {
        audioHandoffTimer.stop();
        const shouldClose = _pendingCloseAfterAudioHandoff;
        _pendingCloseAfterAudioHandoff = false;
        if (bottomDock.musicOpen)
            bottomDock.stopMusic();
        if (shouldClose) {
            win.forceClosing = true;
            win.close();
        }
    }

    function openDetachedPhoto(): void {
        if (!mediaViewer.open || !mediaViewer.currentPath)
            return;
        const p = mediaViewer.currentPath;
        AppController.openInSeparateWindow("media", p, {
            kind: "media",
            playlist: mediaViewer.playlist,
            currentIndex: mediaViewer.currentIndex,
            zoom: mediaViewer.zoom,
            panX: mediaViewer.panX,
            panY: mediaViewer.panY
        });
        mediaViewer.close();
    }

    function openDetachedVideo(): void {
        if (!mediaViewer.open || !mediaViewer.currentPath)
            return;
        const p = mediaViewer.currentPath;
        const st = mediaViewer.captureState() || {
            kind: "media",
            playlist: mediaViewer.playlist,
            currentIndex: mediaViewer.currentIndex
        };
        st.volume = mediaViewer.videoVolume;
        st.rate = mediaViewer.videoRate;
        st.handoffFrom = win.winCfg.windowInstanceId;
        st.handoffSentAtMs = Date.now();
        win._pendingCloseAfterVideoHandoff = false;
        AppController.openInSeparateWindow("media", p, st);
        videoHandoffTimer.restart();
    }

    function openDetachedText(): void {
        if (!textViewer.open || !textViewer.filePath)
            return;
        const p = textViewer.filePath;
        const st = textViewer.captureState() || {};
        AppController.openInSeparateWindow("text", p, st);
        textViewer.forceClose();
    }

    function openDetachedAudio(): void {
        if (!bottomDock.musicOpen || !bottomDock.currentPath)
            return;
        const p = bottomDock.currentPath;
        const st = bottomDock.captureAudioState() || {};
        st.handoffFrom = win.winCfg.windowInstanceId;
        st.handoffSentAtMs = Date.now();
        win._pendingCloseAfterAudioHandoff = false;
        AppController.openInSeparateWindow("audio", p, st);
        audioHandoffTimer.restart();
    }

    function moveStandaloneToMainWindow(kind: string): void {
        if (kind === "media") {
            if (!mediaViewer.open || !mediaViewer.currentPath)
                return;
            const p = mediaViewer.currentPath;
            const st = mediaViewer.captureState() || {
                kind: "media",
                playlist: mediaViewer.playlist,
                currentIndex: mediaViewer.currentIndex
            };
            if (mediaViewer.isVideo) {
                st.volume = mediaViewer.videoVolume;
                st.rate = mediaViewer.videoRate;
                st.handoffFrom = win.winCfg.windowInstanceId;
                st.handoffSentAtMs = Date.now();
            }
            const ok = AppController.sendTabsToOtherExplorer([{
                path: AppController.parentDir(p) || AppController.homePath(),
                viewMode: "grid",
                viewerState: st,
                activate: true
            }], win.winCfg.windowInstanceId);
            if (!ok) {
                bottomDock.hasOtherExplorer = false;
                return;
            }
            if (mediaViewer.isVideo) {
                win._pendingCloseAfterVideoHandoff = true;
                videoHandoffTimer.restart();
            } else {
                mediaViewer.close();
                win.forceClosing = true;
                win.close();
            }
        } else if (kind === "text") {
            if (!textViewer.open || !textViewer.filePath)
                return;
            const p = textViewer.filePath;
            const st = textViewer.captureState() || { kind: "text", filePath: p };
            const ok = AppController.sendTabsToOtherExplorer([{
                path: AppController.parentDir(p) || AppController.homePath(),
                viewMode: "grid",
                viewerState: st,
                activate: true
            }], win.winCfg.windowInstanceId);
            if (!ok) {
                bottomDock.hasOtherExplorer = false;
                return;
            }
            textViewer.forceClose();
            win.forceClosing = true;
            win.close();
        } else if (kind === "audio") {
            if (!bottomDock.musicOpen || !bottomDock.currentPath)
                return;
            const st = bottomDock.captureAudioState() || {};
            st.handoffFrom = win.winCfg.windowInstanceId;
            st.handoffSentAtMs = Date.now();
            st.focusTarget = true;
            const ok = AppController.sendAudioToOtherExplorer(st, win.winCfg.windowInstanceId);
            if (!ok) {
                bottomDock.hasOtherExplorer = false;
                return;
            }
            win._pendingCloseAfterAudioHandoff = true;
            audioHandoffTimer.restart();
        }
    }

    function createPluginWindowApi(pluginId: string): var {
        return {
            pluginId: pluginId,
            isStandalone: () => win.standaloneMode || AppController.windowMode === "multi",
            showBackButton: () => !(win.standalonePluginPageMode || win.standalonePluginViewerMode || AppController.windowMode === "multi"),
            windowMode: () => AppController.windowMode,
            activePath: () => tabModel.activePath,
            selectedPaths: () => tabModel.activeModel ? tabModel.activeModel.selectedPaths() : [],
            navigate: p => win.withLeaveViewerGuard(() => { win.settingsOpen = false; tabModel.navigate(p); }),
            openTab: p => { win.settingsOpen = false; tabModel.addTab(p, true); },
            openPluginPage: (pid, pageId, params) => win.openPluginPage(pid || pluginId, pageId, params),
            openViewer: (viewerKey, filePath) => win.openPluginViewer(viewerKey, filePath),
            revealFile: p => win.navigateAndRevealFile(p),
            showToast: msg => win.showCornerNotice(msg),
            confirm: (h, b, a, d, cb) => confirmDialog.openConfirm(h, b, a, d, cb),
            prompt: (h, sub, defVal, a, cb) => inputDialog.openPrompt(h, sub, defVal, a, cb),
            showContextMenu: (wx, wy, items, subIdx) => {
                if (subIdx !== undefined && subIdx >= 0)
                    ctxMenu.openWithSubmenu(wx, wy, items, subIdx);
                else
                    ctxMenu.open(wx, wy, items);
            },
            openWith: paths => openWithDialog.openForPaths(paths),
            showProperties: paths => propertiesDialog.openForPaths(paths),
            copyToClipboard: (paths, isCut) => AppController.copyToClipboard(paths, isCut),
            copyText: (txt, toast) => {
                const msg = (toast !== undefined && toast !== null && String(toast).length > 0)
                    ? String(toast)
                    : PluginManager.pluginTr(pluginId, "copied_toast", Tr.tr("toast_path_copied"));
                AppController.copyTextToClipboard(txt, msg);
            },
            readTextFile: p => AppController.readTextFile(p),
            writeTextFile: (p, content) => AppController.writeTextFile(p, content),
            openUrlExternal: url => AppController.openUrlExternal(url),
            parentDir: p => AppController.parentDir(p),
            homePath: () => AppController.homePath(),
            fileExists: p => AppController.fileExists(p),
            getSetting: (k, defVal) => PluginManager.getSetting(pluginId, k, defVal),
            setSetting: (k, val) => PluginManager.setSetting(pluginId, k, val),
            tr: (k, fb) => PluginManager.pluginTr(pluginId, k, fb || ""),
            arg1: (k, a1) => PluginManager.pluginArg1(pluginId, k, a1),
            arg2: (k, a1, a2) => PluginManager.pluginArg2(pluginId, k, a1, a2),
            hostTr: k => Tr.tr(k),
            hostTrArg1: (k, a1) => Tr.arg1(k, a1),
            openFileMenu: (filePath, wx, wy) => win.openContextMenuForPluginFile(filePath, wx, wy),
            runProcess: (prog, args, cwd, env) => PluginManager.runProcess(pluginId, prog, args || [], cwd || "", env || ({})),
            cancelProcess: reqId => PluginManager.cancelProcess(reqId),
            setTabTitle: t => {
                if (!win.standaloneMode && tabModel.activeTabId > 0)
                    tabModel.setTabCustomTitle(tabModel.activeTabId, t);
                win.pluginPageTitle = t || win.pluginPageTitle;
            },
            closeViewer: () => win.closePluginViewer(),
            closePage: () => win.closePluginPage(),
            detachViewer: () => win.detachPluginViewer(),
            moveViewerToMain: () => win.moveStandalonePluginViewerToMain(),
            toggleViewerStandalone: () => win.togglePluginViewerStandalone(),
            detachPage: () => win.detachPluginPage(),
            movePageToMain: () => win.moveStandalonePluginPageToMain(),
            togglePageStandalone: () => win.togglePluginPageStandalone(),
            hasOtherExplorer: () => AppController.hasOtherExplorerWindow(win.winCfg.windowInstanceId),
            trashFiles: paths => fileOps.trashFiles(paths),
            deleteFiles: paths => fileOps.deleteFilesPermanently(paths)
        };
    }

    function forceClosePluginViewerState(): void {
        if (pluginViewerHost.item) {
            // qmllint disable missing-property
            if (typeof pluginViewerHost.item.forceClose === "function")
                pluginViewerHost.item.forceClose();
            // qmllint enable missing-property
        }
        pluginViewerOpen = false;
        pluginViewerKey = "";
        pluginViewerPluginId = "";
        pluginViewerFilePath = "";
        pluginViewerUrl = "";
        pluginViewerDockUrl = "";
        pluginViewerError = "";
        _pendingPluginViewerState = null;
    }

    function forceClosePluginPageState(): void {
        if (pluginPageHost.item) {
            // qmllint disable missing-property
            if (typeof pluginPageHost.item.forceClose === "function")
                pluginPageHost.item.forceClose();
            // qmllint enable missing-property
        }
        pluginPageOpen = false;
        pluginPageUri = "";
        pluginPagePluginId = "";
        pluginPageId = "";
        pluginPageTitle = "";
        pluginPageUrl = "";
        pluginPageDockUrl = "";
        pluginPageShowNavBar = false;
        pluginPageParams = ({});
        pluginPageError = "";
        _pendingPluginPageState = null;
    }

    function openPluginViewerInCurrentTab(viewerKey: string, filePath: string, restoreSt: var): void {
        const info = PluginManager.viewerInfoByKey(viewerKey);
        if (!info || !info.qmlUrl)
            return;
        win.settingsOpen = false;
        mediaViewer.close();
        textViewer.forceClose();
        forceClosePluginPageState();
        pluginViewerError = "";
        pluginViewerKey = String(info.key || viewerKey);
        pluginViewerPluginId = String(info.pluginId || "");
        pluginViewerFilePath = filePath || (restoreSt ? String(restoreSt.filePath || "") : "");
        pluginViewerDockUrl = String(info.dockQmlUrl || "");
        _pendingPluginViewerState = restoreSt || null;
        pluginViewerUrl = String(info.qmlUrl || "");
        pluginViewerOpen = true;
        if (pluginViewerHost.item) {
            // qmllint disable missing-property
            if (restoreSt && typeof pluginViewerHost.item.restoreState === "function") {
                pluginViewerHost.item.restoreState(restoreSt);
                _pendingPluginViewerState = null;
            } else if (typeof pluginViewerHost.item.openFile === "function") {
                pluginViewerHost.item.openFile(pluginViewerFilePath);
                _pendingPluginViewerState = null;
            }
            // qmllint enable missing-property
        }
    }

    function openPluginViewer(viewerKey: string, filePath: string): void {
        if (!viewerKey || !filePath)
            return;
        if (!win.winCfg.isPickerMode && AppController.windowMode === "multi") {
            AppController.openInSeparateWindow("plugin_viewer", filePath, {
                kind: "plugin_viewer",
                viewerKey: viewerKey,
                filePath: filePath
            });
            return;
        }
        win.withLeaveViewerGuard(() => win.openPluginViewerInCurrentTab(viewerKey, filePath, null));
    }

    function openPluginPageInCurrentHost(uri: string, params: var, restoreSt: var): void {
        const info = PluginManager.pageInfo(uri);
        if (!info || !info.valid || !info.qmlUrl)
            return;
        win.settingsOpen = false;
        mediaViewer.close();
        textViewer.forceClose();
        forceClosePluginViewerState();
        pluginPageError = "";
        pluginPageUri = String(info.uri || uri);
        pluginPagePluginId = String(info.pluginId || "");
        pluginPageId = String(info.pageId || "");
        pluginPageTitle = String(info.title || "");
        pluginPageDockUrl = String(info.dockQmlUrl || "");
        pluginPageShowNavBar = Boolean(info.showNavBar);
        pluginPageShowTabBar = info.showTabBar !== undefined ? Boolean(info.showTabBar) : true;
        pluginPageShowSidebar = info.showSidebar !== undefined ? Boolean(info.showSidebar) : pluginPageShowNavBar;
        pluginPageSurfaceMode = String(info.surfaceMode || "tab");
        const mergedParams = Object.assign({}, info.params || ({}), params || ({}));
        pluginPageParams = mergedParams;
        _pendingPluginPageState = restoreSt || null;
        pluginPageUrl = String(info.qmlUrl || "");
        pluginPageOpen = true;
        if (pluginPageHost.item) {
            // qmllint disable missing-property
            if (restoreSt && typeof pluginPageHost.item.restoreState === "function") {
                pluginPageHost.item.restoreState(restoreSt);
                _pendingPluginPageState = null;
            } else if (typeof pluginPageHost.item.openPage === "function") {
                pluginPageHost.item.openPage(mergedParams);
                _pendingPluginPageState = null;
            }
            // qmllint enable missing-property
        }
    }

    function openPluginPage(pluginId: string, pageId: string, params: var): void {
        if (!pluginId || !pageId)
            return;
        let uri = "plugin://" + pluginId + "/" + pageId;
        if (params && typeof params === "object") {
            const qParts = [];
            const keys = Object.keys(params);
            for (let i = 0; i < keys.length; ++i) {
                const k = keys[i];
                const v = params[k];
                if (v !== undefined && v !== null && typeof v !== "object")
                    qParts.push(encodeURIComponent(k) + "=" + encodeURIComponent(String(v)));
            }
            if (qParts.length > 0)
                uri += "?" + qParts.join("&");
        }
        const info = PluginManager.pageInfo(uri);
        if (!info || !info.valid)
            return;
        // Respect explicit manifest surfaceMode when specified
        const mode = String(info.surfaceMode || "tab");
        if (AppController.windowMode === "multi" || (AppController.windowMode === "balanced" && mode === "standalone")) {
            AppController.openInSeparateWindow("plugin_page", uri, Object.assign({
                kind: "plugin_page",
                uri: uri,
                forceStandalone: true
            }, params || ({})));
            return;
        }
        if (mode === "overlay") {
            win.withLeaveViewerGuard(() => win.openPluginPageInCurrentHost(uri, params, null));
            return;
        }
        win.withLeaveViewerGuard(() => {
            win.settingsOpen = false;
            tabModel.addTab(uri, true);
        });
    }

    function configurePluginHostItem(item: var, pluginId: string, isStandalone: bool, pendingState: var, filePathArg: string, pageParamsArg: var, isPage: bool): void {
        if (!item)
            return;
        // qmllint disable missing-property
        if (item.hasOwnProperty("pluginApi"))
            item.pluginApi = win.createPluginWindowApi(pluginId);
        if (item.hasOwnProperty("standalone"))
            item.standalone = isStandalone;
        if (item.hasOwnProperty("showBackButton"))
            item.showBackButton = !isStandalone;
        if (item.hasOwnProperty("topRightReserve"))
            item.topRightReserve = Qt.binding(() => rootContainer.tabBarShown ? 0 : windowBtnRect.width);
        if (pendingState && typeof item.restoreState === "function") {
            item.restoreState(pendingState);
            if (isPage)
                win._pendingPluginPageState = null;
            else
                win._pendingPluginViewerState = null;
        } else if (isPage && typeof item.openPage === "function") {
            item.openPage(pageParamsArg || ({}));
            win._pendingPluginPageState = null;
        } else if (!isPage && filePathArg.length > 0 && typeof item.openFile === "function") {
            item.openFile(filePathArg);
            win._pendingPluginViewerState = null;
        }
        // qmllint enable missing-property
    }

    function openInlinePluginPage(pluginId: string, pageId: string, params: var): void {
        if (!pluginId || !pageId)
            return;
        const uri = "plugin://" + pluginId + "/" + pageId;
        if (AppController.windowMode === "multi") {
            AppController.openInSeparateWindow("plugin_page", uri, Object.assign({
                kind: "plugin_page",
                uri: uri,
                forceStandalone: true
            }, params || ({})));
            return;
        }
        win.withLeaveViewerGuard(() => win.openPluginPageInCurrentHost(uri, params, null));
    }

    function openTerminalInNest(dirPath: string): void {
        const targetDir = (dirPath && !dirPath.startsWith("trash:") && !dirPath.startsWith("recent:")
            && !dirPath.startsWith("plugin:") && !AppController.isArchiveUri(dirPath))
            ? dirPath : AppController.homePath();
        if (PluginManager.hasTerminalProvider) {
            const tp = PluginManager.terminalProviderInfo;
            const pid = String(tp.pluginId || "");
            const pageId = String(tp.pageId || "");
            if (pid && pageId) {
                if (AppController.windowMode === "multi" || PluginManager.resolvedTerminalMode() === "tab")
                    win.openPluginPage(pid, pageId, { cwd: targetDir });
                else
                    win.openInlinePluginPage(pid, pageId, { cwd: targetDir });
                return;
            }
        }
        if (AppController.builtInTerminalEnabled) {
            win.withLeaveViewerGuard(() => {
                win.settingsOpen = false;
                win.builtInTerminalPendingDir = targetDir;
                win.builtInTerminalOpen = true;
                if (builtInTerminalLoader.item) {
                    // qmllint disable missing-property
                    builtInTerminalLoader.item.openInDir(targetDir);
                    // qmllint enable missing-property
                }
            });
            return;
        }
        mimeApps.openTerminal(targetDir);
    }

    function closePluginViewer(): void {
        if (!win.pluginViewerOpen)
            return;
        if (win.standalonePluginViewerMode) {
            win.forceClosing = true;
            win.close();
            return;
        }
        const lastPath = win.pluginViewerFilePath;
        forceClosePluginViewerState();
        if (lastPath && lastPath.length > 0)
            folderView.revealPath(lastPath);
    }

    function closePluginPage(): void {
        if (!win.pluginPageOpen)
            return;
        if (win.standalonePluginPageMode) {
            win.forceClosing = true;
            win.close();
            return;
        }
        if (tabModel.activeIsPluginTab) {
            if (tabModel.count > 1)
                win.requestCloseTab(tabModel.activeIndex);
            else
                tabModel.navigate(AppController.homePath());
            return;
        }
        forceClosePluginPageState();
    }

    function detachPluginViewer(): void {
        if (!win.pluginViewerOpen || !win.pluginViewerFilePath || AppController.windowMode === "single")
            return;
        const p = win.pluginViewerFilePath;
        const vk = win.pluginViewerKey;
        let st = {};
        if (pluginViewerHost.item) {
            // qmllint disable missing-property
            if (typeof pluginViewerHost.item.captureState === "function")
                st = pluginViewerHost.item.captureState() || ({});
            // qmllint enable missing-property
        }
        st.kind = "plugin_viewer";
        st.viewerKey = vk;
        st.filePath = p;
        AppController.openInSeparateWindow("plugin_viewer", p, st);
        forceClosePluginViewerState();
    }

    function togglePluginViewerStandalone(): void {
        if (!win.pluginViewerOpen)
            return;
        if (win.standalonePluginViewerMode) {
            win.navigateAndRevealFile(win.pluginViewerFilePath);
        } else {
            win.standalonePluginViewerMode = true;
            win.winCfg.windowRole = "plugin";
            win.winCfg.windowSubRole = "viewer";
        }
    }

    function moveStandalonePluginViewerToMain(): void {
        if (!win.pluginViewerOpen || !win.pluginViewerFilePath)
            return;
        const p = win.pluginViewerFilePath;
        let st = {};
        if (pluginViewerHost.item) {
            // qmllint disable missing-property
            if (typeof pluginViewerHost.item.captureState === "function")
                st = pluginViewerHost.item.captureState() || ({});
            // qmllint enable missing-property
        }
        st.kind = "plugin_viewer";
        st.viewerKey = win.pluginViewerKey;
        st.filePath = p;
        const ok = AppController.sendTabsToOtherExplorer([{
            path: AppController.parentDir(p) || AppController.homePath(),
            viewMode: "grid",
            viewerState: st,
            activate: true
        }], win.winCfg.windowInstanceId);
        if (!ok) {
            bottomDock.hasOtherExplorer = false;
            return;
        }
        forceClosePluginViewerState();
        win.forceClosing = true;
        win.close();
    }

    function detachPluginPage(): void {
        if (!win.pluginPageOpen || !win.pluginPageUri || AppController.windowMode === "single")
            return;
        const uri = win.pluginPageUri;
        let st = {};
        if (pluginPageHost.item) {
            // qmllint disable missing-property
            if (typeof pluginPageHost.item.captureState === "function")
                st = pluginPageHost.item.captureState() || ({});
            // qmllint enable missing-property
        }
        st.kind = "plugin_page";
        st.uri = uri;
        st.forceStandalone = true;
        AppController.openInSeparateWindow("plugin_page", uri, st);
        if (tabModel.activeIsPluginTab) {
            if (tabModel.count > 1)
                tabModel.closeTab(tabModel.activeIndex);
            else {
                win.forceClosing = true;
                win.close();
            }
        } else {
            forceClosePluginPageState();
        }
    }

    function togglePluginPageStandalone(): void {
        if (!win.pluginPageOpen)
            return;
        if (win.standalonePluginPageMode) {
            if (AppController.windowMode === "multi")
                return;
            win.standalonePluginPageMode = false;
            win.winCfg.windowRole = "explorer";
            if (!tabModel.activeIsPluginTab)
                tabModel.addTab(win.pluginPageUri, true);
        } else {
            win.standalonePluginPageMode = true;
            win.winCfg.windowRole = "plugin";
            win.winCfg.windowSubRole = "page";
        }
    }

    function moveStandalonePluginPageToMain(): void {
        if (!win.pluginPageOpen || !win.pluginPageUri)
            return;
        const uri = win.pluginPageUri;
        let st = {};
        if (pluginPageHost.item) {
            // qmllint disable missing-property
            if (typeof pluginPageHost.item.captureState === "function")
                st = pluginPageHost.item.captureState() || ({});
            // qmllint enable missing-property
        }
        st.kind = "plugin_page";
        st.uri = uri;
        const ok = AppController.sendTabsToOtherExplorer([{
            path: uri,
            viewMode: "grid",
            viewerState: st,
            activate: true
        }], win.winCfg.windowInstanceId);
        if (!ok) {
            bottomDock.hasOtherExplorer = false;
            return;
        }
        forceClosePluginPageState();
        win.forceClosing = true;
        win.close();
    }

    function captureTabViewerStateAt(idx: int): var {
        if (idx < 0 || idx >= tabModel.count)
            return null;
        if (idx === tabModel.activeIndex) {
            if (pluginPageOpen) {
                let ps = {};
                if (pluginPageHost.item) {
                    // qmllint disable missing-property
                    if (typeof pluginPageHost.item.captureState === "function")
                        ps = pluginPageHost.item.captureState() || ({});
                    // qmllint enable missing-property
                }
                ps.kind = "plugin_page";
                ps.uri = pluginPageUri;
                ps.inline = !tabModel.activeIsPluginTab;
                ps.params = pluginPageParams;
                return ps;
            }
            if (pluginViewerOpen) {
                let vs = {};
                if (pluginViewerHost.item) {
                    // qmllint disable missing-property
                    if (typeof pluginViewerHost.item.captureState === "function")
                        vs = pluginViewerHost.item.captureState() || ({});
                    // qmllint enable missing-property
                }
                vs.kind = "plugin_viewer";
                vs.viewerKey = pluginViewerKey;
                vs.filePath = pluginViewerFilePath;
                return vs;
            }
            if (mediaViewer.open)
                return mediaViewer.captureState();
            if (textViewer.open)
                return textViewer.captureState();
            if (bottomDock.musicOpen && !win.standaloneAudioMode && AppController.audioPlayerView === "full" && win.audioFullTabId === tabModel.activeTabId) {
                const st = bottomDock.captureAudioState();
                if (st) {
                    st.kind = "audio";
                    return st;
                }
            }
            return null;
        }
        const tid = tabModel.tabIdAt(idx);
        return tid > 0 ? (win.tabViewerStates[String(tid)] || null) : null;
    }

    function exportTabsWithViewerStates(): var {
        const base = tabModel.exportTabs();
        const out = [];
        for (let i = 0; i < base.length; ++i) {
            const item = Object.assign({}, base[i]);
            const vs = captureTabViewerStateAt(i);
            if (vs)
                item.viewerState = vs;
            out.push(item);
        }
        return out;
    }

    property bool skipNextStageAnim: true
    property int audioFullTabId: -1
    readonly property string targetStage: pluginPageOpen ? "plugin_page"
        : (pluginViewerOpen ? "plugin_viewer"
            : (textViewer.open ? "text"
                : (mediaViewer.open ? "media"
                    : (builtInTerminalOpen ? "terminal"
                        : ((win.standaloneAudioMode || (bottomDock.musicOpen && AppController.audioPlayerView === "full" && win.audioFullTabId === tabModel.activeTabId)) ? "audio" : "folder")))))
    property string shownStage: targetStage
    readonly property string targetWorkspace: (win.settingsOpen && !win.chromeHidden && !win.winCfg.isPickerMode) ? "settings" : "files"
    property string shownWorkspace: targetWorkspace

    property bool fsHudActive: false
    property bool fsPointReady: false
    property real lastFsMouseX: -1
    property real lastFsMouseY: -1
    readonly property bool fsHudVisible: fullscreenActive && (fsHudActive || bottomDock.hoveredOrDragging || mediaViewer.topHeaderHovered)
    property var tabViewerStates: ({})
    property int trackedTabId: -1

    function applyFilterExtensionsToActiveModel(): void {
        if (!win.winCfg.isPickerMode || !tabModel.activeModel)
            return;
        tabModel.activeModel.filterExtensions = win.pickerActiveFilters || [];
    }

    function openAudioTracksInExplorer(tracks: var, startPath: string): void {
        if (!startPath)
            return;
        win.audioFullTabId = (!win.standaloneAudioMode && AppController.audioPlayerView === "full")
            ? tabModel.activeTabId : -1;
        bottomDock.openTrack(tracks, startPath);
    }

    function openAudioPathInDock(audioPath: string): void {
        if (!audioPath)
            return;
        const m = tabModel.activeModel;
        const tracks = m ? m.mediaEntries("audio") : [];
        if (tracks && tracks.some(it => it.path === audioPath)) {
            openAudioTracksInExplorer(tracks, audioPath);
        } else {
            const name = audioPath.split("/").pop() || audioPath;
            openAudioTracksInExplorer([{
                path: audioPath,
                name: name,
                displayName: name,
                mimeType: "audio/mpeg",
                iconName: "audio-x-generic"
            }], audioPath);
        }
    }

    function openErrorDialog(message: string, onRetry: var): void {
        const body = String(message || "");
        if (typeof onRetry === "function") {
            confirmDialog.openConfirm(
                Tr.tr("err_title"),
                body,
                Tr.tr("btn_try_again"),
                false,
                () => Qt.callLater(onRetry)
            );
        } else {
            confirmDialog.openInfo(Tr.tr("err_title"), body);
        }
    }

    function openWrongArchivePasswordDialog(archivePath: string, onRetry: var): void {
        openErrorDialog(Tr.tr("archive_wrong_pass"), onRetry);
    }

    function openArchivePath(archivePath: string, secondary: bool): void {
        if (!archivePath)
            return;
        const uri = AppController.makeArchiveUri(archivePath);
        if (!AppController.archiveNeedsHeaderPassword(archivePath)) {
            if (secondary)
                win.openFolderSecondary(uri);
            else
                tabModel.navigate(uri);
            return;
        }
        inputDialog.openPasswordPrompt(
            Tr.tr("archive_pass_title"),
            Tr.arg1("archive_pass_sub", archivePath.split("/").pop() || ""),
            Tr.tr("btn_ok"),
            pw => {
                if (AppController.unlockArchiveHeader(archivePath, pw)) {
                    if (secondary)
                        win.openFolderSecondary(uri);
                    else
                        tabModel.navigate(uri);
                } else {
                    Qt.callLater(() => win.openWrongArchivePasswordDialog(archivePath, () => win.openArchivePath(archivePath, secondary)));
                }
            }
        );
    }

    function openArchiveEntryWithPrompt(arcPath: string, innerPath: string, entryName: string): void {
        const res = AppController.extractArchiveEntryToTemp(arcPath, innerPath);
        if (res.ok && res.tempPath) {
            win.openBuiltinViewerForPath(res.tempPath);
            return;
        }
        if (res.needsPassword) {
            inputDialog.openPasswordPrompt(
                Tr.tr("archive_pass_title"),
                Tr.arg1("archive_pass_sub", arcPath.split("/").pop() || ""),
                Tr.tr("btn_ok"),
                pw => {
                    AppController.setArchivePassword(arcPath, pw);
                    const retry = AppController.extractArchiveEntryToTemp(arcPath, innerPath);
                    if (retry.ok && retry.tempPath) {
                        win.openBuiltinViewerForPath(retry.tempPath);
                    } else if (retry.needsPassword) {
                        AppController.setArchivePassword(arcPath, "");
                        Qt.callLater(() => win.openWrongArchivePasswordDialog(arcPath, () => win.openArchiveEntryWithPrompt(arcPath, innerPath, entryName)));
                    } else {
                        win.openErrorDialog(retry.error || Tr.tr("err_extract_failed"), null);
                    }
                }
            );
            return;
        }
        win.openErrorDialog(res.error || Tr.tr("err_extract_failed"), null);
    }

    property bool inlineExtractActive: false
    property string inlineExtractArchivePath: ""
    property var inlineExtractInnerPaths: []
    property string inlineExtractReturnPath: ""
    property string inlineExtractSelectedFolder: ""

    function updateInlineExtractSelectedFolder(): void {
        if (!win.inlineExtractActive || !tabModel.activeModel) {
            win.inlineExtractSelectedFolder = "";
            bottomDock.inlineExtractTargetFolderName = "";
            return;
        }
        const m = tabModel.activeModel;
        const sel = m.selectedPaths();
        if (sel && sel.length === 1) {
            const idx = m.indexOfPath(sel[0]);
            if (idx >= 0) {
                const e = m.get(idx);
                if (e && e.isDir) {
                    win.inlineExtractSelectedFolder = String(e.path || sel[0]);
                    bottomDock.inlineExtractTargetFolderName = String(e.name || "");
                    return;
                }
            }
        }
        win.inlineExtractSelectedFolder = "";
        bottomDock.inlineExtractTargetFolderName = "";
    }

    function beginInlineExtract(archivePath: string, innerPaths: var): void {
        if (!archivePath)
            return;
        if (AppController.archiveNeedsExtractPassword(archivePath)) {
            inputDialog.openPasswordPrompt(
                Tr.tr("archive_pass_title"),
                Tr.arg1("archive_pass_sub", archivePath.split("/").pop() || ""),
                Tr.tr("btn_ok"),
                pw => {
                    if (AppController.unlockArchiveForExtract(archivePath, pw)) {
                        win.beginInlineExtract(archivePath, innerPaths);
                    } else {
                        Qt.callLater(() => win.openWrongArchivePasswordDialog(archivePath, () => win.beginInlineExtract(archivePath, innerPaths)));
                    }
                }
            );
            return;
        }
        inlineExtractReturnPath = AppController.isArchiveUri(tabModel.activePath) ? tabModel.activePath : "";
        inlineExtractSelectedFolder = "";
        bottomDock.inlineExtractTargetFolderName = "";
        inlineExtractArchivePath = archivePath;
        inlineExtractInnerPaths = innerPaths || [];
        inlineExtractActive = true;
        win.settingsOpen = false;
        if (mediaViewer.open)
            mediaViewer.close();
        if (textViewer.open && !textViewer.isDirty)
            textViewer.forceClose();

        const suggested = inlineExtractInnerPaths.length === 0
            ? AppController.archiveStemName(archivePath)
            : "";
        bottomDock.setPickerSuggestedText(suggested);

        const parentDir = AppController.parentDir(archivePath);
        if (parentDir && parentDir.length > 0)
            tabModel.navigate(parentDir);
    }

    function cancelInlineExtract(): void {
        const retPath = inlineExtractReturnPath;
        inlineExtractReturnPath = "";
        inlineExtractSelectedFolder = "";
        bottomDock.inlineExtractTargetFolderName = "";
        inlineExtractActive = false;
        inlineExtractArchivePath = "";
        inlineExtractInnerPaths = [];
        if (retPath && retPath.length > 0)
            tabModel.navigate(retPath);
    }

    function confirmInlineExtract(folderName: string): void {
        const arc = inlineExtractArchivePath;
        const inner = inlineExtractInnerPaths ? Array.from(inlineExtractInnerPaths) : [];
        if (!arc) {
            cancelInlineExtract();
            return;
        }
        let dest = "";
        if (inlineExtractSelectedFolder.length > 0) {
            dest = inlineExtractSelectedFolder;
        } else {
            const name = (folderName || "").trim();
            if (name.indexOf("/") >= 0) {
                win.openErrorDialog(Tr.tr("err_invalid_name_body"), null);
                return;
            }
            const base = tabModel.activePath.replace(/\/+$/, "") || "/";
            if (base === "trash:" || base === "recent:" || AppController.isArchiveUri(tabModel.activePath))
                return;
            dest = name.length > 0 ? ((base === "/" ? "/" : base + "/") + name) : base;
        }
        inlineExtractReturnPath = "";
        cancelInlineExtract();
        if (inner.length > 0)
            fileOps.extractArchiveEntries(arc, inner, dest);
        else
            fileOps.extractArchive(arc, dest);
    }

    function uniqueLocalKeepBoth(targetPath: string): string {
        const clean = targetPath.replace(/\/+$/, "");
        const slash = clean.lastIndexOf("/");
        const dir = slash <= 0 ? "/" : clean.substring(0, slash);
        const fileName = slash >= 0 ? clean.substring(slash + 1) : clean;
        const dot = fileName.lastIndexOf(".");
        const stem = dot > 0 ? fileName.substring(0, dot) : fileName;
        const ext = dot > 0 ? fileName.substring(dot) : "";
        for (let i = 1; i < 1000; ++i) {
            const cand = (dir === "/" ? "/" : dir + "/") + stem + " (" + i + ")" + ext;
            if (!AppController.fileExists(cand))
                return cand;
        }
        return clean + " (1)";
    }

    function handlePickerConfirm(textVal: string): void {
        if (win.winCfg.pickerMode === "save") {
            const name = textVal.trim();
            const base = tabModel.activePath.replace(/\/+$/, "") || "/";
            if (win.winCfg.pickerExtractMode) {
                if (name.indexOf("/") >= 0) {
                    win.openErrorDialog(Tr.tr("err_invalid_name_body"), null);
                    return;
                }
                const dest = name.length > 0 ? ((base === "/" ? "/" : base + "/") + name) : base;
                win.forceClosing = true;
                win.winCfg.completePicker([dest]);
                return;
            }
            if (name.length === 0 || name.indexOf("/") >= 0) {
                win.openErrorDialog(Tr.tr("err_invalid_name_body"), null);
                return;
            }
            const target = (base === "/" ? "/" : base + "/") + name;
            if (AppController.fileExists(target)) {
                conflictDialog.openLocalConflict(target, false, action => {
                    if (action === "overwrite") {
                        win.forceClosing = true;
                        win.winCfg.completePicker([target]);
                    } else if (action === "keepBoth") {
                        win.forceClosing = true;
                        win.winCfg.completePicker([win.uniqueLocalKeepBoth(target)]);
                    }
                });
                return;
            }
            win.forceClosing = true;
            win.winCfg.completePicker([target]);
            return;
        }

        if (win.winCfg.pickerMode === "open") {
            if (win.winCfg.pickerDirectory) {
                const m = tabModel.activeModel;
                const dirs = [];
                if (m) {
                    const sel = m.selectedPaths();
                    for (let i = 0; i < sel.length; ++i) {
                        const idx = m.indexOfPath(sel[i]);
                        if (idx >= 0 && m.get(idx).isDir)
                            dirs.push(sel[i]);
                    }
                }
                const out = dirs.length > 0 ? (win.winCfg.pickerMultiple ? dirs : [dirs[0]]) : [tabModel.activePath];
                win.forceClosing = true;
                win.winCfg.completePicker(out);
                return;
            }
            if (mediaViewer.open && mediaViewer.currentPath.length > 0) {
                win.forceClosing = true;
                win.winCfg.completePicker([mediaViewer.currentPath]);
                return;
            }
            if (textViewer.open && textViewer.filePath.length > 0) {
                win.forceClosing = true;
                win.winCfg.completePicker([textViewer.filePath]);
                return;
            }
            const m = tabModel.activeModel;
            if (!m)
                return;
            const sel = m.selectedPaths();
            const picked = [];
            for (let i = 0; i < sel.length; ++i) {
                const idx = m.indexOfPath(sel[i]);
                if (idx >= 0 && !m.get(idx).isDir)
                    picked.push(sel[i]);
            }
            if (picked.length > 0) {
                win.forceClosing = true;
                win.winCfg.completePicker(win.winCfg.pickerMultiple ? picked : [picked[0]]);
            }
        }
    }

    function flushSessionState(): void {
        if (win.winCfg.isPickerMode || win.standaloneMode || !AppController.saveSession)
            return;
        if (win.winCfg.startupPluginPageUri.length > 0 || win.winCfg.startupPluginViewerId.length > 0)
            return;
        const allTabs = tabModel.exportTabs();
        const filtered = [];
        let activeMapped = -1;
        for (let i = 0; i < allTabs.length; ++i) {
            const p = String((allTabs[i] && allTabs[i].path) || "");
            if (p.startsWith("plugin://"))
                continue;
            if (i === tabModel.activeIndex)
                activeMapped = filtered.length;
            filtered.push(allTabs[i]);
        }
        if (filtered.length === 0)
            return;
        if (activeMapped < 0 || activeMapped >= filtered.length)
            activeMapped = 0;
        AppController.saveSessionState(filtered, activeMapped);
    }

    onTargetStageChanged: {
        if (targetStage === shownStage) {
            if (stageSwapAnim.running)
                stageSwapAnim.stop();
            filesView.opacity = 1;
            stageHostTranslate.y = 0;
            return;
        }
        if (skipNextStageAnim || !Tokens.animationsEnabled) {
            skipNextStageAnim = false;
            shownStage = targetStage;
            filesView.opacity = 1;
            stageHostTranslate.y = 0;
            return;
        }
        stageSwapAnim.restart();
    }

    onTargetWorkspaceChanged: {
        if (targetWorkspace === shownWorkspace)
            return;
        if (!Tokens.animationsEnabled) {
            shownWorkspace = targetWorkspace;
            workspaceHost.opacity = 1;
            workspaceHostTranslate.y = 0;
            return;
        }
        workspaceSwapAnim.restart();
    }

    Timer {
        id: sessionSaveTimer

        interval: 400
        repeat: false
        onTriggered: win.flushSessionState()
    }

    SequentialAnimation {
        id: stageSwapAnim

        NumberAnimation {
            target: filesView
            property: "opacity"
            to: 0
            duration: 80
            easing.type: Easing.InCubic
        }
        ScriptAction {
            script: {
                win.shownStage = win.targetStage;
                stageHostTranslate.y = win.shownStage === "folder" ? -12 : 16;
            }
        }
        ParallelAnimation {
            NumberAnimation {
                target: filesView
                property: "opacity"
                to: 1
                duration: 135
                easing.type: Easing.OutCubic
            }
            NumberAnimation {
                target: stageHostTranslate
                property: "y"
                to: 0
                duration: 150
                easing.type: Easing.OutCubic
            }
        }
    }

    SequentialAnimation {
        id: workspaceSwapAnim

        NumberAnimation {
            target: workspaceHost
            property: "opacity"
            to: 0
            duration: 80
            easing.type: Easing.InCubic
        }
        ScriptAction {
            script: {
                win.shownWorkspace = win.targetWorkspace;
                workspaceHostTranslate.y = win.shownWorkspace === "settings" ? 16 : -12;
            }
        }
        ParallelAnimation {
            NumberAnimation {
                target: workspaceHost
                property: "opacity"
                to: 1
                duration: 135
                easing.type: Easing.OutCubic
            }
            NumberAnimation {
                target: workspaceHostTranslate
                property: "y"
                to: 0
                duration: 150
                easing.type: Easing.OutCubic
            }
        }
    }

    function updateBlurRegion(): void {
        const cornerR = (!win.fullscreenActive && win.frameless && win.visibility === Window.Windowed)
            ? Tokens.rounding.large : 0;
        AppController.applyWindowBlur(win, AppController.transparencyEnabled, Math.round(cornerR));
    }

    function wakeFsHud(px: real, py: real): void {
        if (!fullscreenActive)
            return;
        if (px < 0 || py < 0 || lastFsMouseX < 0 || Math.abs(px - lastFsMouseX) > 2 || Math.abs(py - lastFsMouseY) > 2) {
            lastFsMouseX = px;
            lastFsMouseY = py;
            fsHudActive = true;
            fsHudTimer.restart();
        }
    }

    function withLeaveViewerGuard(action: var): void {
        if (win.pluginViewerOpen && pluginViewerHost.item) {
            // qmllint disable missing-property
            if (typeof pluginViewerHost.item.requestClose === "function") {
                pluginViewerHost.item.requestClose(() => {
                    if (!win.standalonePluginViewerMode)
                        win.forceClosePluginViewerState();
                    if (mediaViewer.open && !win.standaloneMediaMode)
                        mediaViewer.close();
                    if (action)
                        action();
                });
                return;
            }
            // qmllint enable missing-property
        }
        if (win.pluginPageOpen && pluginPageHost.item) {
            // qmllint disable missing-property
            if (typeof pluginPageHost.item.requestClose === "function") {
                pluginPageHost.item.requestClose(() => {
                    if (!win.standalonePluginPageMode)
                        win.forceClosePluginPageState();
                    if (action)
                        action();
                });
                return;
            }
            // qmllint enable missing-property
        }
        if (textViewer.open && textViewer.isDirty) {
            textViewer.requestClose(() => {
                if (mediaViewer.open && !win.standaloneMediaMode)
                    mediaViewer.close();
                if (action)
                    action();
            });
            return;
        }
        if (mediaViewer.open && !win.standaloneMediaMode)
            mediaViewer.close();
        if (textViewer.open && !win.standaloneTextMode)
            textViewer.forceClose();
        if (win.pluginViewerOpen && !win.standalonePluginViewerMode)
            win.forceClosePluginViewerState();
        if (win.pluginPageOpen && !win.standalonePluginPageMode)
            win.forceClosePluginPageState();
        if (win.builtInTerminalOpen) {
            if (builtInTerminalLoader.item) {
                // qmllint disable missing-property
                builtInTerminalLoader.item.closeTerminal();
                // qmllint enable missing-property
            }
            win.builtInTerminalOpen = false;
            win.builtInTerminalPendingDir = "";
        }
        if (bottomDock.musicOpen && AppController.audioPlayerView === "full" && !win.standaloneAudioMode && win.audioFullTabId === tabModel.activeTabId) {
            bottomDock.stopMusic();
            win.audioFullTabId = -1;
        }
        if (action)
            action();
    }

    function syncTabViewerState(): void {
        if (win.standaloneMode)
            return;
        const nextId = tabModel.activeTabId;
        const prevId = win.trackedTabId;
        if (prevId > 0 && prevId === nextId)
            return;

        const nextStates = Object.assign({}, win.tabViewerStates);
        let leftVideo = false;
        if (prevId > 0) {
            leftVideo = mediaViewer.open && mediaViewer.isVideo;
            let snap = null;
            if (win.pluginPageOpen) {
                let ps = {};
                if (pluginPageHost.item) {
                    // qmllint disable missing-property
                    if (typeof pluginPageHost.item.captureState === "function")
                        ps = pluginPageHost.item.captureState() || ({});
                    if (typeof pluginPageHost.item.suspend === "function")
                        pluginPageHost.item.suspend();
                    // qmllint enable missing-property
                }
                ps.kind = "plugin_page";
                ps.uri = win.pluginPageUri;
                ps.inline = !tabModel.activeIsPluginTab;
                ps.params = win.pluginPageParams;
                snap = ps;
                win.pluginPageOpen = false;
            } else if (win.pluginViewerOpen) {
                let vs = {};
                if (pluginViewerHost.item) {
                    // qmllint disable missing-property
                    if (typeof pluginViewerHost.item.captureState === "function")
                        vs = pluginViewerHost.item.captureState() || ({});
                    if (typeof pluginViewerHost.item.suspend === "function")
                        pluginViewerHost.item.suspend();
                    // qmllint enable missing-property
                }
                vs.kind = "plugin_viewer";
                vs.viewerKey = win.pluginViewerKey;
                vs.filePath = win.pluginViewerFilePath;
                snap = vs;
                win.pluginViewerOpen = false;
            } else {
                snap = mediaViewer.open ? mediaViewer.captureState()
                    : (textViewer.open ? textViewer.captureState() : null);
            }
            if (!snap && AppController.audioPlayerView === "full" && !win.standaloneAudioMode
                    && bottomDock.musicOpen && win.audioFullTabId === prevId) {
                const audioSnap = bottomDock.captureAudioState();
                if (audioSnap) {
                    audioSnap.kind = "audio";
                    snap = audioSnap;
                }
                bottomDock.suspendAudio();
                win.audioFullTabId = -1;
            }
            if (snap)
                nextStates[String(prevId)] = snap;
            else
                delete nextStates[String(prevId)];
            mediaViewer.suspend();
            textViewer.suspend();
            if (win.builtInTerminalOpen) {
                if (builtInTerminalLoader.item) {
                    // qmllint disable missing-property
                    builtInTerminalLoader.item.closeTerminal();
                    // qmllint enable missing-property
                }
                win.builtInTerminalOpen = false;
                win.builtInTerminalPendingDir = "";
            }
        } else {
            mediaViewer.close();
            textViewer.forceClose();
            win.forceClosePluginViewerState();
            win.forceClosePluginPageState();
        }

        win.tabViewerStates = nextStates;
        win.trackedTabId = nextId;

        if (nextId > 0) {
            const incoming = nextStates[String(nextId)] || null;
            if (incoming && incoming.kind === "plugin_page") {
                win.openPluginPageInCurrentHost(String(incoming.uri || tabModel.activePath), incoming.params || ({}), incoming);
            } else if (incoming && incoming.kind === "plugin_viewer" && AppController.windowMode !== "multi") {
                win.openPluginViewerInCurrentTab(String(incoming.viewerKey || ""), String(incoming.filePath || ""), incoming);
            } else if (tabModel.activeIsPluginTab) {
                win.openPluginPageInCurrentHost(tabModel.activePath, ({}), null);
            } else if (incoming && incoming.kind === "media" && AppController.windowMode !== "multi") {
                mediaViewer.restoreState(Object.assign({ fromTabSwitch: true }, incoming));
                if (!mediaViewer.isVideo && leftVideo)
                    bottomDock.fadeInAfterVideo();
            } else if (incoming && incoming.kind === "text" && AppController.windowMode !== "multi") {
                if (leftVideo)
                    bottomDock.fadeInAfterVideo();
                textViewer.restoreState(incoming);
            } else if (incoming && incoming.kind === "audio" && AppController.audioPlayerView === "full" && AppController.windowMode !== "multi") {
                win.audioFullTabId = nextId;
                bottomDock.restoreAudioState(Object.assign({ fromTabSwitch: true }, incoming));
            } else if (leftVideo) {
                bottomDock.fadeInAfterVideo();
            }
        } else if (leftVideo) {
            bottomDock.fadeInAfterVideo();
        }
    }

    function requestCloseTab(idx: int): void {
        if (idx < 0 || idx >= tabModel.count)
            return;
        const tid = tabModel.tabIdAt(idx);
        const cleanupAudio = () => {
            if (tid === win.audioFullTabId) {
                win.audioFullTabId = -1;
                bottomDock.stopMusic();
            }
        };
        if (idx === tabModel.activeIndex) {
            if (win.pluginViewerOpen && pluginViewerHost.item) {
                // qmllint disable missing-property
                if (typeof pluginViewerHost.item.requestClose === "function") {
                    pluginViewerHost.item.requestClose(() => {
                        win.forceClosePluginViewerState();
                        cleanupAudio();
                        tabModel.closeTab(idx);
                    });
                    return;
                }
                // qmllint enable missing-property
            }
            if (textViewer.open && textViewer.isDirty) {
                textViewer.requestClose(() => { cleanupAudio(); tabModel.closeTab(idx); });
                return;
            }
        } else {
            const st = win.tabViewerStates[String(tid)] || null;
            if (st && (st.kind === "text" || st.kind === "plugin_viewer") && st.editing && st.docModified) {
                confirmDialog.openConfirm(
                    Tr.tr("dlg_unsaved_title"),
                    Tr.arg1("dlg_unsaved_exit_body", st.fileName || ""),
                    Tr.tr("dlg_unsaved_exit_btn"),
                    true,
                    () => { cleanupAudio(); tabModel.closeTab(idx); }
                );
                return;
            }
        }
        cleanupAudio();
        tabModel.closeTab(idx);
    }

    function findDirtyTextTabIndex(): int {
        if (textViewer.open && textViewer.isDirty)
            return tabModel.activeIndex;
        if (win.pluginViewerOpen && pluginViewerHost.item) {
            // qmllint disable missing-property
            if (pluginViewerHost.item.isDirty)
                return tabModel.activeIndex;
            // qmllint enable missing-property
        }
        for (let i = 0; i < tabModel.count; ++i) {
            const tid = tabModel.tabIdAt(i);
            const st = win.tabViewerStates[String(tid)] || null;
            if (st && (st.kind === "text" || st.kind === "plugin_viewer") && st.editing && st.docModified)
                return i;
        }
        return -1;
    }

    function navigateAndRevealFile(filePath: string): void {
        if (!filePath)
            return;
        win.withLeaveViewerGuard(() => {
            win.standaloneMediaMode = false;
            win.standaloneTextMode = false;
            win.standaloneAudioMode = false;
            win.standalonePluginViewerMode = false;
            win.standalonePluginPageMode = false;
            win.winCfg.windowRole = "explorer";
            win.settingsOpen = false;
            const dir = AppController.parentDir(filePath);
            if (tabModel.count === 0)
                tabModel.addTab((dir && dir.length > 0) ? dir : AppController.homePath(), true);
            else if (dir && dir.length > 0 && dir !== tabModel.activePath)
                tabModel.navigate(dir);
            folderView.revealPath(filePath);
        });
    }

    function openBuiltinViewerForPath(filePath: string): void {
        if (!filePath)
            return;
        if (!win.winCfg.isPickerMode && AppController.windowMode === "multi" && !win.standaloneMode) {
            if (AppController.isVisualMediaFile(filePath))
                AppController.openInSeparateWindow("media", filePath, {});
            else if (AppController.isAudioMediaFile(filePath))
                AppController.openInSeparateWindow("audio", filePath, {});
            else if (AppController.isTextFile(filePath))
                AppController.openInSeparateWindow("text", filePath, {});
            return;
        }
        win.withLeaveViewerGuard(() => {
            win.settingsOpen = false;
            if (AppController.isVisualMediaFile(filePath)) {
                const m = tabModel.activeModel;
                const items = m ? m.mediaEntries("visual") : [];
                if (items && items.some(it => it.path === filePath)) {
                    mediaViewer.openItem(items, filePath);
                } else {
                    const low = filePath.toLowerCase();
                    const isVid = low.endsWith(".mp4") || low.endsWith(".mkv") || low.endsWith(".webm")
                        || low.endsWith(".mov") || low.endsWith(".avi") || low.endsWith(".m4v")
                        || low.endsWith(".wmv") || low.endsWith(".flv");
                    mediaViewer.openItem([{
                        path: filePath,
                        name: filePath.split("/").pop(),
                        displayName: filePath.split("/").pop(),
                        mimeType: isVid ? "video/mp4" : "image/png",
                        iconName: isVid ? "video-x-generic" : "image-x-generic",
                        isVideo: isVid
                    }], filePath);
                }
            } else if (AppController.isAudioMediaFile(filePath)) {
                win.openAudioPathInDock(filePath);
            } else if (AppController.isTextFile(filePath)) {
                textViewer.openFile(filePath);
            }
        });
    }

    Timer {
        id: fsHudTimer
        interval: 2200
        onTriggered: win.fsHudActive = false
    }

    onFullscreenActiveChanged: {
        fsPointReady = false;
        if (fullscreenActive) {
            lastFsMouseX = -1;
            lastFsMouseY = -1;
            fsHudActive = true;
            fsHudTimer.restart();
        } else {
            fsHudTimer.stop();
            fsHudActive = false;
        }
        updateBlurRegion();
    }

    onFramelessChanged: updateBlurRegion()
    onVisibilityChanged: updateBlurRegion()
    onActiveChanged: {
        if (active) {
            AppController.markWindowActivated(win);
            bottomDock.hasOtherExplorer = AppController.hasOtherExplorerWindow(win.winCfg.windowInstanceId);
        }
    }
    onStandaloneModeChanged: bottomDock.hasOtherExplorer = AppController.hasOtherExplorerWindow(win.winCfg.windowInstanceId)

    Timer {
        id: videoHandoffTimer

        interval: 2500
        repeat: false
        onTriggered: win.completeVideoHandoff()
    }

    Timer {
        id: audioHandoffTimer

        interval: 2500
        repeat: false
        onTriggered: win.completeAudioHandoff()
    }

    onSettingsOpenChanged: {
        if (settingsOpen)
            mediaViewer.pauseVideo();
    }

    Timer {
        id: cornerNoticeTimer

        interval: 2400
        repeat: false
        onTriggered: win.cornerNoticeText = ""
    }

    onClosing: close => {
        if (win.forceClosing) {
            AppController.unregisterWindow(win);
            return;
        }
        if (win.winCfg.isPickerMode) {
            close.accepted = false;
            win.forceClosing = true;
            win.winCfg.cancelPicker();
            return;
        }
        const dirtyIdx = win.findDirtyTextTabIndex();
        if (dirtyIdx >= 0) {
            close.accepted = false;
            if (dirtyIdx !== tabModel.activeIndex)
                tabModel.activeIndex = dirtyIdx;
            Qt.callLater(() => {
                if (win.pluginViewerOpen && pluginViewerHost.item) {
                    // qmllint disable missing-property
                    if (typeof pluginViewerHost.item.requestClose === "function") {
                        pluginViewerHost.item.requestClose(() => {
                            win.forceClosing = true;
                            win.close();
                        });
                        return;
                    }
                    // qmllint enable missing-property
                }
                textViewer.requestClose(() => {
                    win.forceClosing = true;
                    win.close();
                });
            });
            return;
        }
        if (win.winCfg.windowRole === "explorer") {
            if (AppController.windowMode === "balanced" && AppController.hasOtherExplorerWindow(win.winCfg.windowInstanceId)) {
                if (!win.closingViaLastTab)
                    AppController.sendTabsToOtherExplorer(win.exportTabsWithViewerStates(), win.winCfg.windowInstanceId);
                if (bottomDock.musicOpen) {
                    const ast = bottomDock.captureAudioState();
                    if (ast)
                        AppController.sendAudioToOtherExplorer(ast, win.winCfg.windowInstanceId);
                    bottomDock.stopMusic();
                }
            } else {
                win.flushSessionState();
                if (bottomDock.musicOpen)
                    bottomDock.stopMusic();
            }
        } else if (win.standaloneMediaMode && mediaViewer.isVideo && AppController.resumeAudioAfterVideo) {
            AppController.resumeMusicInOtherWindows(win.winCfg.windowInstanceId);
        }
        AppController.unregisterWindow(win);
    }

    Connections {
        target: AppController

        function onSettingsChanged(): void {
            win.updateBlurRegion();
        }
    }

    Connections {
        target: Tokens.rounding

        function onValuesChanged(): void {
            win.updateBlurRegion();
        }
    }

    function runDumpAction(action: string): void {
        if (!action)
            return;
        if (action === "settings") {
            win.settingsOpen = true;
            return;
        }
        if (action === "settings_dark") {
            AppController.themeMode = "dark";
            win.settingsOpen = true;
            return;
        }
        if (action === "settings_light") {
            AppController.themeMode = "light";
            win.settingsOpen = true;
            return;
        }
        if (action === "places_settings") {
            win.settingsOpen = true;
            settingsPage.openSubPage("places");
            return;
        }
        if (action === "plugins_settings") {
            win.settingsOpen = true;
            settingsPage.openSubPage("plugins");
            return;
        }
        if (action === "terminal_settings") {
            win.settingsOpen = true;
            if (settingsPage.item)
                settingsPage.item.openPluginSettings("dev.nest.terminal");
            else
                settingsPage._pendingSubPage = "plugins:dev.nest.terminal";
            return;
        }
        if (action === "list_view") {
            tabModel.activeViewMode = "list";
            return;
        }
        if (action === "many_tabs") {
            for (let i = 0; i < 7; ++i)
                tabModel.addTab(AppController.homePath(), false);
            return;
        }
        if (action === "recent_view") {
            tabModel.navigate("recent:///");
            return;
        }
        if (action === "light_transparent") {
            AppController.themeMode = "light";
            AppController.transparencyEnabled = true;
            AppController.showWindowControls = false;
            if (tabModel.activeModel && tabModel.activeModel.count > 0)
                tabModel.activeModel.selectOnly(0);
            return;
        }
        if (action === "window_controls") {
            AppController.themeMode = "light";
            AppController.transparencyEnabled = true;
            AppController.showWindowControls = true;
            if (tabModel.activeModel && tabModel.activeModel.count > 0)
                tabModel.activeModel.selectOnly(0);
            return;
        }
        if (action === "list_notype") {
            tabModel.activeViewMode = "list";
            AppController.showFileTypeColumn = false;
            return;
        }
        if (action === "grid_scroll") {
            tabModel.activeViewMode = "grid";
            dumpActionTimer.mode = "grid_scroll";
            dumpActionTimer.restart();
            return;
        }
        if (action === "hidden_grid") {
            if (tabModel.activeModel)
                tabModel.activeModel.showHidden = true;
            tabModel.activeViewMode = "grid";
            return;
        }
        if (action === "trash_sel") {
            tabModel.navigate("trash:///");
            dumpActionTimer.mode = "trash_sel";
            dumpActionTimer.restart();
            return;
        }
        if (action === "corner_notice") {
            win.showCornerNotice(Tr.arg1("toast_pasted", "2"));
            return;
        }
        const sep = action.indexOf(":");
        const cmd = sep >= 0 ? action.substring(0, sep) : action;
        const target = sep >= 0 ? action.substring(sep + 1) : "";
        if (cmd === "props") {
            propertiesDialog.openForPaths([target || AppController.homePath()]);
            return;
        }
        if (cmd === "trash_music") {
            tabModel.navigate("trash:///");
            if (target)
                win.openAudioPathInDock(target);
            return;
        }
        if (cmd === "photo" || cmd === "photo_zoom" || cmd === "video" || cmd === "video_paused"
                || cmd === "fullscreen" || cmd === "fullscreen_idle" || cmd === "fullscreen_video"
                || cmd === "fullscreen_video_mid" || cmd === "fullscreen_video_dark"
                || cmd === "fullscreen_video_light" || cmd === "standalone") {
            if (cmd === "fullscreen_video_dark")
                AppController.themeMode = "dark";
            else if (cmd === "fullscreen_video_light")
                AppController.themeMode = "light";
            const isVid = (cmd === "video" || cmd === "video_paused"
                || cmd === "fullscreen_video" || cmd === "fullscreen_video_mid"
                || cmd === "fullscreen_video_dark" || cmd === "fullscreen_video_light"
                || target.toLowerCase().endsWith(".mp4") || target.toLowerCase().endsWith(".mkv")
                || target.toLowerCase().endsWith(".webm"));
            const m = tabModel.activeModel;
            const items = m ? m.mediaEntries("visual") : [];
            const list = (items && items.length > 0 && items.some(it => it.path === target))
                ? items
                : [{
                    path: target,
                    name: target.split("/").pop(),
                    displayName: target.split("/").pop(),
                    mimeType: isVid ? "video/mp4" : "image/png",
                    iconName: isVid ? "video-x-generic" : "image-x-generic",
                    isVideo: isVid
                }];
            if (cmd === "standalone")
                win.standaloneMediaMode = true;
            mediaViewer.openItem(list, target);
            if (cmd === "photo_zoom") {
                mediaViewer.zoom = 2.0;
                mediaViewer.clampPan(2.0);
            } else if (cmd === "fullscreen" || cmd === "fullscreen_idle" || cmd === "fullscreen_video"
                    || cmd === "fullscreen_video_mid" || cmd === "fullscreen_video_dark" || cmd === "fullscreen_video_light") {
                mediaViewer.toggleFullscreen();
                if (cmd === "fullscreen_idle") {
                    fsHudTimer.stop();
                    win.fsHudActive = false;
                } else {
                    win.wakeFsHud(-1, -1);
                }
            }
            if (cmd === "video_paused" || cmd === "fullscreen_video_mid" || cmd === "fullscreen_idle"
                    || cmd === "fullscreen_video_dark" || cmd === "fullscreen_video_light") {
                dumpActionTimer.mode = cmd;
                dumpActionTimer.restart();
            }
        } else if (cmd === "text" || cmd === "text_edit" || cmd === "md_ctx") {
            textViewer.openFile(target);
            if (cmd === "text_edit") {
                textViewer.startEditing();
                textViewer.openSearch();
            } else if (cmd === "md_ctx") {
                dumpActionTimer.mode = "md_ctx";
                dumpActionTimer.restart();
            }
        } else if (cmd === "openwith") {
            openWithDialog.openForPaths([target]);
        } else if (cmd === "music" || cmd === "music_narrow") {
            if (cmd === "music_narrow") {
                win.width = 740;
                win.height = 520;
            }
            const m = tabModel.activeModel;
            const tracks = m ? m.mediaEntries("audio") : [];
            const list = (tracks && tracks.length > 0 && tracks.some(it => it.path === target))
                ? tracks
                : [{
                    path: target,
                    name: target.split("/").pop(),
                    displayName: target.split("/").pop(),
                    mimeType: "audio/mpeg",
                    iconName: "audio-x-generic"
                }];
            bottomDock.openTrack(list, target);
            win.audioFullTabId = (!win.standaloneAudioMode && AppController.audioPlayerView === "full")
                ? tabModel.activeTabId : -1;
        } else if (cmd === "clipboard") {
            AppController.copyToClipboard([target], false);
        } else if (cmd === "clipboard_music") {
            const parts = target.split("|");
            if (parts.length >= 2) {
                AppController.copyToClipboard([parts[0]], false);
                win.openAudioPathInDock(parts[1]);
            }
        } else if (cmd === "photo_music") {
            const parts = target.split("|");
            if (parts.length >= 2) {
                win.openAudioPathInDock(parts[1]);
                win.openBuiltinViewerForPath(parts[0]);
            }
        } else if (cmd === "compress_dialog") {
            compressDialog.openForPaths([target], AppController.parentDir(target));
        } else if (cmd === "archive_view") {
            win.openArchivePath(target, false);
        } else if (cmd === "plugin_page") {
            win.openPluginPageInCurrentHost(target, ({}), null);
        } else if (cmd === "plugin_viewer") {
            const pipe = target.indexOf("|");
            if (pipe > 0)
                win.openPluginViewerInCurrentTab(target.substring(0, pipe), target.substring(pipe + 1), null);
        } else if (cmd === "inline_extract") {
            win.beginInlineExtract(target, []);
        }
    }

    Timer {
        id: dumpActionTimer

        property string mode: ""
        interval: 450
        onTriggered: {
            if (mode === "video_paused") {
                if (mediaViewer.videoDuration > 0)
                    mediaViewer.seekToMs(Math.round(mediaViewer.videoDuration * 0.45));
                mediaViewer.pauseVideo();
            } else if (mode === "fullscreen_video_mid" || mode === "fullscreen_video_dark" || mode === "fullscreen_video_light") {
                if (mediaViewer.videoDuration > 0)
                    mediaViewer.seekToMs(Math.round(mediaViewer.videoDuration * 0.45));
                win.wakeFsHud(-1, -1);
            } else if (mode === "fullscreen_idle") {
                fsHudTimer.stop();
                win.fsHudActive = false;
            } else if (mode === "grid_scroll") {
                folderView.scrollToOffset(320);
            } else if (mode === "trash_sel") {
                if (tabModel.activeModel && tabModel.activeModel.count > 0)
                    tabModel.activeModel.selectOnly(0);
            }
        }
    }

    width: win.winCfg.isPickerMode ? 880 : 1120
    height: win.winCfg.isPickerMode ? 560 : 680
    minimumWidth: 680
    minimumHeight: 460
    visible: false
    color: "transparent"
    flags: (win.winCfg.isPickerMode && AppController.nativeTilingWm && AppController.pickerWindowMode === "floating")
        ? Qt.Dialog
        : (frameless ? (Qt.Window | Qt.FramelessWindowHint) : Qt.Window)
    title: {
        if (win.winCfg.isPickerMode && win.winCfg.pickerTitle.length > 0)
            return win.winCfg.pickerTitle;
        if (win.winCfg.pickerMode === "save")
            return win.winCfg.pickerExtractMode ? Tr.tr("picker_extract_title") : Tr.tr("picker_save_title");
        if (win.winCfg.pickerMode === "open")
            return win.winCfg.pickerDirectory ? Tr.tr("picker_open_folder_title") : Tr.tr("picker_open_title");
        if (win.winCfg.startupWindowTitle.length > 0)
            return win.winCfg.startupWindowTitle;
        if (win.pluginPageOpen && win.pluginPageTitle.length > 0)
            return win.standalonePluginPageMode ? win.pluginPageTitle : (win.pluginPageTitle + " — nest");
        if (win.pluginViewerOpen && win.pluginViewerFilePath.length > 0)
            return (win.pluginViewerFilePath.split("/").pop() || "nest") + " — nest";
        return (tabModel.activeTitle || "nest") + " — nest";
    }

    Component.onCompleted: {
        if (win.winCfg.isPickerMode) {
            width = 880;
            height = 560;
            applyFilterExtensionsToActiveModel();
        } else if (!AppController.nativeTilingWm) {
            width = AppController.windowWidth;
            height = AppController.windowHeight;
        }
        updateBlurRegion();
        const tabSt = win.winCfg.startupTabState;
        if (win.winCfg.startupPluginViewerId.length > 0 && win.winCfg.startupPluginFilePath.length > 0) {
            win.openPluginViewerInCurrentTab(win.winCfg.startupPluginViewerId, win.winCfg.startupPluginFilePath,
                (tabSt && tabSt.filePath) ? tabSt : null);
        } else if (win.winCfg.startupPluginPageUri.length > 0) {
            win.openPluginPageInCurrentHost(win.winCfg.startupPluginPageUri, tabSt || ({}),
                (tabSt && tabSt.kind === "plugin_page") ? tabSt : null);
        } else if (win.winCfg.startupMediaPath.length > 0) {
            if (tabSt && tabSt.playlist) {
                const mediaSt = tabSt.kind ? tabSt : Object.assign({ kind: "media" }, tabSt);
                mediaViewer.restoreState(mediaSt);
                if (typeof tabSt.volume === "number")
                    AppController.mediaVolume = Colours.clamp(tabSt.volume, 0.0, 1.0);
                if (typeof tabSt.rate === "number")
                    mediaViewer.videoRate = tabSt.rate;
            }
            if (!mediaViewer.open) {
                const p = win.winCfg.startupMediaPath;
                const name = p.split("/").pop();
                const low = p.toLowerCase();
                const isVid = low.endsWith(".mp4") || low.endsWith(".mkv") || low.endsWith(".webm")
                    || low.endsWith(".mov") || low.endsWith(".avi") || low.endsWith(".m4v")
                    || low.endsWith(".wmv") || low.endsWith(".flv");
                mediaViewer.openAt([{
                    path: p,
                    name: name,
                    displayName: name,
                    mimeType: isVid ? "video/mp4" : "image/png",
                    iconName: isVid ? "video-x-generic" : "image-x-generic",
                    isVideo: isVid
                }], 0, win.winCfg.startupMediaPosMs, win.winCfg.startupMediaMuted);
            }
        } else if (win.winCfg.startupTextPath.length > 0) {
            if (tabSt && tabSt.filePath)
                textViewer.restoreState(tabSt);
            else
                textViewer.openFile(win.winCfg.startupTextPath);
        } else if (win.winCfg.startupAudioPath.length > 0) {
            if (win.standaloneAudioMode && tabSt && tabSt.currentPath) {
                win.pendingStartupAudio = "";
                bottomDock.restoreAudioState(tabSt);
            } else {
                openAudioPathInDock(win.winCfg.startupAudioPath);
            }
        } else if (!win.standaloneMode && tabSt && tabSt.kind) {
            const tid = tabModel.activeTabId;
            if (tid > 0) {
                const next = Object.assign({}, win.tabViewerStates);
                next[String(tid)] = tabSt;
                win.tabViewerStates = next;
                win.trackedTabId = tid;
            }
            if (tabSt.kind === "plugin_page") {
                win.openPluginPageInCurrentHost(String(tabSt.uri || tabModel.activePath), tabSt.params || ({}), tabSt);
            } else if (tabSt.kind === "plugin_viewer") {
                win.openPluginViewerInCurrentTab(String(tabSt.viewerKey || ""), String(tabSt.filePath || ""), tabSt);
            } else if (tabSt.kind === "media") {
                mediaViewer.restoreState(tabSt);
            } else if (tabSt.kind === "text") {
                textViewer.restoreState(tabSt);
            } else if (tabSt.kind === "audio" && AppController.audioPlayerView === "full") {
                win.audioFullTabId = tid;
                bottomDock.restoreAudioState(tabSt);
            }
        } else if (!win.standaloneMode && tabModel.activeIsPluginTab) {
            win.openPluginPageInCurrentHost(tabModel.activePath, ({}), null);
        } else if (win.winCfg.startupPropertiesPaths && win.winCfg.startupPropertiesPaths.length > 0) {
            const propsList = win.winCfg.startupPropertiesPaths;
            Qt.callLater(() => propertiesDialog.openForPaths(propsList));
        } else if (win.winCfg.startupRevealPaths && win.winCfg.startupRevealPaths.length > 0) {
            const firstReveal = win.winCfg.startupRevealPaths[0];
            Qt.callLater(() => folderView.revealPath(firstReveal));
        } else if (tabSt && tabSt._revealPath) {
            const revP = String(tabSt._revealPath);
            Qt.callLater(() => folderView.revealPath(revP));
        }
        bottomDock.hasOtherExplorer = AppController.hasOtherExplorerWindow(win.winCfg.windowInstanceId);
        win.skipNextStageAnim = false;
    }

    onWidthChanged: {
        if (!win.winCfg.isPickerMode && frameless && visibility === Window.Windowed)
            winSaveTimer.restart();
        updateBlurRegion();
    }
    onHeightChanged: {
        if (!win.winCfg.isPickerMode && frameless && visibility === Window.Windowed)
            winSaveTimer.restart();
        updateBlurRegion();
    }

    Timer {
        id: winSaveTimer
        interval: 350
        onTriggered: {
            if (!win.winCfg.isPickerMode && win.frameless && win.visibility === Window.Windowed) {
                AppController.windowWidth = win.width;
                AppController.windowHeight = win.height;
            }
        }
    }

    TabModel {
        id: tabModel

        defaultViewMode: AppController.defaultViewMode
        defaultShowHidden: AppController.showHidden
        defaultFoldersFirst: AppController.foldersFirst
        smartViewEnabled: AppController.smartViewEnabled
        showFileExtensions: AppController.showFileExtensions
        singleTabOnly: !AppController.showTabBar

        onViewPreferenceChanged: mode => AppController.defaultViewMode = mode
        onCountChanged: sessionSaveTimer.restart()
        onActiveTabChanged: {
            win.syncTabViewerState();
            win.applyFilterExtensionsToActiveModel();
            sessionSaveTimer.restart();
        }
        onActiveStateChanged: sessionSaveTimer.restart()
        onActivePathNavigated: {
            if ((win.winCfg.isPickerMode || win.inlineExtractActive) && tabModel.activePath === "trash:///") {
                Qt.callLater(() => tabModel.navigate(AppController.homePath()));
                return;
            }
            if (!win.standaloneMediaMode && mediaViewer.open) {
                const wasVidNav = mediaViewer.isVideo;
                mediaViewer.close();
                if (wasVidNav)
                    bottomDock.fadeInAfterVideo();
            }
            if (!win.standaloneTextMode && textViewer.open && !textViewer.isDirty)
                textViewer.forceClose();
            if (!win.standalonePluginViewerMode && win.pluginViewerOpen)
                win.closePluginViewer();
            if (!win.standalonePluginPageMode && win.pluginPageOpen && !tabModel.activeIsPluginTab)
                win.closePluginPage();
            const tid = tabModel.activeTabId;
            if (tid > 0 && win.tabViewerStates[String(tid)]) {
                const next = Object.assign({}, win.tabViewerStates);
                delete next[String(tid)];
                win.tabViewerStates = next;
            }
        }
        onTabClosed: tabId => {
            if (win.tabViewerStates[String(tabId)]) {
                const next = Object.assign({}, win.tabViewerStates);
                delete next[String(tabId)];
                win.tabViewerStates = next;
            }
            if (win.trackedTabId === tabId)
                win.trackedTabId = -1;
            AppController.trimMemory();
        }

        Component.onCompleted: {
            const initial = win.winCfg.startupPaths;
            if (initial && initial.length > 0) {
                for (let i = 0; i < initial.length; ++i)
                    addTab(initial[i], i === 0);
            } else if (!win.winCfg.isPickerMode && !win.standaloneMode && win.winCfg.startupAudioPath.length === 0 && AppController.saveSession) {
                const st = AppController.loadSessionState();
                if (st && st.tabs && st.tabs.length > 0) {
                    restoreTabs(st.tabs, st.activeIndex || 0);
                    // Wait until plugin metadata loaded; restore plugin tab viewer states on next tick
                } else {
                    addTab(AppController.homePath(), true);
                }
            } else if (!win.standaloneMode) {
                addTab(AppController.homePath(), true);
            }
            if (win.winCfg.startupViewMode && win.winCfg.startupViewMode.length > 0)
                setActiveViewMode(win.winCfg.startupViewMode);
        }

        onLastTabCloseRequested: {
            win.closingViaLastTab = true;
            win.close();
        }
    }

    PlacesModel {
        id: placesModel

        Component.onCompleted: placesModel.setFileOpsManager(fileOps)
        onDriveMounted: mountPoint => tabModel.navigate(mountPoint)
        onDriveError: msg => win.openErrorDialog(msg, null)
        onToastMessage: msg => win.showCornerNotice(msg)
        onFormatFinished: (ok, msg) => {
            if (!ok && msg)
                win.openErrorDialog(msg, null);
        }
    }

    FileOpsManager {
        id: fileOps

        onToastMessage: msg => win.showCornerNotice(msg)
        onErrorMessage: (h, b) => {
            tabModel.clearHiddenPathsInAllTabs();
            const body = (b && b.length > 0 && b !== h) ? (h + "\n" + b) : (b || h);
            win.openErrorDialog(body, null);
        }
        onOperationCompleted: (targetDir, createdPaths) => {
            tabModel.clearHiddenPathsInAllTabs();
            if (tabModel.activeModel && tabModel.activePath === targetDir) {
                if (createdPaths && createdPaths.length > 0) {
                    tabModel.activeModel.selectPathsWhenLoaded(createdPaths);
                    tabModel.activeModel.pendingScrollPath = createdPaths[0];
                }
                tabModel.activeModel.refresh();
            }
        }
        onDirectoriesModified: dirs => {
            tabModel.clearHiddenPathsInAllTabs();
            bottomDock.pruneMissingTracks();
            if (tabModel.activeModel && !tabModel.activeModel.isTrash && !tabModel.activeModel.isRecent && dirs.indexOf(tabModel.activePath) >= 0)
                tabModel.activeModel.refresh();
        }
        onTrashChanged: {
            bottomDock.pruneMissingTracks();
            placesModel.refreshPlaces();
            if (tabModel.activeModel && tabModel.activeModel.isTrash)
                tabModel.activeModel.refresh();
        }
        onConflictDetected: (jobId, srcPath, dstPath, srcMeta, dstMeta, isDir) => {
            conflictDialog.openConflict(jobId, srcPath, dstPath, srcMeta, dstMeta, isDir);
        }
        onArchivePasswordRequired: (archivePath, destDir, innerSubPath) => {
            function askPw(): void {
                inputDialog.openPasswordPrompt(
                    Tr.tr("archive_pass_title"),
                    Tr.arg1("archive_pass_sub", archivePath.split("/").pop() || ""),
                    Tr.tr("btn_extract"),
                    pw => {
                        if (AppController.unlockArchiveForExtract(archivePath, pw)) {
                            fileOps.extractArchive(archivePath, destDir, pw, innerSubPath);
                        } else {
                            win.openWrongArchivePasswordDialog(archivePath, askPw);
                        }
                    }
                );
            }
            askPw();
        }
    }

    Connections {
        target: tabModel.activeModel

        function onSelectionChanged(): void {
            if (win.inlineExtractActive)
                win.updateInlineExtractSelectedFolder();
        }

        function onModelResetCompleted(): void {
            if (win.inlineExtractActive)
                win.updateInlineExtractSelectedFolder();
            if (win.standaloneMediaMode && mediaViewer.open && tabModel.activeModel)
                mediaViewer.updatePlaylistKeepingCurrent(tabModel.activeModel.mediaEntries("visual"));
            if (win.pendingStartupAudio.length > 0 && tabModel.activeModel) {
                const p = win.pendingStartupAudio;
                win.pendingStartupAudio = "";
                const tracks = tabModel.activeModel.mediaEntries("audio");
                if (tracks && tracks.some(it => it.path === p)) {
                    if (bottomDock.musicOpen && bottomDock.currentPath === p) {
                        bottomDock.tracks = tracks;
                        const idx = tracks.findIndex(it => it.path === p);
                        if (idx >= 0)
                            bottomDock.currentIndex = idx;
                    } else {
                        win.openAudioTracksInExplorer(tracks, p);
                    }
                }
                folderView.revealPath(p);
            }
            if (tabModel.activeModel && tabModel.activeModel.isArchive && tabModel.activeModel.archiveNeedsPassword) {
                const arcPath = tabModel.activeModel.archiveFilePath;
                const targetModel = tabModel.activeModel;
                inputDialog.openPasswordPrompt(
                    Tr.tr("archive_pass_title"),
                    Tr.arg1("archive_pass_sub", arcPath.split("/").pop() || ""),
                    Tr.tr("btn_ok"),
                    pw => {
                        if (targetModel)
                            targetModel.setArchivePasswordAndReload(pw);
                    }
                );
            }
        }
    }

    MimeApps {
        id: mimeApps
        onErrorMessage: msg => win.openErrorDialog(msg, null)
        onNoDefaultAppForFile: path => openWithDialog.openForPaths([path])
        onExecutablePermissionRequired: path => {
            const name = path.split("/").pop() || path;
            confirmDialog.openConfirm(
                Tr.tr("dlg_exec_perm_title"),
                Tr.arg1("dlg_exec_perm_body", name),
                Tr.tr("dlg_exec_perm_confirm"),
                false,
                () => mimeApps.launchExecutable(path, true)
            );
        }
    }

    Connections {
        target: MprisController

        function onRaiseRequested(): void {
            AppController.focusMainWindow(win);
        }
    }

    Connections {
        target: AppController

        function onErrorMessage(msg: string): void {
            if (win.active || AppController.isPrimaryExplorerWindow(win))
                win.openErrorDialog(msg, null);
        }

        function onToastMessage(msg: string): void {
            if (win.active || AppController.isPrimaryExplorerWindow(win))
                win.showCornerNotice(msg);
        }

        function onExtractPickerFinished(archivePath: string, destDir: string, innerSubPath: string): void {
            if (!AppController.isPrimaryExplorerWindow(win))
                return;
            fileOps.extractArchive(archivePath, destDir, "", innerSubPath);
        }

        function onClipboardImageNameRequested(destDir: string, suggestedName: string): void {
            if (!AppController.isPrimaryExplorerWindow(win))
                return;
            inputDialog.openPrompt(
                Tr.tr("dlg_paste_img_title"),
                Tr.tr("dlg_paste_img_sub"),
                suggestedName,
                Tr.tr("btn_save"),
                name => AppController.savePendingClipboardImage(destDir, name)
            );
        }

        function onClipboardImageSaved(destDir: string, savedPath: string): void {
            if (!AppController.isPrimaryExplorerWindow(win))
                return;
            if (tabModel.activeModel && tabModel.activePath === destDir) {
                tabModel.activeModel.selectPathsWhenLoaded([savedPath]);
                tabModel.activeModel.pendingScrollPath = savedPath;
                tabModel.activeModel.refresh();
            }
        }

        function applyMergedTabs(tabs: var): void {
            if (!tabs || tabs.length === 0)
                return;
            const nextStates = Object.assign({}, win.tabViewerStates);
            let addedStates = false;
            let activateIdx = -1;
            let activateState = null;
            for (let i = 0; i < tabs.length; ++i) {
                const t = tabs[i];
                if (t && t.path) {
                    const idx = tabModel.addTab(String(t.path), false);
                    if (idx >= 0 && t.viewMode && String(t.viewMode).length > 0)
                        tabModel.setViewModeAt(idx, String(t.viewMode));
                    if (idx >= 0 && t.viewerState && t.viewerState.kind) {
                        const tid = tabModel.tabIdAt(idx);
                        if (tid > 0) {
                            nextStates[String(tid)] = t.viewerState;
                            addedStates = true;
                        }
                    }
                    if (idx >= 0 && t.activate) {
                        activateIdx = idx;
                        activateState = t.viewerState || null;
                    }
                }
            }
            if (addedStates)
                win.tabViewerStates = nextStates;
            if (activateIdx >= 0) {
                tabModel.activeIndex = activateIdx;
                win.trackedTabId = tabModel.activeTabId;
                win.settingsOpen = false;
                if (activateState && activateState.kind === "media") {
                    textViewer.forceClose();
                    win.closePluginViewer();
                    win.closePluginPage();
                    mediaViewer.restoreState(activateState);
                    if (typeof activateState.volume === "number")
                        AppController.mediaVolume = Colours.clamp(activateState.volume, 0.0, 1.0);
                    if (typeof activateState.rate === "number")
                        mediaViewer.videoRate = activateState.rate;
                } else if (activateState && activateState.kind === "text") {
                    mediaViewer.close();
                    win.closePluginViewer();
                    win.closePluginPage();
                    textViewer.restoreState(activateState);
                } else if (activateState && activateState.kind === "plugin_viewer") {
                    mediaViewer.close();
                    textViewer.forceClose();
                    win.closePluginPage();
                    win.openPluginViewerInCurrentTab(String(activateState.viewerKey || ""), String(activateState.filePath || ""), activateState);
                } else if (activateState && activateState.kind === "plugin_page") {
                    mediaViewer.close();
                    textViewer.forceClose();
                    win.closePluginViewer();
                    win.openPluginPageInCurrentHost(String(activateState.uri || tabModel.activePath), activateState.params || ({}), activateState);
                } else if (tabModel.activeIsPluginTab) {
                    mediaViewer.close();
                    textViewer.forceClose();
                    win.closePluginViewer();
                    win.openPluginPageInCurrentHost(tabModel.activePath, ({}), null);
                }
                AppController.focusMainWindow(win);
            }
        }

        function onMergeTabsRequested(tabs: var): void {
            if (!AppController.isPrimaryExplorerWindow(win))
                return;
            applyMergedTabs(tabs);
        }

        function onMergeTabsForWindowRequested(targetInstanceId: string, tabs: var): void {
            if (win.winCfg.windowInstanceId !== targetInstanceId)
                return;
            applyMergedTabs(tabs);
        }

        function applyTransferredAudio(st: var): void {
            if (!win.standaloneAudioMode && AppController.audioPlayerView === "full" && st && st.focusTarget)
                win.audioFullTabId = tabModel.activeTabId;
            bottomDock.restoreAudioState(st);
            if (st && st.focusTarget)
                AppController.focusMainWindow(win);
        }

        function onAudioTransferRequested(st: var): void {
            if (!AppController.isPrimaryExplorerWindow(win))
                return;
            applyTransferredAudio(st);
        }

        function onAudioTransferForWindowRequested(targetInstanceId: string, st: var): void {
            if (win.winCfg.windowInstanceId !== targetInstanceId)
                return;
            applyTransferredAudio(st);
        }

        function onSettingsChanged(): void {
            if (AppController.windowMode === "multi" && !win.standaloneMode) {
                if (mediaViewer.open)
                    mediaViewer.close();
                if (textViewer.open)
                    textViewer.forceClose();
                if (bottomDock.musicOpen)
                    bottomDock.stopMusic();
                win.audioFullTabId = -1;
                if (win.pluginViewerOpen)
                    win.forceClosePluginViewerState();
                const cur = win.tabViewerStates || {};
                const cleaned = {};
                let changed = false;
                for (const k in cur) {
                    const kind = cur[k] ? String(cur[k].kind || "") : "";
                    if (kind === "media" || kind === "text" || kind === "audio" || kind === "plugin_viewer")
                        changed = true;
                    else
                        cleaned[k] = cur[k];
                }
                if (changed)
                    win.tabViewerStates = cleaned;
                return;
            }
            if (AppController.audioPlayerView !== "full") {
                win.audioFullTabId = -1;
                const cur = win.tabViewerStates || {};
                const cleaned = {};
                let changed = false;
                for (const k in cur) {
                    if (cur[k] && cur[k].kind === "audio")
                        changed = true;
                    else
                        cleaned[k] = cur[k];
                }
                if (changed)
                    win.tabViewerStates = cleaned;
            } else if (bottomDock.musicOpen && !win.standaloneAudioMode && win.audioFullTabId < 0
                       && AppController.windowMode !== "multi") {
                win.audioFullTabId = tabModel.activeTabId;
            }
        }

        function onHandoffCompleteRequested(kind: string): void {
            if (!AppController.isPrimaryExplorerWindow(win))
                return;
            if (kind === "audio")
                win.completeAudioHandoff();
            else
                win.completeVideoHandoff();
        }

        function onHandoffCompleteForWindowRequested(targetInstanceId: string, kind: string): void {
            if (win.winCfg.windowInstanceId !== targetInstanceId)
                return;
            if (kind === "audio")
                win.completeAudioHandoff();
            else
                win.completeVideoHandoff();
        }

        function onPauseMusicRequested(): void {
            bottomDock.fadeOutForVideo();
        }

        function onPauseMusicForOtherWindowsRequested(callerInstanceId: string): void {
            if (win.winCfg.windowInstanceId !== callerInstanceId)
                bottomDock.fadeOutForVideo();
        }

        function onResumeMusicRequested(): void {
            bottomDock.fadeInAfterVideo();
        }

        function onResumeMusicForOtherWindowsRequested(callerInstanceId: string): void {
            if (win.winCfg.windowInstanceId !== callerInstanceId)
                bottomDock.fadeInAfterVideo();
        }

        function onStandaloneOpenRequested(kind: string, path: string, extra: var): void {
            if (!AppController.isPrimaryExplorerWindow(win))
                return;
            if (!kind || !path)
                return;
            win.standaloneMediaMode = (kind === "media");
            win.standaloneTextMode = (kind === "text");
            win.standaloneAudioMode = (kind === "audio");
            win.standalonePluginViewerMode = (kind === "plugin_viewer");
            win.standalonePluginPageMode = (kind === "plugin_page");
            win.winCfg.windowRole = (kind === "plugin_viewer" || kind === "plugin_page") ? "plugin" : "media";
            win.winCfg.windowSubRole = kind;
            win.settingsOpen = false;
            bottomDock.hasOtherExplorer = AppController.hasOtherExplorerWindow(win.winCfg.windowInstanceId);
            if (kind === "media") {
                textViewer.forceClose();
                win.closePluginViewer();
                win.closePluginPage();
                if (extra && extra.playlist) {
                    const mediaSt = extra.kind ? extra : Object.assign({ kind: "media" }, extra);
                    mediaViewer.restoreState(mediaSt);
                    if (typeof extra.volume === "number")
                        AppController.mediaVolume = Colours.clamp(extra.volume, 0.0, 1.0);
                    if (typeof extra.rate === "number")
                        mediaViewer.videoRate = extra.rate;
                }
                if (!mediaViewer.open) {
                    const name = path.split("/").pop() || path;
                    const low = path.toLowerCase();
                    const isVid = low.endsWith(".mp4") || low.endsWith(".mkv") || low.endsWith(".webm")
                        || low.endsWith(".mov") || low.endsWith(".avi") || low.endsWith(".m4v")
                        || low.endsWith(".wmv") || low.endsWith(".flv");
                    mediaViewer.openAt([{
                        path: path,
                        name: name,
                        displayName: name,
                        mimeType: isVid ? "video/mp4" : "image/png",
                        iconName: isVid ? "video-x-generic" : "image-x-generic",
                        isVideo: isVid
                    }], 0, Number(extra && extra.positionMs ? extra.positionMs : 0), Boolean(extra && extra.muted));
                }
            } else if (kind === "text") {
                mediaViewer.close();
                win.closePluginViewer();
                win.closePluginPage();
                if (extra && extra.filePath)
                    textViewer.restoreState(extra);
                else
                    textViewer.openFile(path);
            } else if (kind === "audio") {
                mediaViewer.close();
                textViewer.forceClose();
                win.closePluginViewer();
                win.closePluginPage();
                if (extra && extra.currentPath) {
                    win.audioFullTabId = (!win.standaloneAudioMode && AppController.audioPlayerView === "full")
                        ? tabModel.activeTabId : -1;
                    bottomDock.restoreAudioState(extra);
                } else {
                    win.openAudioPathInDock(path);
                }
            } else if (kind === "plugin_viewer") {
                mediaViewer.close();
                textViewer.forceClose();
                win.closePluginPage();
                const sep = path.indexOf("|");
                if (sep > 0) {
                    const vk = path.substring(0, sep);
                    const fp = path.substring(sep + 1);
                    win.openPluginViewerInCurrentTab(vk, fp, extra || null);
                }
            } else if (kind === "plugin_page") {
                mediaViewer.close();
                textViewer.forceClose();
                win.closePluginViewer();
                win.openPluginPageInCurrentHost(path, (extra && extra.params) ? extra.params : ({}), extra || null);
            }
            AppController.focusMainWindow(win);
        }

        function applyIncomingOpenPaths(paths: var): void {
            win.withLeaveViewerGuard(() => {
                win.standaloneMediaMode = false;
                win.standaloneTextMode = false;
                win.standaloneAudioMode = false;
                win.standalonePluginViewerMode = false;
                win.standalonePluginPageMode = false;
                win.winCfg.windowRole = "explorer";
                win.settingsOpen = false;
                const propsBatch = [];
                for (const p of paths) {
                    if (p === "__FOCUS__")
                        continue;
                    if (p.startsWith("__REVEAL__:")) {
                        const targetPath = p.substring("__REVEAL__:".length);
                        const dir = AppController.parentDir(targetPath);
                        if (dir && dir.length > 0) {
                            if (tabModel.activePath !== dir) {
                                if (AppController.windowMode === "multi" || !AppController.showTabBar)
                                    tabModel.navigate(dir);
                                else
                                    tabModel.addTab(dir, true);
                            }
                            folderView.revealPath(targetPath);
                        }
                    } else if (p.startsWith("__PROPS__:")) {
                        const propPath = p.substring("__PROPS__:".length);
                        if (propPath.length > 0)
                            propsBatch.push(propPath);
                    } else if (p.startsWith("__OPEN_MEDIA__:")) {
                        const mediaFile = p.substring("__OPEN_MEDIA__:".length);
                        if (AppController.windowMode === "multi") {
                            AppController.openInSeparateWindow("media", mediaFile, {});
                        } else {
                            const dir = AppController.parentDir(mediaFile);
                            if (dir && dir.length > 0 && dir !== tabModel.activePath)
                                tabModel.addTab(dir, true);
                            win.openBuiltinViewerForPath(mediaFile);
                        }
                    } else if (p.startsWith("__OPEN_AUDIO__:")) {
                        const audioFile = p.substring("__OPEN_AUDIO__:".length);
                        if (AppController.windowMode === "multi") {
                            AppController.openInSeparateWindow("audio", audioFile, {});
                        } else {
                            const dir = AppController.parentDir(audioFile);
                            if (dir && dir.length > 0 && dir !== tabModel.activePath)
                                tabModel.navigate(dir);
                            folderView.revealPath(audioFile);
                            win.openAudioPathInDock(audioFile);
                        }
                    } else if (p.startsWith("__OPEN_TEXT__:")) {
                        const txtFile = p.substring("__OPEN_TEXT__:".length);
                        if (AppController.windowMode === "multi") {
                            AppController.openInSeparateWindow("text", txtFile, {});
                        } else {
                            tabModel.addTab(AppController.parentDir(txtFile), true);
                            textViewer.openFile(txtFile);
                        }
                    } else if (p.startsWith("__OPEN_PLUGIN_VIEWER__:")) {
                        const rest = p.substring("__OPEN_PLUGIN_VIEWER__:".length);
                        const sep = rest.indexOf("|");
                        if (sep > 0) {
                            const vk = rest.substring(0, sep);
                            const fp = rest.substring(sep + 1);
                            const dir = AppController.parentDir(fp);
                            if (dir && dir.length > 0 && dir !== tabModel.activePath)
                                tabModel.addTab(dir, true);
                            win.openPluginViewer(vk, fp);
                        }
                    } else if (p.startsWith("__OPEN_PLUGIN_PAGE__:")) {
                        const pageUri = p.substring("__OPEN_PLUGIN_PAGE__:".length);
                        win.openPluginPageInCurrentHost(pageUri, ({}), null);
                    } else {
                        tabModel.addTab(p, true);
                    }
                }
                if (propsBatch.length > 0)
                    propertiesDialog.openForPaths(propsBatch);
                AppController.focusMainWindow(win);
            });
        }

        function onOpenPathsRequested(paths: var): void {
            if (!AppController.isPrimaryExplorerWindow(win))
                return;
            applyIncomingOpenPaths(paths);
        }

        function onOpenPathsForWindowRequested(targetInstanceId: string, paths: var): void {
            if (win.winCfg.windowInstanceId !== targetInstanceId)
                return;
            applyIncomingOpenPaths(paths);
        }
    }

    Timer {
        id: tabHoverSwitchTimer

        interval: 480
        repeat: false
        onTriggered: {
            const idx = dragController.hoveredTabIndex;
            if (dragController.anyActive && !win.chromeHidden && idx >= 0
                    && idx < tabModel.count && idx !== tabModel.activeIndex
                    && !tabModel.isPluginTabAt(idx)) {
                tabModel.activeIndex = idx;
                dragController.hoveredTabIndex = -1;
            }
        }
    }

    Timer {
        id: nativeDragDeferredTimer

        interval: 0
        repeat: false
        onTriggered: dragController._execPendingNativeDrag()
    }

    QtObject {
        id: dragController

        property bool externalActive: false
        property bool ownsNativeDrag: false
        property var externalPaths: []
        property var _pendingNativeDragPaths: []
        readonly property bool anyActive: externalActive
        readonly property var effectivePaths: externalPaths
        property real winX: -1
        property real winY: -1
        property bool hasPointerPos: false
        property bool copyMode: false
        property string hoveredTargetPath: ""
        property string hoveredTargetLabel: ""
        property int hoveredTabIndex: -1

        function cleanPath(p: string): string {
            if (!p || p === "/")
                return p || "";
            return p.replace(/\/+$/, "");
        }

        function parentDirOf(p: string): string {
            const c = cleanPath(p);
            const slash = c.lastIndexOf("/");
            return slash <= 0 ? "/" : c.substring(0, slash);
        }

        function isValidDropTarget(targetPath: string): bool {
            const list = effectivePaths;
            if (!targetPath || !list || list.length === 0)
                return false;
            if (targetPath === "recent:///" || AppController.isArchiveUri(targetPath))
                return false;
            const anyArchiveSrc = list.some(item => AppController.isArchiveUri(item));
            if (targetPath === "trash:///")
                return !anyArchiveSrc;
            if (anyArchiveSrc)
                return true;
            const cleanTarget = cleanPath(targetPath);
            let anyDifferentParent = false;
            for (let i = 0; i < list.length; ++i) {
                const cp = cleanPath(list[i]);
                if (cp === cleanTarget || cleanTarget.startsWith(cp + "/"))
                    return false;
                if (parentDirOf(cp) !== cleanTarget)
                    anyDifferentParent = true;
            }
            return copyMode || anyDifferentParent;
        }

        function updateHover(wx: real, wy: real): void {
            winX = wx;
            winY = wy;
            hasPointerPos = wx >= 0 && wy >= 0;
            const tabIdx = (tabBar.visible && hasPointerPos) ? tabBar.hitTestTabIndex(wx, wy) : -1;
            if (tabIdx >= 0 && tabIdx !== tabModel.activeIndex && !tabModel.isPluginTabAt(tabIdx)) {
                if (tabIdx !== hoveredTabIndex) {
                    hoveredTabIndex = tabIdx;
                    tabHoverSwitchTimer.restart();
                }
            } else {
                hoveredTabIndex = -1;
                tabHoverSwitchTimer.stop();
            }
            const viewerBlocking = mediaViewer.open || textViewer.open || win.pluginViewerOpen || win.pluginPageOpen;
            const hit = hasPointerPos
                ? ((!win.settingsOpen && !viewerBlocking ? folderView.hitTestDropTarget(wx, wy) : null)
                    || (!win.chromeHidden ? sidebar.hitTestDropTarget(wx, wy) : null)
                    || (tabBar.visible ? tabBar.hitTestDropTarget(wx, wy) : null)
                    || (!win.settingsOpen && !win.chromeHidden && !viewerBlocking ? navBar.hitTestDropTarget(wx, wy) : null))
                : null;
            if (hit && hit.path && isValidDropTarget(hit.path)) {
                hoveredTargetPath = hit.path;
                hoveredTargetLabel = hit.label || hit.path;
            } else {
                hoveredTargetPath = "";
                hoveredTargetLabel = "";
            }
        }

        function startNativeDrag(dragPaths: var): void {
            if (!dragPaths || dragPaths.length === 0 || ownsNativeDrag)
                return;
            _pendingNativeDragPaths = dragPaths.slice();
            nativeDragDeferredTimer.restart();
        }

        function _execPendingNativeDrag(): void {
            const dragPaths = _pendingNativeDragPaths;
            _pendingNativeDragPaths = [];
            if (!dragPaths || dragPaths.length === 0 || ownsNativeDrag)
                return;
            winX = -1;
            winY = -1;
            hasPointerPos = false;
            hoveredTargetPath = "";
            hoveredTargetLabel = "";
            hoveredTabIndex = -1;
            tabHoverSwitchTimer.stop();
            externalPaths = dragPaths;
            externalActive = true;
            ownsNativeDrag = true;
            AppController.startExternalDrag(win, dragPaths);
            ownsNativeDrag = false;
            endExternalDrag();
        }

        function beginExternalHover(dragPaths: var, wx: real, wy: real, copy: bool, allowHover: bool): void {
            externalPaths = dragPaths || [];
            externalActive = externalPaths.length > 0;
            copyMode = copy;
            if (allowHover !== false)
                updateHover(wx, wy);
        }

        function endExternalDrag(): void {
            externalActive = false;
            externalPaths = [];
            winX = -1;
            winY = -1;
            hasPointerPos = false;
            hoveredTargetPath = "";
            hoveredTargetLabel = "";
            hoveredTabIndex = -1;
            tabHoverSwitchTimer.stop();
        }
    }

    function requestTrashOrDeletePaths(paths: var, permanent: bool): void {
        const m = tabModel.activeModel;
        if (!m || !paths || paths.length === 0)
            return;

        if (m.isTrash || permanent) {
            const idx0 = m.indexOfPath(paths[0]);
            const name0 = idx0 >= 0 ? m.get(idx0).name : paths[0].split("/").pop();
            confirmDialog.openConfirm(
                Tr.tr("dlg_delete_title"),
                paths.length === 1
                    ? Tr.arg1("dlg_delete_one", name0)
                    : Tr.arg1("dlg_delete_many", Tr.pluralItems(paths.length)),
                Tr.tr("btn_delete_perm"),
                true,
                () => {
                    tabModel.hidePathsInAllTabs(paths);
                    fileOps.deleteFilesPermanently(paths);
                }
            );
        } else {
            fileOps.trashFiles(paths);
        }
    }

    function requestTrashOrDelete(permanent: bool): void {
        const m = tabModel.activeModel;
        if (!m)
            return;
        requestTrashOrDeletePaths(m.selectedPaths(), permanent);
    }

    function requestEmptyTrash(): void {
        confirmDialog.openConfirm(
            Tr.tr("dlg_empty_trash_title"),
            Tr.tr("dlg_empty_trash_body"),
            Tr.tr("btn_empty_trash"),
            true,
            () => fileOps.emptyTrash()
        );
    }

    function requestNewFolder(): void {
        if (!tabModel.activeModel || tabModel.activeModel.isTrash)
            return;
        inputDialog.openPrompt(
            Tr.tr("dlg_new_folder_title"),
            Tr.tr("dlg_new_folder_sub"),
            Tr.tr("dlg_new_folder_default"),
            Tr.tr("btn_create"),
            name => fileOps.createFolder(tabModel.activePath, name)
        );
    }

    function requestNewFile(): void {
        if (!tabModel.activeModel || tabModel.activeModel.isTrash)
            return;
        inputDialog.openPrompt(
            Tr.tr("dlg_new_file_title"),
            Tr.tr("dlg_new_file_sub"),
            Tr.tr("dlg_new_file_default"),
            Tr.tr("btn_create"),
            name => fileOps.createFile(tabModel.activePath, name)
        );
    }

    function openFolderSecondary(path: string): void {
        if (!path)
            return;
        win.settingsOpen = false;
        if (AppController.windowMode === "multi")
            AppController.openNewExplorerWindow(path, "");
        else if (!AppController.showTabBar)
            tabModel.navigate(path);
        else
            tabModel.addTab(path, true);
    }

    function executePluginAction(entry: var, ctx: var): void {
        if (!entry)
            return;
        const pid = String(entry.pluginId || "");
        const atype = String(entry.actionType || "");
        const payload = Object.assign({}, ctx || ({}), entry.params || ({}));
        if (atype === "openPage") {
            if (pid === "dev.nest.terminal" && PluginManager.hasTerminalProvider)
                win.openTerminalInNest(String(ctx && (ctx.dirPath || ctx.activePath) ? (ctx.dirPath || ctx.activePath) : tabModel.activePath));
            else
                win.openPluginPage(pid, String(entry.pageId || ""), payload);
        } else if (atype === "openInlinePage") {
            win.openInlinePluginPage(pid, String(entry.pageId || ""), payload);
        } else if (atype === "openViewer") {
            const vk = String(entry.viewerKey || "");
            const fp = String(ctx && (ctx.filePath || (ctx.paths && ctx.paths.length > 0 ? ctx.paths[0] : "")) || "");
            if (vk && fp)
                win.openPluginViewer(vk, fp);
        } else if (atype === "openUrl") {
            AppController.openUrlExternal(String(entry.url || ""));
        } else if (atype === "runProcess") {
            const cwd = String((ctx && (ctx.dirPath || ctx.activePath)) || tabModel.activePath || AppController.homePath());
            PluginManager.runProcess(pid, String(entry.program || entry.command || ""), entry.args || [], cwd, ({}));
        } else {
            if (win.pluginPageOpen && win.pluginPagePluginId === pid && pluginPageHost.item) {
                // qmllint disable missing-property
                if (typeof pluginPageHost.item.onPluginAction === "function")
                    pluginPageHost.item.onPluginAction(String(entry.actionId || entry.id || ""), payload);
                // qmllint enable missing-property
            }
            if (win.pluginViewerOpen && win.pluginViewerPluginId === pid && pluginViewerHost.item) {
                // qmllint disable missing-property
                if (typeof pluginViewerHost.item.onPluginAction === "function")
                    pluginViewerHost.item.onPluginAction(String(entry.actionId || entry.id || ""), payload);
                // qmllint enable missing-property
            }
            PluginManager.emitPluginEvent(pid, String(entry.eventName || entry.actionId || "action"), payload);
        }
    }

    function _toMenuItem(entry: var, ctx: var): var {
        const item = {
            icon: String(entry.icon || "extension"),
            iconSource: String(entry.iconSource || ""),
            text: String(entry.text || entry.label || ""),
            shortcut: String(entry.shortcut || ""),
            destructive: Boolean(entry.destructive),
            disabled: Boolean(entry.disabled),
            action: () => win.executePluginAction(entry, ctx)
        };
        if (entry.children && entry.children.length > 0) {
            const ch = [];
            for (let i = 0; i < entry.children.length; ++i)
                ch.push(win._toMenuItem(entry.children[i], ctx));
            item.children = ch;
            delete item.action;
        }
        return item;
    }

    function injectPluginMenuItems(target: string, ctx: var, items: var, moreItems: var): void {
        if (win.winCfg.isPickerMode)
            return;
        const entries = PluginManager.contextMenuItems(target, ctx || ({}));
        if (!entries || entries.length === 0)
            return;
        const dest = (moreItems !== null && moreItems !== undefined) ? moreItems : items;
        if (!moreItems && items.length > 0 && !items[items.length - 1].separator)
            items.push({ separator: true });
        for (let i = 0; i < entries.length; ++i)
            dest.push(win._toMenuItem(entries[i], ctx));
    }

    function openOverflowMenuForNavBar(wx: real, wy: real): void {
        const m = tabModel.activeModel;
        const ctx = {
            activePath: tabModel.activePath,
            dirPath: tabModel.activePath,
            selectedPaths: m ? m.selectedPaths() : [],
            viewMode: tabModel.activeViewMode
        };
        const items = [];
        const pluginEntries = !win.winCfg.isPickerMode ? PluginManager.toolbarMenuItems : [];
        for (let i = 0; i < pluginEntries.length; ++i)
            items.push(win._toMenuItem(pluginEntries[i], ctx));
        if (items.length > 0)
            items.push({ separator: true });

        const sortChildren = [
            { icon: (m && m.sortField === FileModel.Name) ? "check" : "sort_by_alpha", text: Tr.tr("sort_name"), action: () => { if (m) m.sortField = FileModel.Name; } },
            { icon: (m && m.sortField === FileModel.Size) ? "check" : "straighten", text: Tr.tr("sort_size"), action: () => { if (m) m.sortField = FileModel.Size; } },
            { icon: (m && m.sortField === FileModel.Modified) ? "check" : "schedule", text: Tr.tr("sort_modified"), action: () => { if (m) m.sortField = FileModel.Modified; } },
            { icon: (m && m.sortField === FileModel.Type) ? "check" : "category", text: Tr.tr("sort_type"), action: () => { if (m) m.sortField = FileModel.Type; } },
            { separator: true },
            { icon: (m && m.sortOrder === FileModel.Descending) ? "check" : "swap_vert", text: Tr.tr("sort_desc"), action: () => { if (m) m.sortOrder = (m.sortOrder === FileModel.Ascending) ? FileModel.Descending : FileModel.Ascending; } },
            { icon: (!m || m.foldersFirst) ? "check" : "create_new_folder", text: Tr.tr("folders_first"), action: () => { if (m) m.foldersFirst = !m.foldersFirst; } },
            { icon: (m && m.showHidden) ? "check" : "visibility", text: Tr.tr("show_hidden"), action: () => { if (m) m.showHidden = !m.showHidden; } }
        ];
        items.push({
            icon: "tune",
            text: Tr.tr("nav_sort_and_view"),
            children: sortChildren
        });
        ctxMenu.open(wx, wy, items);
    }

    function secondaryOpenLabel(): string {
        return AppController.windowMode === "multi" ? Tr.tr("ctx_open_new_window") : Tr.tr("ctx_open_new_tab");
    }

    function secondaryOpenIcon(): string {
        return AppController.windowMode === "multi" ? "open_in_new" : "tab";
    }

    function fmtShortcut(seq: string): string {
        return seq ? seq.replace("Delete", "Del").replace("Return", "Enter") : "";
    }

    function openContextMenuForFolder(wx: real, wy: real, idx: int): void {
        AppController.refreshClipboard();
        const m = tabModel.activeModel;
        if (!m)
            return;

        win.contextMenuIndex = idx;
        const items = [];
        if (m.isTrash) {
            if (idx >= 0) {
                const entry = m.get(idx);
                const useSelection = m.isSelected(idx);
                const names = useSelection ? m.selectedTrashNames() : (entry.trashName ? [entry.trashName] : []);
                const paths = useSelection ? m.selectedPaths() : [entry.path];
                items.push({ icon: "restore_from_trash", text: Tr.tr("ctx_restore"), action: () => fileOps.restoreTrashItems(names) });
                items.push({ separator: true });
                items.push({ icon: "delete_forever", text: Tr.tr("ctx_delete_perm"), shortcut: win.fmtShortcut(AppController.shortcutFor("delete_perm")), destructive: true, action: () => win.requestTrashOrDeletePaths(paths, true) });
            } else {
                items.push({ icon: "delete_forever", text: Tr.tr("ctx_empty_trash"), destructive: true, disabled: m.count === 0, action: () => win.requestEmptyTrash() });
            }
            win.injectPluginMenuItems(idx >= 0 ? "trash_item" : "trash_empty", { dirPath: "trash:///", paths: idx >= 0 ? (m.isSelected(idx) ? m.selectedPaths() : [m.get(idx).path]) : [] }, items, null);
            ctxMenu.open(wx, wy, items);
            return;
        }

        if (m.isArchive) {
            if (idx < 0) {
                items.push({ icon: "select_all", text: Tr.tr("ctx_select_all"), shortcut: win.fmtShortcut(AppController.shortcutFor("select_all")), action: () => m.selectAll() });
                items.push({ separator: true });
                items.push({ icon: "folder_zip", text: Tr.tr("btn_extract"), action: () => win.beginInlineExtract(m.archiveFilePath, []) });
                win.injectPluginMenuItems("archive_empty", { dirPath: tabModel.activePath, archivePath: m.archiveFilePath }, items, null);
                ctxMenu.open(wx, wy, items);
                return;
            }
            const entry = m.get(idx);
            const selPaths = m.isSelected(idx) ? m.selectedPaths() : [entry.path];
            const innerList = [];
            for (let i = 0; i < selPaths.length; ++i) {
                const parts = AppController.parseArchiveUri(selPaths[i]);
                if (parts.valid && parts.innerPath.length > 0)
                    innerList.push(parts.innerPath);
            }
            if (selPaths.length === 1) {
                items.push({
                    icon: entry.isDir ? "folder_open" : "open_in_new",
                    text: Tr.tr("ctx_open"),
                    shortcut: "Enter",
                    action: () => folderView.activateEntry(idx, entry)
                });
                if (entry.isDir)
                    items.push({ icon: win.secondaryOpenIcon(), text: win.secondaryOpenLabel(), action: () => win.openFolderSecondary(entry.path) });
                items.push({ separator: true });
            }
            items.push({ icon: "content_copy", text: Tr.tr("ctx_copy"), shortcut: win.fmtShortcut(AppController.shortcutFor("copy")), action: () => AppController.copyToClipboard(selPaths, false) });
            if (innerList.length > 0)
                items.push({ icon: "unarchive", text: Tr.tr("ctx_extract_selected"), action: () => win.beginInlineExtract(m.archiveFilePath, innerList) });
            items.push({ icon: "folder_zip", text: Tr.tr("btn_extract"), action: () => win.beginInlineExtract(m.archiveFilePath, []) });
            if (selPaths.length === 1)
                items.push({ icon: "link", text: Tr.tr("ctx_copy_path"), shortcut: win.fmtShortcut(AppController.shortcutFor("copy_path")), action: () => AppController.copyTextToClipboard(entry.path) });
            win.injectPluginMenuItems("archive_item", { dirPath: tabModel.activePath, paths: selPaths, filePath: selPaths[0], isDir: Boolean(entry.isDir) }, items, null);
            ctxMenu.open(wx, wy, items);
            return;
        }

        if (idx < 0) {
            if (m.isRecent) {
                items.push({ icon: "select_all", text: Tr.tr("ctx_select_all"), shortcut: win.fmtShortcut(AppController.shortcutFor("select_all")), action: () => m.selectAll() });
                win.injectPluginMenuItems("recent_empty", { dirPath: "recent:///" }, items, null);
                ctxMenu.open(wx, wy, items);
                return;
            }
            items.push({ icon: "create_new_folder", text: Tr.tr("new_folder"), shortcut: win.fmtShortcut(AppController.shortcutFor("new_folder")), action: () => win.requestNewFolder() });
            items.push({ icon: "note_add", text: Tr.tr("new_file"), shortcut: win.fmtShortcut(AppController.shortcutFor("new_file")), action: () => win.requestNewFile() });
            items.push({ separator: true });
            items.push({ icon: "content_paste", text: Tr.tr("ctx_paste"), shortcut: win.fmtShortcut(AppController.shortcutFor("paste")), disabled: !AppController.hasClipboardPaste, action: () => AppController.pasteFromClipboard(tabModel.activePath, fileOps) });
            items.push({ separator: true });
            items.push({ icon: "select_all", text: Tr.tr("ctx_select_all"), shortcut: win.fmtShortcut(AppController.shortcutFor("select_all")), action: () => m.selectAll() });
            items.push({ icon: "terminal", text: Tr.tr("open_terminal"), shortcut: win.fmtShortcut(AppController.shortcutFor("open_terminal")), action: () => win.openTerminalInNest(tabModel.activePath) });
            items.push({ icon: "info", text: Tr.tr("ctx_folder_properties"), shortcut: win.fmtShortcut(AppController.shortcutFor("properties")), action: () => propertiesDialog.openForPaths([tabModel.activePath]) });
            win.injectPluginMenuItems("folder_empty", { dirPath: tabModel.activePath, activePath: tabModel.activePath }, items, null);
            ctxMenu.open(wx, wy, items);
            return;
        }

        const entry = m.get(idx);
        const paths = m.isSelected(idx) ? m.selectedPaths() : [entry.path];
        const compact = AppController.compactContextMenu;
        const moreItems = [];

        if (paths.length === 1) {
            items.push({
                icon: entry.isDir ? "folder_open" : "open_in_new",
                text: Tr.tr("ctx_open"),
                shortcut: "Enter",
                action: () => folderView.activateEntry(idx, entry)
            });
            if (m.isRecent) {
                items.push({ icon: "drive_file_move", text: Tr.tr("ctx_reveal_in_folder"), action: () => win.navigateAndRevealFile(entry.path) });
            }
            if (entry.isDir) {
                items.push({ icon: win.secondaryOpenIcon(), text: win.secondaryOpenLabel(), action: () => win.openFolderSecondary(entry.path) });
            } else {
                const isArc = AppController.isArchiveFile(entry.path);
                const isImg = AppController.isDiskImageFile(entry.path);
                if (isArc)
                    items.push({ icon: win.secondaryOpenIcon(), text: win.secondaryOpenLabel(), action: () => win.openArchivePath(entry.path, true) });
                items.push({ icon: "apps", text: Tr.tr("ctx_open_with"), action: () => openWithDialog.openForPaths(paths) });
                if (isArc || isImg) {
                    items.push({ separator: true });
                    if (isArc)
                        items.push({ icon: "unarchive", text: Tr.tr("btn_extract"), action: () => win.beginInlineExtract(entry.path, []) });
                    if (isImg)
                        items.push({ icon: "link", text: Tr.tr("ctx_mount_image"), action: () => AppController.mountDiskImage(entry.path) });
                }
            }
            items.push({ separator: true });
        }

        items.push({ icon: "content_cut", text: Tr.tr("ctx_cut"), shortcut: win.fmtShortcut(AppController.shortcutFor("cut")), action: () => AppController.copyToClipboard(paths, true) });
        items.push({ icon: "content_copy", text: Tr.tr("ctx_copy"), shortcut: win.fmtShortcut(AppController.shortcutFor("copy")), action: () => AppController.copyToClipboard(paths, false) });
        const compressAction = {
            icon: "folder_zip",
            text: Tr.tr("ctx_compress"),
            action: () => compressDialog.openForPaths(paths, m.isRecent ? AppController.parentDir(paths[0]) : tabModel.activePath)
        };
        if (compact)
            moreItems.push(compressAction);
        else
            items.push(compressAction);
        items.push({ separator: true });

        if (paths.length === 1)
            items.push({ icon: "edit", text: Tr.tr("ctx_rename"), shortcut: win.fmtShortcut(AppController.shortcutFor("rename")), action: () => folderView.startRenamePath(entry.path) });

        items.push({ icon: "delete", text: Tr.tr("ctx_trash"), shortcut: win.fmtShortcut(AppController.shortcutFor("trash")), action: () => win.requestTrashOrDeletePaths(paths, false) });
        if (AppController.showPermanentDelete)
            items.push({ icon: "delete_forever", text: Tr.tr("ctx_delete_perm"), shortcut: win.fmtShortcut(AppController.shortcutFor("delete_perm")), destructive: true, action: () => win.requestTrashOrDeletePaths(paths, true) });
        items.push({ separator: true });

        if (paths.length === 1) {
            const copyPathAction = { icon: "link", text: Tr.tr("ctx_copy_path"), shortcut: win.fmtShortcut(AppController.shortcutFor("copy_path")), action: () => AppController.copyTextToClipboard(entry.path) };
            if (compact)
                moreItems.push(copyPathAction);
            else
                items.push(copyPathAction);
            if (entry.isDir && !placesModel.isBookmarked(entry.path)) {
                const bookmarkAction = { icon: "bookmark_add", text: Tr.tr("bookmark_add"), action: () => placesModel.addBookmark(entry.path) };
                if (compact)
                    moreItems.push(bookmarkAction);
                else
                    items.push(bookmarkAction);
            }
        }
        const propsAction = { icon: "info", text: Tr.tr("ctx_properties"), shortcut: win.fmtShortcut(AppController.shortcutFor("properties")), action: () => propertiesDialog.openForPaths(paths) };
        const fileCtx = {
            dirPath: m.isRecent ? AppController.parentDir(paths[0]) : tabModel.activePath,
            paths: paths,
            filePath: paths[0],
            isDir: paths.length === 1 ? Boolean(entry.isDir) : false,
            mimeType: paths.length === 1 ? String(entry.mimeType || "") : ""
        };
        if (compact) {
            moreItems.push(propsAction);
            win.injectPluginMenuItems(m.isRecent ? "recent_item" : "file", fileCtx, items, moreItems);
            items.push({ icon: "more_horiz", text: Tr.tr("ctx_more"), children: moreItems });
        } else {
            items.push(propsAction);
            win.injectPluginMenuItems(m.isRecent ? "recent_item" : "file", fileCtx, items, null);
        }
        ctxMenu.open(wx, wy, items);
    }

    function openContextMenuForCrumb(wx: real, wy: real, path: string, label: string): void {
        if (!path)
            return;
        if (path === "trash:///") {
            const trashItems = [
                { icon: "link", text: Tr.tr("ctx_copy_path"), action: () => AppController.copyTextToClipboard(path) },
                { separator: true },
                { icon: "delete_forever", text: Tr.tr("ctx_empty_trash"), destructive: true,
                    disabled: !tabModel.activeModel || tabModel.activeModel.count === 0, action: () => win.requestEmptyTrash() }
            ];
            win.injectPluginMenuItems("breadcrumb", { dirPath: path, label: label }, trashItems, null);
            ctxMenu.open(wx, wy, trashItems);
            return;
        }
        if (path === "recent:///") {
            const recentItems = [
                { icon: "link", text: Tr.tr("ctx_copy_path"), action: () => AppController.copyTextToClipboard(path) },
                { separator: true },
                { icon: win.secondaryOpenIcon(), text: win.secondaryOpenLabel(), action: () => win.openFolderSecondary(path) }
            ];
            win.injectPluginMenuItems("breadcrumb", { dirPath: path, label: label }, recentItems, null);
            ctxMenu.open(wx, wy, recentItems);
            return;
        }
        if (AppController.isArchiveUri(path)) {
            const parts = AppController.parseArchiveUri(path);
            const arcItems = [
                { icon: "link", text: Tr.tr("ctx_copy_path"), action: () => AppController.copyTextToClipboard(path) },
                { separator: true },
                { icon: win.secondaryOpenIcon(), text: win.secondaryOpenLabel(), action: () => win.openFolderSecondary(path) },
                { icon: "folder_zip", text: Tr.tr("btn_extract"), action: () => { if (parts.valid) win.beginInlineExtract(parts.archivePath, []); } }
            ];
            win.injectPluginMenuItems("breadcrumb", { dirPath: path, label: label }, arcItems, null);
            ctxMenu.open(wx, wy, arcItems);
            return;
        }
        const pinned = placesModel.isBookmarked(path);
        const items = [
            {
                icon: pinned ? "bookmark_remove" : "bookmark_add",
                text: pinned ? Tr.tr("bookmark_remove") : Tr.tr("bookmark_add"),
                action: () => pinned ? placesModel.removeBookmark(path) : placesModel.addBookmark(path)
            },
            { icon: "link", text: Tr.tr("ctx_copy_path"), action: () => AppController.copyTextToClipboard(path) },
            { separator: true },
            { icon: "info", text: Tr.tr("ctx_properties"), action: () => propertiesDialog.openForPaths([path]) }
        ];
        win.injectPluginMenuItems("breadcrumb", { dirPath: path, label: label }, items, null);
        ctxMenu.open(wx, wy, items);
    }

    function openContextMenuForDrive(wx: real, wy: real, drv: var): void {
        if (!drv)
            return;
        const items = [];
        const objPath = String(drv.dbusObjectPath || "");
        const mp = String(drv.mountPoint || "");
        const isUsbOrCard = Boolean(drv.isUsbOrCard);
        if (drv.locked) {
            items.push({ icon: "lock_open", text: Tr.tr("ctx_unlock"), action: () => win.promptUnlockDrive(drv) });
        } else if (drv.isMounted) {
            items.push({ icon: "folder_open", text: Tr.tr("ctx_open"), action: () => win.withLeaveViewerGuard(() => { win.settingsOpen = false; tabModel.navigate(mp); }) });
            items.push({ icon: win.secondaryOpenIcon(), text: win.secondaryOpenLabel(), action: () => win.openFolderSecondary(mp) });
        } else if (objPath.length > 0) {
            items.push({ icon: "usb", text: Tr.tr("ctx_mount"), action: () => placesModel.mountDrive(objPath) });
        }
        const canFormat = !drv.locked && isUsbOrCard && objPath.length > 0;
        const canUnmount = !drv.locked && drv.isMounted && mp !== "/" && objPath.length > 0;
        const canEject = drv.isMounted && !drv.locked && isUsbOrCard && objPath.length > 0;
        if (canFormat) {
            if (items.length > 0)
                items.push({ separator: true });
            items.push({ icon: "cleaning_services", text: Tr.tr("ctx_format"), action: () => formatDialog.openForDrive(drv) });
        }
        if (canUnmount || canEject) {
            if (items.length > 0)
                items.push({ separator: true });
            if (canUnmount)
                items.push({ icon: "link_off", text: Tr.tr("ctx_unmount"), action: () => placesModel.unmountDrive(objPath) });
            if (canEject)
                items.push({ icon: "eject", text: Tr.tr("ctx_safely_remove"), action: () => win.requestEjectDrive(drv) });
        }
        win.injectPluginMenuItems("sidebar_drive", { dirPath: mp, mounted: Boolean(drv.isMounted) }, items, null);
        if (items.length > 0)
            ctxMenu.open(wx, wy, items);
    }

    function openContextMenuForPlace(wx: real, wy: real, place: var): void {
        if (!place || !place.path)
            return;
        const p = String(place.path);
        const inPicker = win.winCfg.isPickerMode;
        const items = [
            { icon: "folder_open", text: Tr.tr("ctx_open"), action: () => win.withLeaveViewerGuard(() => { win.settingsOpen = false; tabModel.navigate(p); }) }
        ];
        if (!inPicker)
            items.push({ icon: win.secondaryOpenIcon(), text: win.secondaryOpenLabel(), action: () => win.openFolderSecondary(p) });
        if (p === "trash:///") {
            items.push({ separator: true });
            items.push({ icon: "delete_forever", text: Tr.tr("ctx_empty_trash"), destructive: true, disabled: placesModel.trashCount === 0, action: () => win.requestEmptyTrash() });
        }
        if (!inPicker && p !== "trash:///") {
            items.push({ separator: true });
            items.push({
                icon: "settings",
                fill: 1,
                text: Tr.tr("ctx_configure_places"),
                action: () => {
                    win.settingsOpen = true;
                    settingsPage.openSubPage("places");
                }
            });
        }
        win.injectPluginMenuItems("sidebar_place", { dirPath: p }, items, null);
        ctxMenu.open(wx, wy, items);
    }

    function openContextMenuForMedia(wx: real, wy: real): void {
        const p = mediaViewer.currentPath;
        if (!p)
            return;
        const fileName = p.split("/").pop() || p;
        const items = [];
        if (AppController.windowMode === "single" && !win.winCfg.isPickerMode) {
            items.push({
                icon: win.standaloneMediaMode ? "folder" : "visibility_off",
                fill: win.standaloneMediaMode ? 1 : 0,
                text: Tr.tr(win.standaloneMediaMode ? "player_show_ui" : "player_hide_ui"),
                action: () => {
                    if (win.standaloneMediaMode) {
                        win.openInExplorerFromViewer("media", mediaViewer.currentPath);
                    } else {
                        win.standaloneMediaMode = true;
                        win.winCfg.windowRole = "media";
                        win.winCfg.windowSubRole = "media";
                    }
                }
            });
            items.push({ separator: true });
        } else if (AppController.windowMode === "balanced" && !win.winCfg.isPickerMode && win.standaloneMediaMode &&
                AppController.hasOtherExplorerWindow(win.winCfg.windowInstanceId)) {
            items.push({
                icon: "input",
                text: Tr.tr("player_move_to_main"),
                action: () => win.moveStandaloneToMainWindow("media")
            });
        }
        items.push({ icon: "apps", text: Tr.tr("ctx_open_with"), action: () => openWithDialog.openForPaths([p]) });
        items.push({ separator: true });
        items.push({ icon: "content_copy", text: Tr.tr("ctx_copy"), shortcut: "Ctrl+C", action: () => AppController.copyToClipboard([p], false) });
        items.push({ separator: true });
        items.push({
            icon: "delete",
            text: Tr.tr("ctx_trash"),
            shortcut: "Del",
            action: () => {
                fileOps.trashFiles([p]);
                if (!mediaViewer.removePathFromPlaylist(p) && win.standaloneMediaMode)
                    win.close();
            }
        });
        if (AppController.showPermanentDelete) {
            items.push({
                icon: "delete_forever",
                text: Tr.tr("ctx_delete_perm"),
                shortcut: "Shift+Del",
                destructive: true,
                action: () => {
                    confirmDialog.openConfirm(
                        Tr.tr("dlg_delete_title"),
                        Tr.arg1("dlg_delete_one", fileName),
                        Tr.tr("btn_delete_perm"),
                        true,
                        () => {
                            tabModel.hidePathsInAllTabs([p]);
                            fileOps.deleteFilesPermanently([p]);
                            if (!mediaViewer.removePathFromPlaylist(p) && win.standaloneMediaMode)
                                win.close();
                        }
                    );
                }
            });
        }
        items.push({ separator: true });
        items.push({ icon: "info", text: Tr.tr("ctx_properties"), shortcut: "Alt+Enter", action: () => propertiesDialog.openForPaths([p]) });
        win.injectPluginMenuItems("media_viewer", { filePath: p, paths: [p], isVideo: Boolean(mediaViewer.isVideo) }, items, null);
        ctxMenu.open(wx, wy, items);
    }

    function openContextMenuForText(wx: real, wy: real): void {
        const p = textViewer.filePath;
        if (!p)
            return;
        const fileName = p.split("/").pop() || p;
        const items = [];
        if (AppController.windowMode === "single" && !win.winCfg.isPickerMode) {
            items.push({
                icon: win.standaloneTextMode ? "folder" : "visibility_off",
                fill: win.standaloneTextMode ? 1 : 0,
                text: Tr.tr(win.standaloneTextMode ? "player_show_ui" : "player_hide_ui"),
                action: () => {
                    if (win.standaloneTextMode) {
                        win.openInExplorerFromViewer("text", textViewer.filePath);
                    } else {
                        win.standaloneTextMode = true;
                        win.winCfg.windowRole = "media";
                        win.winCfg.windowSubRole = "text";
                    }
                }
            });
            items.push({ separator: true });
        } else if (AppController.windowMode === "balanced" && !win.winCfg.isPickerMode && win.standaloneTextMode &&
                AppController.hasOtherExplorerWindow(win.winCfg.windowInstanceId)) {
            items.push({
                icon: "input",
                text: Tr.tr("player_move_to_main"),
                action: () => win.moveStandaloneToMainWindow("text")
            });
        }
        items.push({ icon: "apps", text: Tr.tr("ctx_open_with"), action: () => openWithDialog.openForPaths([p]) });
        items.push({ separator: true });
        items.push({
            icon: "delete",
            text: Tr.tr("ctx_trash"),
            shortcut: "Del",
            action: () => {
                fileOps.trashFiles([p]);
                textViewer.forceClose();
                if (win.standaloneTextMode) {
                    win.forceClosing = true;
                    win.close();
                }
            }
        });
        if (AppController.showPermanentDelete) {
            items.push({
                icon: "delete_forever",
                text: Tr.tr("ctx_delete_perm"),
                shortcut: "Shift+Del",
                destructive: true,
                action: () => {
                    confirmDialog.openConfirm(
                        Tr.tr("dlg_delete_title"),
                        Tr.arg1("dlg_delete_one", fileName),
                        Tr.tr("btn_delete_perm"),
                        true,
                        () => {
                            tabModel.hidePathsInAllTabs([p]);
                            fileOps.deleteFilesPermanently([p]);
                            textViewer.forceClose();
                            if (win.standaloneTextMode) {
                                win.forceClosing = true;
                                win.close();
                            }
                        }
                    );
                }
            });
        }
        items.push({ separator: true });
        items.push({ icon: "info", text: Tr.tr("ctx_properties"), shortcut: "Alt+Enter", action: () => propertiesDialog.openForPaths([p]) });
        win.injectPluginMenuItems("text_viewer", { filePath: p, paths: [p], editing: Boolean(textViewer.editing) }, items, null);
        ctxMenu.open(wx, wy, items);
    }

    function openContextMenuForPluginFile(p: string, wx: real, wy: real): void {
        if (!p)
            return;
        const fileName = p.split("/").pop() || p;
        const items = [];
        if (AppController.windowMode === "balanced" && !win.winCfg.isPickerMode && win.standalonePluginViewerMode &&
                AppController.hasOtherExplorerWindow(win.winCfg.windowInstanceId)) {
            items.push({
                icon: "input",
                text: Tr.tr("player_move_to_main"),
                action: () => win.moveStandalonePluginViewerToMain()
            });
        }
        items.push({ icon: "apps", text: Tr.tr("ctx_open_with"), action: () => openWithDialog.openForPaths([p]) });
        items.push({ separator: true });
        items.push({
            icon: "delete",
            text: Tr.tr("ctx_trash"),
            shortcut: "Del",
            action: () => {
                fileOps.trashFiles([p]);
                win.closePluginViewer();
            }
        });
        if (AppController.showPermanentDelete) {
            items.push({
                icon: "delete_forever",
                text: Tr.tr("ctx_delete_perm"),
                shortcut: "Shift+Del",
                destructive: true,
                action: () => {
                    confirmDialog.openConfirm(
                        Tr.tr("dlg_delete_title"),
                        Tr.arg1("dlg_delete_one", fileName),
                        Tr.tr("btn_delete_perm"),
                        true,
                        () => {
                            tabModel.hidePathsInAllTabs([p]);
                            fileOps.deleteFilesPermanently([p]);
                            win.closePluginViewer();
                        }
                    );
                }
            });
        }
        items.push({ separator: true });
        items.push({ icon: "info", text: Tr.tr("ctx_properties"), shortcut: "Alt+Enter", action: () => propertiesDialog.openForPaths([p]) });
        ctxMenu.open(wx, wy, items);
    }

    function openContextMenuForMusic(wx: real, wy: real): void {
        const p = bottomDock.currentPath;
        if (!p)
            return;
        const fileName = p.split("/").pop() || p;
        const items = [];
        if (AppController.windowMode === "single" && !win.winCfg.isPickerMode) {
            items.push({
                icon: win.standaloneAudioMode ? "folder" : "visibility_off",
                fill: win.standaloneAudioMode ? 1 : 0,
                text: Tr.tr(win.standaloneAudioMode ? "player_show_ui" : "player_hide_ui"),
                action: () => {
                    if (win.standaloneAudioMode) {
                        win.openInExplorerFromViewer("audio", bottomDock.currentPath);
                    } else {
                        win.standaloneAudioMode = true;
                        win.winCfg.windowRole = "media";
                        win.winCfg.windowSubRole = "audio";
                    }
                }
            });
            items.push({ separator: true });
        } else if (AppController.windowMode === "balanced" && !win.winCfg.isPickerMode && win.standaloneAudioMode &&
                AppController.hasOtherExplorerWindow(win.winCfg.windowInstanceId)) {
            items.push({
                icon: "input",
                text: Tr.tr("player_move_to_main"),
                action: () => win.moveStandaloneToMainWindow("audio")
            });
        }
        items.push({ icon: "apps", text: Tr.tr("ctx_open_with"), action: () => openWithDialog.openForPaths([p]) });
        items.push({ separator: true });
        items.push({ icon: "content_copy", text: Tr.tr("ctx_copy"), shortcut: "Ctrl+C", action: () => AppController.copyToClipboard([p], false) });
        items.push({ separator: true });
        items.push({
            icon: "delete",
            text: Tr.tr("ctx_trash"),
            shortcut: "Del",
            action: () => {
                fileOps.trashFiles([p]);
                bottomDock.pruneMissingTracks();
            }
        });
        if (AppController.showPermanentDelete) {
            items.push({
                icon: "delete_forever",
                text: Tr.tr("ctx_delete_perm"),
                shortcut: "Shift+Del",
                destructive: true,
                action: () => {
                    confirmDialog.openConfirm(
                        Tr.tr("dlg_delete_title"),
                        Tr.arg1("dlg_delete_one", fileName),
                        Tr.tr("btn_delete_perm"),
                        true,
                        () => {
                            tabModel.hidePathsInAllTabs([p]);
                            fileOps.deleteFilesPermanently([p]);
                            bottomDock.pruneMissingTracks();
                        }
                    );
                }
            });
        }
        items.push({ separator: true });
        items.push({ icon: "info", text: Tr.tr("ctx_properties"), shortcut: "Alt+Enter", action: () => propertiesDialog.openForPaths([p]) });
        win.injectPluginMenuItems("music_player", { filePath: p, paths: [p] }, items, null);
        ctxMenu.open(wx, wy, items);
    }

    function openContextMenuForTab(wx: real, wy: real, idx: int): void {
        if (idx < 0 || idx >= tabModel.count)
            return;
        const curPath = tabModel.pathAt(idx);
        const curMode = tabModel.viewModeAt(idx);
        const items = [
            {
                icon: "tab",
                text: Tr.tr("ctx_tab_duplicate"),
                action: () => {
                    win.settingsOpen = false;
                    const vs = win.captureTabViewerStateAt(idx);
                    const newIdx = tabModel.addTab(curPath, true);
                    if (curMode)
                        tabModel.setActiveViewMode(curMode);
                    if (newIdx >= 0 && vs && vs.kind) {
                        const tid = tabModel.tabIdAt(newIdx);
                        if (tid > 0) {
                            const nextStates = Object.assign({}, win.tabViewerStates);
                            nextStates[String(tid)] = vs;
                            win.tabViewerStates = nextStates;
                        }
                        if (vs.kind === "media") {
                            mediaViewer.restoreState(vs);
                        } else if (vs.kind === "text") {
                            textViewer.restoreState(vs);
                        } else if (vs.kind === "plugin_viewer") {
                            win.openPluginViewerInCurrentTab(String(vs.viewerKey || ""), String(vs.filePath || ""), vs);
                        } else if (vs.kind === "plugin_page") {
                            win.openPluginPageInCurrentHost(String(vs.uri || curPath), vs.params || ({}), vs);
                        } else if (vs.kind === "audio" && AppController.audioPlayerView === "full") {
                            win.audioFullTabId = tid;
                            bottomDock.restoreAudioState(vs);
                        }
                    }
                }
            }
        ];
        if (AppController.windowMode !== "single") {
            items.push({
                icon: "open_in_new",
                text: Tr.tr("ctx_tab_detach"),
                disabled: tabModel.count <= 1,
                action: () => {
                    const vs = win.captureTabViewerStateAt(idx);
                    AppController.openNewExplorerWindow(curPath, curMode, vs || {});
                    win.requestCloseTab(idx);
                }
            });
        }
        items.push({ separator: true });
        items.push({ icon: "close", text: Tr.tr("ctx_tab_close"), shortcut: win.fmtShortcut(AppController.shortcutFor("close_tab")), action: () => win.requestCloseTab(idx) });
        items.push({ icon: "tab_close", text: Tr.tr("ctx_tab_close_others"), disabled: tabModel.count <= 1, action: () => tabModel.closeOtherTabs(idx) });
        win.injectPluginMenuItems("tab", { dirPath: curPath, isPluginTab: tabModel.isPluginTabAt(idx), tabIndex: idx }, items, null);
        ctxMenu.open(wx, wy, items);
    }

    function openContextMenuForTabBarEmpty(wx: real, wy: real): void {
        const curPath = tabModel.activePath;
        const safeNewPath = (curPath === "trash:///" || curPath === "recent:///" || AppController.isArchiveUri(curPath))
            ? AppController.homePath() : curPath;
        const items = [
            { icon: "add", text: Tr.tr("ctx_tab_new"), shortcut: win.fmtShortcut(AppController.shortcutFor("new_tab")), action: () => { win.settingsOpen = false; tabModel.addTab(safeNewPath, true); } }
        ];
        if (AppController.windowMode !== "single")
            items.push({ icon: "open_in_new", text: Tr.tr("ctx_new_window"), shortcut: win.fmtShortcut(AppController.shortcutFor("new_window")), action: () => AppController.openNewExplorerWindow(safeNewPath, tabModel.activeViewMode) });
        win.injectPluginMenuItems("tabbar_empty", { dirPath: safeNewPath }, items, null);
        ctxMenu.open(wx, wy, items);
    }

    // Global Keyboard Shortcuts
    Shortcut {
        sequence: String(AppController.shortcuts["new_tab"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.chromeHidden && !win.winCfg.isPickerMode && AppController.showTabBar
        onActivated: {
            win.settingsOpen = false;
            tabModel.addTab((tabModel.activePath === "trash:///" || tabModel.activePath === "recent:///"
                    || AppController.isArchiveUri(tabModel.activePath)
                    || tabModel.activeIsPluginTab || String(tabModel.activePath || "").startsWith("plugin://"))
                ? AppController.homePath()
                : tabModel.activePath, true);
        }
    }
    Shortcut {
        sequence: String(AppController.shortcuts["close_tab"] || "")
        // qmllint disable missing-property
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.winCfg.isPickerMode
            && (!win.chromeHidden || win.standalonePluginPageMode || win.standalonePluginViewerMode)
            && !(win.pluginPageOpen && pluginPageHost.item && Boolean(pluginPageHost.item.consumesCtrlKeys))
        // qmllint enable missing-property
        onActivated: {
            if (win.standalonePluginPageMode || win.standalonePluginViewerMode)
                win.close();
            else if (!win.chromeHidden)
                win.requestCloseTab(tabModel.activeIndex);
        }
    }
    Shortcut {
        sequence: String(AppController.shortcuts["next_tab"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.chromeHidden && !win.winCfg.isPickerMode
        onActivated: {
            win.settingsOpen = false;
            tabModel.nextTab();
        }
    }
    Shortcut {
        sequence: String(AppController.shortcuts["prev_tab"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.chromeHidden && !win.winCfg.isPickerMode
        onActivated: {
            win.settingsOpen = false;
            tabModel.prevTab();
        }
    }
    Shortcut {
        sequence: String(AppController.shortcuts["edit_path"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen && !mediaViewer.open && !textViewer.open && !win.pluginViewerOpen && !win.pluginPageOpen && !win.builtInTerminalOpen && !win.chromeHidden
        onActivated: navBar.enterPathEdit()
    }
    Shortcut {
        sequence: String(AppController.shortcuts["search"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen && !win.pluginPageOpen && !win.builtInTerminalOpen
        onActivated: {
            if (win.pluginViewerOpen && pluginViewerHost.item) {
                // qmllint disable missing-property
                if (typeof pluginViewerHost.item.openSearch === "function")
                    pluginViewerHost.item.openSearch();
                // qmllint enable missing-property
                return;
            }
            if (textViewer.open) {
                textViewer.openSearch();
                return;
            }
            if (win.standaloneMediaMode)
                return;
            if (mediaViewer.open)
                mediaViewer.close();
            win.settingsOpen = false;
            navBar.openSearch();
        }
    }
    Shortcut {
        sequence: String(AppController.shortcuts["save"] || "")
        enabled: sequence.length > 0 && (textViewer.open || win.pluginViewerOpen) && !win.builtInTerminalOpen && !win.shortcutsBlocked
        onActivated: {
            if (win.pluginViewerOpen && pluginViewerHost.item) {
                // qmllint disable missing-property
                if (typeof pluginViewerHost.item.saveFile === "function")
                    pluginViewerHost.item.saveFile();
                // qmllint enable missing-property
            } else {
                textViewer.saveFile();
            }
        }
    }
    Shortcut {
        sequence: String(AppController.shortcuts["toggle_hidden"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen && !mediaViewer.open && !textViewer.open && !win.pluginViewerOpen && !win.pluginPageOpen && !win.builtInTerminalOpen
        onActivated: if (tabModel.activeModel) tabModel.activeModel.showHidden = !tabModel.activeModel.showHidden
    }
    Shortcut {
        sequence: String(AppController.shortcuts["copy"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen && !mediaViewer.open && !textViewer.open && !win.pluginViewerOpen && !win.pluginPageOpen && !win.builtInTerminalOpen && !navBar.editingPath && folderView.renamingPath === "" && !navBar.searchFocused
        onActivated: if (tabModel.activeModel && !tabModel.activeModel.isTrash) AppController.copyToClipboard(tabModel.activeModel.selectedPaths(), false)
    }
    Shortcut {
        sequence: String(AppController.shortcuts["cut"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen && !mediaViewer.open && !textViewer.open && !win.pluginViewerOpen && !win.pluginPageOpen && !win.builtInTerminalOpen && !navBar.editingPath && folderView.renamingPath === "" && !navBar.searchFocused
        onActivated: if (tabModel.activeModel && !tabModel.activeModel.isTrash && !tabModel.activeModel.isArchive && !tabModel.activeModel.isRecent) AppController.copyToClipboard(tabModel.activeModel.selectedPaths(), true)
    }
    Shortcut {
        sequence: String(AppController.shortcuts["paste"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen && !mediaViewer.open && !textViewer.open && !win.pluginViewerOpen && !win.pluginPageOpen && !win.builtInTerminalOpen && !navBar.editingPath && folderView.renamingPath === "" && !navBar.searchFocused
        onActivated: {
            if (tabModel.activeModel && !tabModel.activeModel.isTrash && !tabModel.activeModel.isArchive && !tabModel.activeModel.isRecent) {
                AppController.refreshClipboard();
                AppController.pasteFromClipboard(tabModel.activePath, fileOps);
            }
        }
    }
    Shortcut {
        sequence: String(AppController.shortcuts["select_all"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen && !mediaViewer.open && !textViewer.open && !win.pluginViewerOpen && !win.pluginPageOpen && !win.builtInTerminalOpen && !navBar.editingPath && folderView.renamingPath === "" && !navBar.searchFocused
        onActivated: {
            if (!tabModel.activeModel)
                return;
            if (win.winCfg.pickerMode === "open" && win.winCfg.pickerDirectory) {
                const indices = [];
                for (let i = 0; i < tabModel.activeModel.count; ++i) {
                    if (tabModel.activeModel.get(i).isDir)
                        indices.push(i);
                }
                tabModel.activeModel.selectIndices(indices, false);
            } else {
                tabModel.activeModel.selectAll();
            }
        }
    }
    Shortcut {
        sequence: String(AppController.shortcuts["new_folder"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen && !mediaViewer.open && !textViewer.open && !win.pluginViewerOpen && !win.pluginPageOpen && !win.builtInTerminalOpen
        onActivated: win.requestNewFolder()
    }
    Shortcut {
        sequence: String(AppController.shortcuts["rename"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen && !mediaViewer.open && !textViewer.open && !win.pluginViewerOpen && !win.pluginPageOpen && !win.builtInTerminalOpen && !navBar.editingPath && !navBar.searchFocused
        onActivated: folderView.startRenameSelected()
    }
    Shortcut {
        sequence: String(AppController.shortcuts["refresh"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen && !mediaViewer.open && !textViewer.open && !win.pluginViewerOpen && !win.pluginPageOpen && !win.builtInTerminalOpen
        onActivated: tabModel.refresh()
    }
    Shortcut {
        sequence: String(AppController.shortcuts["trash"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen && !mediaViewer.open && !textViewer.open && !win.pluginViewerOpen && !win.pluginPageOpen && !win.builtInTerminalOpen && !navBar.editingPath && folderView.renamingPath === "" && !navBar.searchFocused
        onActivated: win.requestTrashOrDelete(false)
    }
    Shortcut {
        sequence: String(AppController.shortcuts["delete_perm"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen && !mediaViewer.open && !textViewer.open && !win.pluginViewerOpen && !win.pluginPageOpen && !win.builtInTerminalOpen && !navBar.editingPath && folderView.renamingPath === "" && !navBar.searchFocused
        onActivated: win.requestTrashOrDelete(true)
    }
    Shortcut {
        sequence: String(AppController.shortcuts["go_back"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen && !mediaViewer.open && !textViewer.open && !win.pluginViewerOpen && !win.pluginPageOpen && !win.builtInTerminalOpen
        onActivated: tabModel.goBack()
    }
    Shortcut {
        sequence: String(AppController.shortcuts["go_forward"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen && !mediaViewer.open && !textViewer.open && !win.pluginViewerOpen && !win.pluginPageOpen && !win.builtInTerminalOpen
        onActivated: tabModel.goForward()
    }
    Shortcut {
        sequence: String(AppController.shortcuts["go_up"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen && !mediaViewer.open && !textViewer.open && !win.pluginViewerOpen && !win.pluginPageOpen && !win.builtInTerminalOpen
        onActivated: tabModel.goUp()
    }
    Shortcut {
        sequence: String(AppController.shortcuts["media_close"] || "")
        enabled: sequence.length > 0 && mediaViewer.open && !mediaViewer.isFullscreen && !win.standaloneMediaMode && !win.shortcutsBlocked
        onActivated: win.closeMediaViewer()
    }
    Shortcut {
        sequence: String(AppController.shortcuts["properties"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen && !mediaViewer.open && !textViewer.open && !win.pluginViewerOpen && !win.pluginPageOpen && !win.builtInTerminalOpen
        onActivated: {
            const m = tabModel.activeModel;
            if (m && !m.isTrash) {
                const paths = m.selectedPaths();
                if (paths.length > 0)
                    propertiesDialog.openForPaths(paths);
                else if (tabModel.activePath.length > 0)
                    propertiesDialog.openForPaths([tabModel.activePath]);
            }
        }
    }
    Shortcut {
        sequence: String(AppController.shortcuts["new_window"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.winCfg.isPickerMode && AppController.windowMode !== "single"
        onActivated: {
            const cur = tabModel.activePath;
            const safePath = (cur === "trash:///" || cur === "recent:///" || AppController.isArchiveUri(cur)
                || tabModel.activeIsPluginTab || String(cur || "").startsWith("plugin://"))
                ? AppController.homePath() : cur;
            AppController.openNewExplorerWindow(safePath, tabModel.activeViewMode);
        }
    }
    Shortcut {
        sequence: String(AppController.shortcuts["go_home"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen && !mediaViewer.open && !textViewer.open && !win.pluginViewerOpen && !win.pluginPageOpen && !win.builtInTerminalOpen
        onActivated: tabModel.navigate(AppController.homePath())
    }
    Shortcut {
        sequence: String(AppController.shortcuts["toggle_sidebar"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.chromeHidden && !win.hideSidebarForPluginTab && !win.fullscreenActive && !win.standaloneMode
        onActivated: win.sidebarHidden = !win.sidebarHidden
    }
    Shortcut {
        sequence: String(AppController.shortcuts["view_list"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen && win.shownStage === "folder" && !navBar.editingPath && !navBar.searchFocused
        onActivated: tabModel.activeViewMode = "list"
    }
    Shortcut {
        sequence: String(AppController.shortcuts["view_grid"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen && win.shownStage === "folder" && !navBar.editingPath && !navBar.searchFocused
        onActivated: tabModel.activeViewMode = "grid"
    }
    Shortcut {
        sequence: String(AppController.shortcuts["open_terminal"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen && !win.winCfg.isPickerMode && !win.builtInTerminalOpen
        onActivated: win.openTerminalInNest(tabModel.activePath)
    }
    Shortcut {
        sequence: String(AppController.shortcuts["open_settings"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.winCfg.isPickerMode && !win.standaloneMode
        onActivated: win.settingsOpen = !win.settingsOpen
    }
    Shortcut {
        sequence: String(AppController.shortcuts["new_file"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen && win.shownStage === "folder" && tabModel.activeModel && !tabModel.activeModel.isTrash && !tabModel.activeModel.isArchive && !tabModel.activeModel.isRecent
        onActivated: win.requestNewFile()
    }
    Shortcut {
        sequence: String(AppController.shortcuts["copy_path"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen && !mediaViewer.open && !textViewer.open && !win.pluginViewerOpen && !win.pluginPageOpen && !win.builtInTerminalOpen && !navBar.editingPath && folderView.renamingPath === "" && !navBar.searchFocused
        onActivated: {
            const m = tabModel.activeModel;
            if (!m)
                return;
            const paths = m.selectedPaths();
            if (paths.length > 0)
                AppController.copyTextToClipboard(paths.join("\n"));
            else if (tabModel.activePath.length > 0)
                AppController.copyTextToClipboard(tabModel.activePath);
        }
    }
    Shortcut {
        sequence: String(AppController.shortcuts["duplicate"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen && win.shownStage === "folder" && tabModel.activeModel && !tabModel.activeModel.isTrash && !tabModel.activeModel.isArchive && !tabModel.activeModel.isRecent && !navBar.editingPath && folderView.renamingPath === "" && !navBar.searchFocused
        onActivated: {
            const paths = tabModel.activeModel.selectedPaths();
            if (paths.length > 0)
                fileOps.duplicateFiles(paths);
        }
    }
    Shortcut {
        sequence: String(AppController.shortcuts["invert_selection"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen && win.shownStage === "folder" && tabModel.activeModel && !navBar.editingPath && folderView.renamingPath === "" && !navBar.searchFocused
        onActivated: {
            const m = tabModel.activeModel;
            const indices = [];
            for (let i = 0; i < m.count; ++i) {
                if (!m.isSelected(i))
                    indices.push(i);
            }
            m.selectIndices(indices, false);
        }
    }
    Shortcut {
        sequence: String(AppController.shortcuts["media_mute"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked
            && ((mediaViewer.open && mediaViewer.isVideo)
                || (bottomDock.musicOpen && !win.settingsOpen && !navBar.editingPath && folderView.renamingPath === ""
                    && !navBar.searchFocused && !textViewer.open && !win.builtInTerminalOpen
                    && !win.pluginPageOpen && !win.pluginViewerOpen && !(win.shownStage === "folder" && folderView.typeAheadActive)))
        onActivated: {
            if (mediaViewer.open && mediaViewer.isVideo)
                mediaViewer.toggleMute();
            else if (bottomDock.musicOpen)
                bottomDock.toggleMusicMute();
        }
    }
    Shortcut {
        sequence: String(AppController.shortcuts["undo"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen && !mediaViewer.open && !textViewer.open && !win.pluginViewerOpen && !win.pluginPageOpen && !win.builtInTerminalOpen && !navBar.editingPath && folderView.renamingPath === "" && !navBar.searchFocused
        onActivated: fileOps.undo()
    }
    Shortcut {
        sequence: String(AppController.shortcuts["redo"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen && !mediaViewer.open && !textViewer.open && !win.pluginViewerOpen && !win.pluginPageOpen && !win.builtInTerminalOpen && !navBar.editingPath && folderView.renamingPath === "" && !navBar.searchFocused
        onActivated: fileOps.redo()
    }
    Shortcut {
        sequence: String(AppController.shortcuts["media_prev"] || "")
        enabled: sequence.length > 0 && mediaViewer.open && !win.shortcutsBlocked
        onActivated: {
            const now = Date.now();
            if (mediaViewer.isVideo) {
                if (now - win.lastVideoArrowMs < 300)
                    return;
                win.lastVideoArrowMs = now;
                mediaViewer.seekRelative(-5000);
            } else {
                if (now - win.lastPhotoArrowMs < 280)
                    return;
                win.lastPhotoArrowMs = now;
                mediaViewer.prev();
            }
        }
    }
    Shortcut {
        sequence: String(AppController.shortcuts["media_next"] || "")
        enabled: sequence.length > 0 && mediaViewer.open && !win.shortcutsBlocked
        onActivated: {
            const now = Date.now();
            if (mediaViewer.isVideo) {
                if (now - win.lastVideoArrowMs < 300)
                    return;
                win.lastVideoArrowMs = now;
                mediaViewer.seekRelative(5000);
            } else {
                if (now - win.lastPhotoArrowMs < 280)
                    return;
                win.lastPhotoArrowMs = now;
                mediaViewer.next();
            }
        }
    }
    Shortcut {
        sequence: String(AppController.shortcuts["media_play_pause"] || "")
        enabled: sequence.length > 0 && !win.shortcutsBlocked
            && ((mediaViewer.open && mediaViewer.isVideo)
                || (bottomDock.musicOpen && !win.settingsOpen && !navBar.editingPath && folderView.renamingPath === ""
                    && !navBar.searchFocused && !textViewer.open && !win.builtInTerminalOpen
                    && !win.pluginPageOpen && !win.pluginViewerOpen && !(win.shownStage === "folder" && folderView.typeAheadActive)))
        onActivated: {
            if (mediaViewer.open && mediaViewer.isVideo)
                mediaViewer.toggleVideoPlayPause();
            else if (bottomDock.musicOpen)
                bottomDock.togglePlayPause();
        }
    }
    Shortcut {
        sequence: String(AppController.shortcuts["media_fullscreen"] || "")
        enabled: sequence.length > 0 && mediaViewer.open && !win.shortcutsBlocked
        onActivated: mediaViewer.toggleFullscreen()
    }
    Instantiator {
        model: win.winCfg.isPickerMode ? [] : PluginManager.shortcuts

        delegate: Shortcut {
            required property var modelData
            sequence: String(modelData.sequence || "")
            enabled: sequence.length > 0 && !win.shortcutsBlocked && !win.settingsOpen
                && (String(modelData.scope || modelData.context || "") !== "folder" || win.shownStage === "folder")
            onActivated: {
                const ctx = {
                    activePath: tabModel.activePath,
                    dirPath: tabModel.activePath,
                    selectedPaths: tabModel.activeModel ? tabModel.activeModel.selectedPaths() : []
                };
                win.executePluginAction(modelData, ctx);
            }
        }
    }

    Shortcut {
        sequence: "Escape"
        // qmllint disable missing-property
        enabled: ctxMenu.expanded || win.anyModalOpen
            || !(win.pluginPageOpen && pluginPageHost.item && Boolean(pluginPageHost.item.consumesEscape))
        // qmllint enable missing-property
        onActivated: {
            if (ctxMenu.expanded)
                ctxMenu.close();
            else if (confirmDialog.open)
                confirmDialog.open = false;
            else if (inputDialog.open)
                inputDialog.open = false;
            else if (compressDialog.open)
                compressDialog.close();
            else if (formatDialog.open)
                formatDialog.close();
            else if (propertiesDialog.open)
                propertiesDialog.close();
            else if (openWithDialog.open)
                openWithDialog.close();
            else if (win.pluginViewerOpen) {
                if (pluginViewerHost.item) {
                    // qmllint disable missing-property
                    if (typeof pluginViewerHost.item.handleEscape === "function" && pluginViewerHost.item.handleEscape())
                        return;
                    if (typeof pluginViewerHost.item.requestClose === "function") {
                        pluginViewerHost.item.requestClose(() => win.closePluginViewer());
                        return;
                    }
                    // qmllint enable missing-property
                }
                win.closePluginViewer();
            } else if (win.pluginPageOpen) {
                if (pluginPageHost.item) {
                    // qmllint disable missing-property
                    if (typeof pluginPageHost.item.handleEscape === "function" && pluginPageHost.item.handleEscape())
                        return;
                    // Wait: interactive terminals need Escape passed to shell! Only close non-fullscreen/back-enabled inline pages if no handleEscape
                    if (pluginPageHost.item.consumesEscape)
                        return;
                    if (typeof pluginPageHost.item.requestClose === "function") {
                        pluginPageHost.item.requestClose(() => win.closePluginPage());
                        return;
                    }
                    // qmllint enable missing-property
                }
                if (!win.standalonePluginPageMode)
                    win.closePluginPage();
            } else if (win.builtInTerminalOpen) {
                if (builtInTerminalLoader.item) {
                    // qmllint disable missing-property
                    if (typeof builtInTerminalLoader.item.handleEscape === "function")
                        builtInTerminalLoader.item.handleEscape();
                    // qmllint enable missing-property
                }
                return;
            } else if (textViewer.open) {
                if (textViewer.searchOpen)
                    textViewer.closeSearch();
                else if (win.standaloneTextMode)
                    win.close();
                else
                    textViewer.requestClose(() => {});
            } else if (navBar.searchOpen)
                navBar.closeSearch(true);
            else if (mediaViewer.open) {
                if (mediaViewer.isFullscreen)
                    mediaViewer.toggleFullscreen();
                else if (win.standaloneMediaMode)
                    win.close();
                else
                    win.closeMediaViewer();
            } else if (win.settingsOpen)
                settingsPage.goBack();
            else if (win.shownStage === "audio" && !win.standaloneAudioMode)
                bottomDock.stopMusic();
            else if (win.inlineExtractActive)
                win.cancelInlineExtract();
            else if (win.winCfg.isPickerMode) {
                win.forceClosing = true;
                win.winCfg.cancelPicker();
            }
        }
    }

    // Translucent M3E base surface (identical in explorer, standalone viewer, and fullscreen)
    Rectangle {
        id: surfaceBg

        anchors.fill: parent
        radius: (!win.fullscreenActive && win.frameless && win.visibility === Window.Windowed) ? Tokens.rounding.large : 0
        color: win.fullscreenActive ? Colours.palette.m3scrim : Colours.tPalette.m3surface

        Behavior on color {
            CAnim {}
        }
    }

    // Mouse Back/Forward navigation
    MouseArea {
        anchors.fill: parent
        z: -5
        acceptedButtons: Qt.BackButton | Qt.ForwardButton
        onPressed: mouse => {
            if (textViewer.open || mediaViewer.open || win.pluginViewerOpen || win.pluginPageOpen || win.builtInTerminalOpen || win.settingsOpen)
                return;
            if (mouse.button === Qt.BackButton)
                tabModel.goBack();
            else if (mouse.button === Qt.ForwardButton)
                tabModel.goForward();
        }
    }

    Item {
        id: rootContainer

        anchors.fill: parent

        property color blobColour: Colours.tPalette.m3surfaceContainerLow
        property real chromeReveal: (win.chromeHidden || win.hideSidebarForPluginTab || win.sidebarHidden) ? 0 : 1
        readonly property bool tabBarShown: !win.chromeHidden && win.shownWorkspace !== "settings" && !win.hideTabBarForPluginTab && !win.winCfg.isPickerMode && AppController.showTabBar
        readonly property bool sidebarExpandShown: win.sidebarHidden && !win.chromeHidden && !win.hideSidebarForPluginTab && !win.fullscreenActive
        readonly property bool sidebarToggleShown: !win.chromeHidden && !win.hideSidebarForPluginTab && !win.fullscreenActive && !win.standaloneMode && (tabBarShown || win.sidebarHidden)
        readonly property real topBezelHeight: win.fullscreenActive ? 0 : Tokens.padding.medium
        readonly property real tabPillInset: Math.round((tabBar.implicitHeight - 32) * 0.5)
        readonly property real tabRowTopOffset: topBezelHeight + Tokens.padding.small - tabPillInset
        readonly property real tabRowPad: Tokens.padding.small - tabPillInset
        readonly property real contentTopMargin: win.fullscreenActive
            ? 0
            : (tabBarShown ? (tabRowTopOffset + tabBar.implicitHeight + tabRowPad) : Tokens.padding.medium)
        readonly property real leftBezelW: Tokens.padding.medium + chromeReveal * (sidebar.width + sidebar.anchors.margins * 2 - Tokens.padding.medium)
        readonly property real bottomBezelHeight: win.fullscreenActive
            ? 0
            : (Tokens.padding.medium + bottomDock.bezelExtraHeight)

        Behavior on chromeReveal {
            enabled: Tokens.animationsEnabled && !win.fullscreenActive && !win.skipNextStageAnim
            NumberAnimation { duration: 240; easing.type: Easing.OutCubic }
        }

        Behavior on blobColour {
            CAnim {}
        }

        TapHandler {
            onTapped: eventPoint => {
                if (navBar.editingPath && navBar.containsPathEditorPoint(eventPoint.scenePosition.x, eventPoint.scenePosition.y))
                    return;
                rootContainer.focus = true;
            }
        }

        HoverHandler {
            enabled: win.fullscreenActive
            onPointChanged: {
                if (!win.fsPointReady) {
                    win.lastFsMouseX = point.position.x;
                    win.lastFsMouseY = point.position.y;
                    win.fsPointReady = true;
                    return;
                }
                win.wakeFsHud(point.position.x, point.position.y);
            }
        }

        // Single-alpha composited bezel layer eliminates double-alpha overlap between mainBezel & windowBtnRect
        Item {
            id: bezelLayer

            anchors.fill: parent
            visible: !win.fullscreenActive
            layer.enabled: rootContainer.blobColour.a < 0.999
            opacity: rootContainer.blobColour.a

            BlobGroup {
                id: blobGroup

                smoothing: Tokens.rounding.medium
                color: Qt.rgba(rootContainer.blobColour.r, rootContainer.blobColour.g, rootContainer.blobColour.b, 1.0)
            }

            BlobInvertedRect {
                id: mainBezel

                anchors.fill: parent
                group: blobGroup
                opacity: 1.0
                radius: Tokens.rounding.large

                borderLeft: rootContainer.leftBezelW
                borderRight: Tokens.padding.medium
                borderTop: rootContainer.topBezelHeight
                borderBottom: rootContainer.bottomBezelHeight
            }

            BlobRect {
                id: sidebarExpandBlob

                visible: rootContainer.sidebarExpandShown && !rootContainer.tabBarShown
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.margins: 0

                group: visible ? blobGroup : null
                opacity: 1.0
                radius: Tokens.rounding.medium

                implicitWidth: sidebarToggleBtn.implicitWidth + Tokens.padding.extraSmall * 2
                implicitHeight: sidebarToggleBtn.implicitHeight + Tokens.padding.extraSmall
            }

            BlobRect {
                id: windowBtnRect

                visible: !win.fullscreenActive && (mainBezel.borderTop < windowBtnRect.implicitHeight + blobGroup.smoothing)
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 0

                group: visible ? blobGroup : null
                opacity: 1.0
                radius: Tokens.rounding.medium

                implicitWidth: windowControlsRow.implicitWidth + Tokens.padding.extraSmall * 2
                implicitHeight: windowControlsRow.implicitHeight + Tokens.padding.extraSmall
            }
        }

        IconButton {
            id: sidebarToggleBtn

            visible: rootContainer.sidebarToggleShown
            implicitWidth: 32
            implicitHeight: 32
            padding: 0
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.leftMargin: rootContainer.tabBarShown
                ? (rootContainer.leftBezelW + Tokens.padding.small)
                : Tokens.padding.extraSmall
            anchors.topMargin: rootContainer.tabBarShown
                ? (rootContainer.tabRowTopOffset + Math.max(0, Math.round((tabBar.implicitHeight - implicitHeight) * 0.5)))
                : Math.round(Tokens.padding.extraSmall * 0.5)
            z: 20
            icon: win.sidebarHidden ? "arrow_right" : "arrow_left"
            type: IconButton.Text
            isRound: true
            label.fill: 1
            font: Tokens.font.icon.size(20).build()
            inactiveOnColour: hovered ? Colours.palette.m3onSurface : Colours.palette.m3onSurfaceVariant
            onClicked: win.sidebarHidden = !win.sidebarHidden

            label.scale: pressed ? 0.8 : 1

            Behavior on label.scale {
                Anim {}
            }
        }

        // Invisible top drag strip for standalone / borderless top bezel
        Item {
            id: standaloneTopDragStrip

            visible: win.standaloneMode && !win.fullscreenActive && !win.anyModalOpen
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: windowControlsRow.left
            height: rootContainer.contentTopMargin + Tokens.padding.medium + Tokens.dp(36) + Tokens.padding.medium
            z: 25

            DragHandler {
                target: null
                dragThreshold: 4
                onActiveChanged: {
                    if (active)
                        win.startSystemMove();
                }
            }

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton
                onPressed: win.startSystemMove()
            }
        }

        TabBar {
            id: tabBar

            visible: rootContainer.tabBarShown
            opacity: visible ? 1 : 0
            z: 18
            anchors.top: parent.top
            anchors.topMargin: rootContainer.tabRowTopOffset
            anchors.left: parent.left
            anchors.leftMargin: sidebarToggleBtn.visible
                ? (sidebarToggleBtn.x + sidebarToggleBtn.width + Tokens.spacing.extraSmall)
                : (rootContainer.leftBezelW + Tokens.padding.medium)
            anchors.right: windowControlsRow.left
            anchors.rightMargin: Tokens.padding.medium
            win: win
            tabModel: tabModel
            fileOps: fileOps
            dragController: dragController
            closeTabGuard: idx => win.requestCloseTab(idx)
            onTabInteracted: {
                win.settingsOpen = false;
            }
            onTabContextRequested: (wx, wy, idx) => win.openContextMenuForTab(wx, wy, idx)
            onEmptyAreaContextRequested: (wx, wy) => win.openContextMenuForTabBarEmpty(wx, wy)
        }

        // Window Controls (Close always shown; Minimize & Maximize configurable & auto-set by WM type on first launch)
        RowLayout {
            id: windowControlsRow

            visible: !win.fullscreenActive
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.topMargin: Math.round(Tokens.padding.extraSmall * 0.5)
            anchors.rightMargin: Tokens.padding.extraSmall
            z: 20
            spacing: 0

            IconButton {
                visible: AppController.showWindowControls
                icon: "horizontal_rule"
                type: IconButton.Text
                label.fill: 0
                font: Tokens.font.icon.medium
                inactiveOnColour: hovered ? Colours.palette.m3onSurface : Colours.palette.m3onSurfaceVariant
                stateLayer.opacity: 0
                onClicked: win.showMinimized()

                label.scale: pressed ? 0.8 : 1

                Behavior on label.scale {
                    Anim {}
                }
            }

            IconButton {
                visible: AppController.showWindowControls
                icon: win.visibility === Window.Maximized ? "filter_none" : "crop_square"
                type: IconButton.Text
                label.fill: 0
                font: Tokens.font.icon.medium
                inactiveOnColour: hovered ? Colours.palette.m3onSurface : Colours.palette.m3onSurfaceVariant
                stateLayer.opacity: 0
                onClicked: {
                    if (win.visibility === Window.Maximized)
                        win.showNormal();
                    else
                        win.showMaximized();
                }

                label.scale: pressed ? 0.8 : 1

                Behavior on label.scale {
                    Anim {}
                }
            }

            IconButton {
                id: windowBtn

                icon: "close"
                type: IconButton.Text
                label.fill: 0
                inactiveOnColour: hovered ? Colours.palette.m3error : Colours.palette.m3onSurfaceVariant
                stateLayer.opacity: 0
                onClicked: win.close()

                label.scale: pressed ? 0.8 : 1

                Behavior on label.scale {
                    Anim {}
                }
            }
        }

        // Left Navigation Rail / Pane (Material 3 Expressive navigation rail)
        Sidebar {
            id: sidebar

            visible: !win.fullscreenActive && rootContainer.chromeReveal > 0.01
            opacity: rootContainer.chromeReveal
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.margins: win.outerPad
            width: win.sidebarWidth

            transform: Translate {
                x: (1 - rootContainer.chromeReveal) * -28
            }

            win: win
            tabModel: tabModel
            placesModel: placesModel
            fileOps: fileOps
            dragController: dragController
            settingsActive: win.settingsOpen
            showSettings: !win.winCfg.isPickerMode
            hideTrash: win.winCfg.isPickerMode || win.inlineExtractActive

            onNavigateRequested: path => {
                if ((win.winCfg.isPickerMode || win.inlineExtractActive) && path === "trash:///")
                    return;
                win.withLeaveViewerGuard(() => {
                    win.settingsOpen = false;
                    tabModel.navigate(path);
                });
            }
            onAddTabRequested: path => {
                if ((win.winCfg.isPickerMode || win.inlineExtractActive) && path === "trash:///")
                    return;
                win.openFolderSecondary(path);
            }
            onSettingsClicked: {
                win.settingsOpen = !win.settingsOpen;
            }
            onPlaceContextRequested: (wx, wy, place) => win.openContextMenuForPlace(wx, wy, place)
            onBookmarkContextRequested: (wx, wy, path, label) => {
                const items = [
                    { icon: "folder_open", text: Tr.tr("ctx_open"), action: () => win.withLeaveViewerGuard(() => { win.settingsOpen = false; tabModel.navigate(path); }) },
                    { icon: win.secondaryOpenIcon(), text: win.secondaryOpenLabel(), action: () => win.openFolderSecondary(path) },
                    { separator: true },
                    { icon: "bookmark_remove", text: Tr.tr("bookmark_remove"), destructive: true, action: () => placesModel.removeBookmark(path) }
                ];
                win.injectPluginMenuItems("sidebar_bookmark", { dirPath: path, label: label }, items, null);
                ctxMenu.open(wx, wy, items);
            }
            onDriveContextRequested: (wx, wy, drv) => win.openContextMenuForDrive(wx, wy, drv)
            onEmptyContextRequested: (wx, wy) => {
                if (win.winCfg.isPickerMode)
                    return;
                const items = [
                    {
                        icon: "settings",
                        fill: 1,
                        text: Tr.tr("settings"),
                        action: () => { win.settingsOpen = true; }
                    }
                ];
                if (!win.standaloneMode) {
                    items.push({
                        icon: "left_panel_close",
                        text: Tr.tr("ctx_hide_panel"),
                        action: () => { win.sidebarHidden = true; }
                    });
                }
                ctxMenu.open(wx, wy, items);
            }
            onUnlockDriveRequested: drv => win.promptUnlockDrive(drv)
            onEjectDriveRequested: drv => win.requestEjectDrive(drv)
            onUnmountDriveRequested: drv => {
                const objPath = drv ? String(drv.dbusObjectPath || "") : "";
                if (objPath)
                    placesModel.unmountDrive(objPath);
            }
        }

        // Cutout Content Workspace (sibling of BottomDock so fullscreen blur captures cleanly without self-feedback)
        Item {
            id: workspacePane

            visible: true
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.leftMargin: win.fullscreenActive ? 0 : rootContainer.leftBezelW
            anchors.rightMargin: win.fullscreenActive ? 0 : Tokens.padding.medium
            anchors.topMargin: rootContainer.contentTopMargin
            anchors.bottomMargin: win.fullscreenActive ? 0 : rootContainer.bottomBezelHeight
            clip: true

            Item {
                id: workspaceHost

                anchors.fill: parent

                transform: Translate {
                    id: workspaceHostTranslate

                    y: 0
                }

                ColumnLayout {
                    id: filesView

                    anchors.fill: parent
                    spacing: Tokens.spacing.small
                    visible: win.shownWorkspace === "files"
                    enabled: visible

                    transform: Translate {
                        id: stageHostTranslate

                        y: 0
                    }

                    NavBar {
                        id: navBar

                        z: 50
                        visible: !win.chromeHidden && (win.shownStage === "folder" || (win.shownStage === "plugin_page" && win.pluginPageShowNavBar))
                        Layout.fillWidth: true
                        Layout.topMargin: rootContainer.tabBarShown ? 0 : Tokens.padding.small
                        Layout.leftMargin: (!rootContainer.tabBarShown && rootContainer.sidebarExpandShown)
                            ? Math.max(Tokens.padding.medium, sidebarExpandBlob.width - Tokens.padding.medium + Tokens.padding.small)
                            : Tokens.padding.medium
                        Layout.rightMargin: rootContainer.tabBarShown
                            ? Tokens.padding.medium
                            : Math.max(Tokens.padding.medium, windowBtnRect.width - Tokens.padding.medium + Tokens.padding.small)
                        tabModel: tabModel
                        placesModel: placesModel
                        dragController: dragController
                        isPickerMode: win.winCfg.isPickerMode
                        onCrumbContextRequested: (wx, wy, path, label) => win.openContextMenuForCrumb(wx, wy, path, label)
                        onOverflowMenuRequested: (wx, wy) => win.openOverflowMenuForNavBar(wx, wy)
                    }

                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true

                        Item {
                            id: stageHost

                            anchors.fill: parent

                            FolderView {
                                id: folderView

                                anchors.fill: parent
                                visible: win.shownStage === "folder"
                                enabled: visible

                                tabModel: tabModel
                                fileOps: fileOps
                                mimeApps: mimeApps
                                dragController: dragController
                                winCfg: win.winCfg
                                contextTargetIndex: win.contextMenuIndex
                                pickerMode: win.winCfg.pickerMode
                                pickerExtractMode: win.winCfg.pickerExtractMode
                                blockFileActivation: win.inlineExtractActive
                                pickerDirectoryMode: win.winCfg.pickerDirectory

                                onContextMenuRequested: (wx, wy, idx) => win.openContextMenuForFolder(wx, wy, idx)
                                onOpenArchiveRequested: archivePath => win.openArchivePath(archivePath, false)
                                onOpenFolderInNewTabRequested: path => win.openFolderSecondary(path)
                                onEmptyTrashRequested: win.requestEmptyTrash()
                                onOpenVisualMediaRequested: (items, startPath) => {
                                    if (!win.winCfg.isPickerMode && AppController.windowMode === "multi") {
                                        let idx = -1;
                                        for (let i = 0; i < (items ? items.length : 0); ++i) {
                                            if (items[i].path === startPath) {
                                                idx = i;
                                                break;
                                            }
                                        }
                                        AppController.openInSeparateWindow("media", startPath, {
                                            kind: "media",
                                            playlist: items,
                                            currentIndex: Math.max(0, idx)
                                        });
                                    } else {
                                        mediaViewer.openItem(items, startPath);
                                    }
                                }
                                onOpenAudioMediaRequested: (tracks, startPath) => {
                                    if (!win.winCfg.isPickerMode && AppController.windowMode === "multi") {
                                        AppController.openInSeparateWindow("audio", startPath, {
                                            tracks: tracks,
                                            currentPath: startPath
                                        });
                                    } else {
                                        win.openAudioTracksInExplorer(tracks, startPath);
                                    }
                                }
                                onOpenTextFileRequested: filePath => {
                                    if (!win.winCfg.isPickerMode && AppController.windowMode === "multi")
                                        AppController.openInSeparateWindow("text", filePath, {});
                                    else
                                        textViewer.openFile(filePath);
                                }
                                onOpenPluginViewerRequested: (viewerKey, filePath) => win.openPluginViewer(viewerKey, filePath)
                                onOpenArchiveEntryRequested: (arcPath, innerPath, name) => win.openArchiveEntryWithPrompt(arcPath, innerPath, name)
                                onPickerEntryHighlighted: (path, name, isDir) => {
                                    if (win.winCfg.pickerMode === "save" && !win.winCfg.pickerExtractMode && !isDir && name)
                                        bottomDock.setPickerSuggestedText(name);
                                }
                            }

                            // Unified In-App / Standalone / Fullscreen Media Viewer
                            MediaViewer {
                                id: mediaViewer

                                anchors.fill: parent
                                z: 10
                                visible: win.shownStage === "media"
                                enabled: visible
                                standalone: win.standaloneMediaMode
                                hudVisible: !win.fullscreenActive || win.fsHudVisible
                                topRightReserve: rootContainer.tabBarShown ? 0 : windowBtnRect.width
                                topHeaderTopMargin: rootContainer.tabBarShown ? 0 : Tokens.padding.medium

                                onCloseRequested: win.closeMediaViewer()
                                onOpenInExplorerRequested: currentPath => win.openInExplorerFromViewer("media", currentPath)
                                onContextMenuRequested: (wx, wy) => win.openContextMenuForMedia(wx, wy)
                                onPlaybackStarted: {
                                    if (!win.standaloneMediaMode)
                                        bottomDock.fadeOutForVideo();
                                }
                                onMprisReleased: bottomDock.syncMusicMpris()
                                onDetachRequested: (items, idx, posMs, mutedState) => {
                                    win.standaloneMediaMode = true;
                                    win.winCfg.windowRole = "media";
                                    win.winCfg.windowSubRole = "media";
                                }
                                onFullscreenToggled: fs => {
                                    if (fs) {
                                        if (win.standaloneMediaMode && mediaViewer.isVideo)
                                            AppController.pauseMusicInOtherWindows(win.winCfg.windowInstanceId);
                                        win.preFullscreenVisibility = (!AppController.nativeTilingWm && win.visibility === Window.Maximized)
                                            ? Window.Maximized : Window.Windowed;
                                        win.showFullScreen();
                                    } else {
                                        if (!AppController.nativeTilingWm && win.preFullscreenVisibility === Window.Maximized)
                                            win.showMaximized();
                                        else
                                            win.showNormal();
                                    }
                                }
                            }

                            // Built-in Text Viewer & Simple Editor
                            TextViewer {
                                id: textViewer

                                anchors.fill: parent
                                z: 11
                                visible: win.shownStage === "text"
                                enabled: visible
                                standalone: win.standaloneTextMode
                                topRightReserve: rootContainer.tabBarShown ? 0 : windowBtnRect.width
                                topHeaderTopMargin: rootContainer.tabBarShown ? 0 : Tokens.padding.medium

                                onCloseRequested: textViewer.forceClose()
                                onOpenInExplorerRequested: currentPath => win.openInExplorerFromViewer("text", currentPath)
                                onConfirmDialogRequested: (h, b, a, d, cb) => confirmDialog.openConfirm(h, b, a, d, cb)
                                onContextMenuRequested: (wx, wy, items, subIdx) => {
                                    if (subIdx >= 0)
                                        ctxMenu.openWithSubmenu(wx, wy, items, subIdx);
                                    else
                                        ctxMenu.open(wx, wy, items);
                                }
                                onToastRequested: msg => win.showCornerNotice(msg)
                                onErrorRequested: msg => win.openErrorDialog(msg, null)
                            }

                            // Built-in Inline Terminal (opt-in via Settings)
                            Loader {
                                id: builtInTerminalLoader

                                anchors.fill: parent
                                z: 11
                                active: win.builtInTerminalOpen || win.shownStage === "terminal"
                                visible: win.shownStage === "terminal"
                                enabled: visible
                                asynchronous: false
                                source: "BuiltInTerminal.qml"

                                onLoaded: {
                                    if (win.builtInTerminalOpen && win.builtInTerminalPendingDir.length > 0 && item) {
                                        // qmllint disable missing-property
                                        item.openInDir(win.builtInTerminalPendingDir);
                                        // qmllint enable missing-property
                                    }
                                }

                                Connections {
                                    target: builtInTerminalLoader.item
                                    function onCloseRequested(): void {
                                        if (builtInTerminalLoader.item) {
                                            // qmllint disable missing-property
                                            builtInTerminalLoader.item.closeTerminal();
                                            // qmllint enable missing-property
                                        }
                                        win.builtInTerminalOpen = false;
                                        win.builtInTerminalPendingDir = "";
                                    }
                                    function onContextMenuRequested(wx: real, wy: real, items: var): void {
                                        ctxMenu.open(wx, wy, items);
                                    }
                                }
                            }

                            // Standalone Audio Player with Caelestia Dashboard 45-bar Equalizer
                            Loader {
                                id: audioStandaloneView

                                anchors.fill: parent
                                z: 12
                                active: win.shownStage === "audio" || win.standaloneAudioMode
                                visible: win.shownStage === "audio"
                                enabled: visible
                                asynchronous: false

                                sourceComponent: Component {
                                    AudioStandaloneView {
                                        dock: bottomDock
                                        topRightReserve: rootContainer.tabBarShown ? 0 : windowBtnRect.width
                                        topHeaderTopMargin: rootContainer.tabBarShown ? 0 : Tokens.padding.medium
                                        showBackButton: !win.standaloneAudioMode
                                        onCloseRequested: bottomDock.stopMusic()
                                    }
                                }
                            }

                            // Lazy Plugin Viewer Host
                            Loader {
                                id: pluginViewerHost

                                anchors.fill: parent
                                z: 13
                                active: win.pluginViewerOpen && win.pluginViewerUrl.length > 0
                                visible: win.shownStage === "plugin_viewer"
                                enabled: visible
                                asynchronous: false
                                source: active ? win.pluginViewerUrl : ""

                                onStatusChanged: {
                                    if (status === Loader.Error)
                                        win.pluginViewerError = Tr.tr("plugins_load_error");
                                    else if (status === Loader.Ready)
                                        win.pluginViewerError = "";
                                }

                                onLoaded: win.configurePluginHostItem(
                                    item,
                                    win.pluginViewerPluginId,
                                    win.standalonePluginViewerMode || AppController.windowMode === "multi",
                                    win._pendingPluginViewerState,
                                    win.pluginViewerFilePath,
                                    null,
                                    false
                                )
                            }

                            // Plugin Viewer Error Card Fallback
                            Rectangle {
                                anchors.fill: parent
                                z: 13
                                visible: win.shownStage === "plugin_viewer" && win.pluginViewerError.length > 0
                                radius: Tokens.rounding.large
                                color: Colours.palette.m3surfaceContainer

                                ColumnLayout {
                                    anchors.centerIn: parent
                                    width: Math.min(parent.width - Tokens.padding.large * 2, 420)
                                    spacing: Tokens.spacing.medium

                                    MaterialIcon {
                                        Layout.alignment: Qt.AlignHCenter
                                        text: "error_outline"
                                        font: Tokens.font.icon.size(42).build()
                                        color: Colours.palette.m3error
                                    }

                                    StyledText {
                                        Layout.fillWidth: true
                                        horizontalAlignment: Text.AlignHCenter
                                        wrapMode: Text.WordWrap
                                        text: win.pluginViewerError
                                        font: Tokens.font.body.medium
                                        color: Colours.palette.m3onSurface
                                    }

                                    RowLayout {
                                        Layout.alignment: Qt.AlignHCenter
                                        spacing: Tokens.spacing.small

                                        StyledRect {
                                            visible: !(win.standalonePluginViewerMode || AppController.windowMode === "multi")
                                            implicitWidth: errBackLbl.implicitWidth + Tokens.padding.large * 2
                                            implicitHeight: 36
                                            radius: Tokens.rounding.full
                                            color: Colours.palette.m3primary

                                            StyledText {
                                                id: errBackLbl
                                                anchors.centerIn: parent
                                                text: Tr.tr("btn_back")
                                                color: Colours.palette.m3onPrimary
                                                font: Tokens.font.label.medium
                                            }
                                            MouseArea {
                                                anchors.fill: parent
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: win.closePluginViewer()
                                            }
                                        }
                                    }
                                }
                            }

                            // Lazy Plugin Page Host
                            Loader {
                                id: pluginPageHost

                                anchors.fill: parent
                                z: 14
                                active: win.pluginPageOpen && win.pluginPageUrl.length > 0
                                visible: win.shownStage === "plugin_page"
                                enabled: visible
                                asynchronous: false
                                source: active ? win.pluginPageUrl : ""

                                onStatusChanged: {
                                    if (status === Loader.Error)
                                        win.pluginPageError = Tr.tr("plugins_load_error");
                                    else if (status === Loader.Ready)
                                        win.pluginPageError = "";
                                }

                                onLoaded: win.configurePluginHostItem(
                                    item,
                                    win.pluginPagePluginId,
                                    win.standalonePluginPageMode || AppController.windowMode === "multi",
                                    win._pendingPluginPageState,
                                    "",
                                    win.pluginPageParams,
                                    true
                                )
                            }

                            // Plugin Page Error Card Fallback
                            Rectangle {
                                anchors.fill: parent
                                z: 14
                                visible: win.shownStage === "plugin_page" && win.pluginPageError.length > 0
                                radius: Tokens.rounding.large
                                color: Colours.palette.m3surfaceContainer

                                ColumnLayout {
                                    anchors.centerIn: parent
                                    width: Math.min(parent.width - Tokens.padding.large * 2, 420)
                                    spacing: Tokens.spacing.medium

                                    MaterialIcon {
                                        Layout.alignment: Qt.AlignHCenter
                                        text: "error_outline"
                                        font: Tokens.font.icon.size(42).build()
                                        color: Colours.palette.m3error
                                    }

                                    StyledText {
                                        Layout.fillWidth: true
                                        horizontalAlignment: Text.AlignHCenter
                                        wrapMode: Text.WordWrap
                                        text: win.pluginPageError
                                        font: Tokens.font.body.medium
                                        color: Colours.palette.m3onSurface
                                    }

                                    StyledRect {
                                        visible: !(win.standalonePluginPageMode || AppController.windowMode === "multi")
                                        Layout.alignment: Qt.AlignHCenter
                                        implicitWidth: pageErrBackLbl.implicitWidth + Tokens.padding.large * 2
                                        implicitHeight: 36
                                        radius: Tokens.rounding.full
                                        color: Colours.palette.m3primary

                                        StyledText {
                                            id: pageErrBackLbl
                                            anchors.centerIn: parent
                                            text: Tr.tr("btn_back")
                                            color: Colours.palette.m3onPrimary
                                            font: Tokens.font.label.medium
                                        }
                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: win.closePluginPage()
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                Loader {
                    id: settingsPage

                    property string _pendingSubPage: ""

                    Timer {
                        id: settingsUnloadTimer
                        interval: 400
                        repeat: false
                        onTriggered: AppController.trimMemory()
                    }

                    Connections {
                        target: win
                        function onSettingsOpenChanged() {
                            if (win.settingsOpen || win.shownWorkspace === "settings")
                                settingsUnloadTimer.stop();
                            else if (settingsPage.item)
                                settingsUnloadTimer.restart();
                        }
                        function onShownWorkspaceChanged() {
                            if (win.settingsOpen || win.shownWorkspace === "settings")
                                settingsUnloadTimer.stop();
                            else if (settingsPage.item)
                                settingsUnloadTimer.restart();
                        }
                    }

                    function openSubPage(name: string): void {
                        settingsUnloadTimer.stop();
                        _pendingSubPage = name;
                        if (item) {
                            item.openSubPage(name);
                            _pendingSubPage = "";
                        }
                    }

                    function goBack(): void {
                        if (item)
                            item.goBack();
                    }

                    anchors.fill: parent
                    active: !win.winCfg.isPickerMode && !win.standaloneMode && (win.settingsOpen || win.shownWorkspace === "settings" || _pendingSubPage.length > 0 || settingsUnloadTimer.running)
                    visible: win.shownWorkspace === "settings" && !win.chromeHidden && !win.winCfg.isPickerMode
                    enabled: visible
                    asynchronous: false

                    onLoaded: {
                        if (_pendingSubPage.length > 0 && item) {
                            if (_pendingSubPage.startsWith("plugins:"))
                                item.openPluginSettings(_pendingSubPage.substring(8));
                            else
                                item.openSubPage(_pendingSubPage);
                            _pendingSubPage = "";
                        }
                    }

                    sourceComponent: Component {
                        SettingsPage {
                            topRightReserve: rootContainer.tabBarShown ? 0 : windowBtnRect.width
                            onBackRequested: {
                                settingsPage._pendingSubPage = "";
                                win.settingsOpen = false;
                            }
                            onInstallPluginArchiveRequested: PluginManager.openInstallPluginPicker()
                            onConfirmDialogRequested: (h, b, a, d, cb) => confirmDialog.openConfirm(h, b, a, d, cb)

                            Connections {
                                target: PluginManager
                                function onPluginArchivePicked(archivePath: string, info: var): void {
                                    const doInstall = () => {
                                        const res = PluginManager.installPluginArchive(archivePath);
                                        if (res && res.ok)
                                            win.showCornerNotice(Tr.tr("plugins_install_ok"));
                                        else
                                            win.openErrorDialog((res && res.error) ? String(res.error) : Tr.tr("plugins_install_fail"), null);
                                    };
                                    const perms = (info && info.permissions) ? info.permissions : [];
                                    if (perms.length > 0) {
                                        const permLabel = p => {
                                            switch (String(p)) {
                                            case "native_library": return Tr.tr("plugins_perm_native");
                                            case "run_processes": return Tr.tr("plugins_perm_process");
                                            case "override_builtin_viewers": return Tr.tr("plugins_perm_override_viewer");
                                            case "override_terminal": return Tr.tr("plugins_perm_override_terminal");
                                            case "desktop_integration": return Tr.tr("plugins_perm_desktop");
                                            case "network": return Tr.tr("plugins_perm_network");
                                            default: return String(p);
                                            }
                                        };
                                        const lines = [];
                                        for (let i = 0; i < perms.length; ++i)
                                            lines.push("• " + permLabel(perms[i]));
                                        const title = Tr.tr("plugins_install_title") + " — " + String((info && (info.name || info.id)) || "");
                                        confirmDialog.openConfirm(
                                            title,
                                            Tr.arg1("plugins_enable_body", lines.join("\n")),
                                            Tr.tr("plugins_install_btn"),
                                            false,
                                            doInstall
                                        );
                                    } else {
                                        doInstall();
                                    }
                                }
                                function onPluginInstallFinished(ok: bool, message: string): void {
                                    if (ok)
                                        win.showCornerNotice(message);
                                    else
                                        win.openErrorDialog(message, null);
                                }
                            }
                        }
                    }
                }
            }

            CurrentItem {
                id: cornerBadge

                anchors.right: parent.right
                anchors.bottom: parent.bottom
                z: 80
                opacity: (!win.fullscreenActive && !win.settingsOpen) ? 1 : 0
                fillColour: rootContainer.blobColour
                text: {
                    if (win.shownStage === "folder" && tabModel.activeModel)
                        return tabModel.activeModel.selectionSummary;
                    return "";
                }
            }

            CurrentItem {
                id: noticeBadge

                anchors.left: parent.left
                anchors.bottom: parent.bottom
                alignLeft: true
                z: 81
                maxWidth: Math.max(Tokens.dp(120), workspacePane.width * 0.55)
                opacity: (!win.fullscreenActive && !win.settingsOpen) ? 1 : 0
                fillColour: rootContainer.blobColour
                text: win.cornerNoticeText
            }
        }

        // Unified Bottom Dock (Ops Status, Trash Banner, Clipboard Banner, Photo/Video/Text controls, Music Player)
        BottomDock {
            id: bottomDock

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: win.fullscreenActive ? 0 : rootContainer.leftBezelW
            anchors.rightMargin: win.fullscreenActive ? 0 : Tokens.padding.medium
            anchors.bottomMargin: win.fullscreenActive ? 0 : Tokens.padding.medium
            z: 50

            activeModel: tabModel.activeModel
            fileOps: fileOps
            standaloneMode: win.standaloneMode
            winCfg: win.winCfg
            standaloneAudioMode: win.standaloneAudioMode
            fullAudioStage: win.shownStage === "audio" && !win.standaloneAudioMode
            fullscreenMode: win.fullscreenActive
            hudVisible: !win.fullscreenActive || win.fsHudVisible
            settingsOpen: win.settingsOpen
            mediaViewer: mediaViewer
            textViewer: textViewer
            inlineExtractMode: win.inlineExtractActive
            pluginViewerOpen: win.pluginViewerOpen
            pluginPageOpen: win.pluginPageOpen
            pluginStageItem: win.pluginPageOpen ? pluginPageHost.item : (win.pluginViewerOpen ? pluginViewerHost.item : null)
            pluginStageDockUrl: win.pluginPageOpen ? win.pluginPageDockUrl : (win.pluginViewerOpen ? win.pluginViewerDockUrl : "")
            pluginStageApi: win.createPluginWindowApi(win.pluginPageOpen ? win.pluginPagePluginId : win.pluginViewerPluginId)
            pluginApiProvider: pid => win.createPluginWindowApi(pid)

            onEmptyTrashRequested: win.requestEmptyTrash()
            onDeleteSelectedTrashRequested: win.requestTrashOrDelete(true)
            onMusicPlaybackStarted: mediaViewer.pauseVideo()
            onMusicContextRequested: (wx, wy) => win.openContextMenuForMusic(wx, wy)
            onTextContextRequested: (wx, wy) => win.openContextMenuForText(wx, wy)
            onDetachPhotoRequested: win.openDetachedPhoto()
            onDetachVideoRequested: win.openDetachedVideo()
            onDetachTextRequested: win.openDetachedText()
            onDetachAudioRequested: win.openDetachedAudio()
            onMoveMediaToMainRequested: win.moveStandaloneToMainWindow("media")
            onMoveTextToMainRequested: win.moveStandaloneToMainWindow("text")
            onMoveAudioToMainRequested: win.moveStandaloneToMainWindow("audio")
            onToggleMediaStandaloneRequested: {
                if (win.standaloneMediaMode) {
                    win.openInExplorerFromViewer("media", mediaViewer.currentPath);
                } else {
                    win.standaloneMediaMode = true;
                    win.winCfg.windowRole = "media";
                    win.winCfg.windowSubRole = "media";
                }
            }
            onToggleTextStandaloneRequested: {
                if (win.standaloneTextMode) {
                    win.openInExplorerFromViewer("text", textViewer.filePath);
                } else {
                    win.standaloneTextMode = true;
                    win.winCfg.windowRole = "media";
                    win.winCfg.windowSubRole = "text";
                }
            }
            onToggleAudioStandaloneRequested: {
                if (win.standaloneAudioMode) {
                    win.openInExplorerFromViewer("audio", bottomDock.currentPath);
                } else {
                    win.standaloneAudioMode = true;
                    win.winCfg.windowRole = "media";
                    win.winCfg.windowSubRole = "audio";
                }
            }
            onMusicOpenChanged: {
                if (!musicOpen) {
                    win.audioFullTabId = -1;
                    if (win.standaloneAudioMode) {
                        if (win.winCfg.startupAudioStandalone) {
                            win.forceClosing = true;
                            win.close();
                        } else {
                            win.standaloneAudioMode = false;
                            win.winCfg.windowRole = "explorer";
                        }
                    }
                }
            }
            onPasteClipboardRequested: {
                AppController.refreshClipboard();
                AppController.pasteFromClipboard(tabModel.activePath, fileOps);
            }
            onRevealFileRequested: filePath => win.navigateAndRevealFile(filePath)
            onExtractArchiveRequested: {
                const m = tabModel.activeModel;
                if (!m || !m.isArchive || !m.archiveFilePath)
                    return;
                const innerList = [];
                if (m.selectedCount > 0) {
                    const sel = m.selectedPaths();
                    for (let i = 0; i < sel.length; ++i) {
                        const parts = AppController.parseArchiveUri(sel[i]);
                        if (parts.valid && parts.innerPath.length > 0)
                            innerList.push(parts.innerPath);
                    }
                }
                win.beginInlineExtract(m.archiveFilePath, innerList);
            }
            onInlineExtractConfirmRequested: folderName => win.confirmInlineExtract(folderName)
            onInlineExtractCancelRequested: win.cancelInlineExtract()
            onPickerConfirmRequested: textValue => win.handlePickerConfirm(textValue)
            onPickerCancelRequested: {
                win.forceClosing = true;
                win.winCfg.cancelPicker();
            }
            onPickerFilterChanged: exts => {
                win.pickerActiveFilters = exts || [];
                win.applyFilterExtensionsToActiveModel();
            }
        }

        // Unified window-level DropArea (preserves folder highlights/animations and file D&D)
        DropArea {
            id: windowDropArea

            anchors.fill: parent
            keys: ["text/uri-list", "application/x-nest-archive-uris"]

            function droppedPathsFor(evt: var): var {
                const fmts = evt.formats || [];
                const arcMime = (fmts.indexOf("application/x-nest-archive-uris") >= 0)
                    ? evt.getDataAsString("application/x-nest-archive-uris") : "";
                return AppController.extractDropPaths(evt.hasUrls ? evt.urls : [], arcMime);
            }

            onEntered: drag => {
                if (win.fullscreenActive || win.settingsOpen) {
                    drag.accepted = false;
                    return;
                }
                const p = droppedPathsFor(drag);
                if (p.length === 0) {
                    drag.accepted = false;
                    return;
                }
                drag.accept();
                const copyMode = drag.proposedAction === Qt.CopyAction;
                const suspiciousOrigin = dragController.ownsNativeDrag && drag.x === 0 && drag.y === 0;
                dragController.beginExternalHover(p, drag.x, drag.y, copyMode, !suspiciousOrigin);
            }

            onPositionChanged: drag => {
                const p = droppedPathsFor(drag);
                const copyMode = drag.proposedAction === Qt.CopyAction;
                if (p.length > 0)
                    dragController.beginExternalHover(p, drag.x, drag.y, copyMode, true);
                else
                    dragController.updateHover(drag.x, drag.y);
            }

            onExited: {
                dragController.hoveredTargetPath = "";
                dragController.hoveredTargetLabel = "";
                dragController.hasPointerPos = false;
                dragController.hoveredTabIndex = -1;
                tabHoverSwitchTimer.stop();
                if (!dragController.ownsNativeDrag)
                    dragController.endExternalDrag();
            }

            onDropped: drop => {
                const p = droppedPathsFor(drop);
                const copyMode = drop.proposedAction === Qt.CopyAction;
                if (p.length > 0)
                    dragController.beginExternalHover(p, drop.x, drop.y, copyMode, true);
                const target = dragController.hoveredTargetPath;
                dragController.endExternalDrag();
                if (p.length === 0)
                    return;
                const anyArc = p.some(item => AppController.isArchiveUri(item));
                if (target.length > 0) {
                    if (target === "trash:///") {
                        if (!anyArc) {
                            drop.accept();
                            fileOps.trashFiles(p);
                        }
                        return;
                    }
                    drop.accept();
                    AppController.transferOrExtractPaths(p, target, fileOps, copyMode);
                    return;
                }
                const fpt = folderView.mapFromItem(windowDropArea, drop.x, drop.y);
                const insideFolder = fpt.x >= 0 && fpt.y >= 0 && fpt.x <= folderView.width && fpt.y <= folderView.height;
                if (insideFolder && !win.settingsOpen && !mediaViewer.open && !textViewer.open && !win.pluginViewerOpen && !win.pluginPageOpen
                        && tabModel.activeModel && !tabModel.activeModel.isTrash
                        && !tabModel.activeModel.isArchive && !tabModel.activeModel.isRecent) {
                    const cur = dragController.cleanPath(tabModel.activePath) || "/";
                    const allSameDir = !anyArc && p.every(item => dragController.parentDirOf(item) === cur);
                    if (anyArc || copyMode || !allSameDir) {
                        drop.accept();
                        AppController.transferOrExtractPaths(p, tabModel.activePath, fileOps, copyMode);
                    }
                }
            }
        }

        // Overlays
        ContextMenu {
            id: ctxMenu
            onExpandedChanged: {
                if (!expanded)
                    win.contextMenuIndex = -1;
            }
        }

        ConfirmDialog {
            id: confirmDialog
        }

        InputDialog {
            id: inputDialog
        }

        Item {
            id: conflictDialog

            anchors.fill: parent
            z: 920
            readonly property bool open: loader.item ? loader.item.open : false

            function openConflict(jid: int, sPath: string, dPath: string, sMeta: string, dMeta: string, dirFlag: bool): void {
                loader.active = true;
                if (loader.item)
                    loader.item.openConflict(jid, sPath, dPath, sMeta, dMeta, dirFlag);
            }

            function openLocalConflict(dPath: string, dirFlag: bool, cb: var): void {
                loader.active = true;
                if (loader.item)
                    loader.item.openLocalConflict(dPath, dirFlag, cb);
            }

            Timer {
                id: conflictUnloadTimer
                interval: 400
                onTriggered: if (loader.item && !loader.item.open) loader.active = false
            }

            Connections {
                target: loader.item
                function onOpenChanged(): void {
                    if (loader.item && loader.item.open)
                        conflictUnloadTimer.stop();
                    else
                        conflictUnloadTimer.restart();
                }
            }

            Loader {
                id: loader

                anchors.fill: parent
                active: false
                asynchronous: false

                sourceComponent: Component {
                    ConflictDialog {
                        fileOps: fileOps
                    }
                }
            }
        }

        Item {
            id: compressDialog

            anchors.fill: parent
            z: 910
            readonly property bool open: compressLoader.item ? compressLoader.item.open : false

            function openForPaths(paths: var, parentDir: string): void {
                compressLoader.active = true;
                if (compressLoader.item)
                    compressLoader.item.openForPaths(paths, parentDir);
            }

            function close(): void {
                if (compressLoader.item)
                    compressLoader.item.open = false;
            }

            Timer {
                id: compressUnloadTimer
                interval: 400
                onTriggered: if (compressLoader.item && !compressLoader.item.open) compressLoader.active = false
            }

            Connections {
                target: compressLoader.item
                function onOpenChanged(): void {
                    if (compressLoader.item && compressLoader.item.open)
                        compressUnloadTimer.stop();
                    else
                        compressUnloadTimer.restart();
                }
            }

            Loader {
                id: compressLoader

                anchors.fill: parent
                active: false
                asynchronous: false

                sourceComponent: Component {
                    CompressDialog {
                        onCompressAccepted: (sources, destArchivePath, formatId, password, encryptNames) => {
                            fileOps.compressFiles(sources, destArchivePath, formatId, password, encryptNames);
                        }
                    }
                }
            }
        }

        Item {
            id: formatDialog

            anchors.fill: parent
            z: 910
            readonly property bool open: formatLoader.item ? formatLoader.item.open : false

            function openForDrive(drv: var): void {
                formatUnloadTimer.stop();
                formatLoader.active = true;
                if (formatLoader.item)
                    formatLoader.item.openForDrive(drv);
            }

            function close(): void {
                if (formatLoader.item)
                    formatLoader.item.open = false;
            }

            function requestFormatDrive(dbusObjectPath: string, driveName: string, fsType: string, label: string, fullErase: bool): void {
                const targetObj = String(dbusObjectPath || "");
                const targetFs = String(fsType || "");
                const targetLabel = String(label || "");
                const targetErase = Boolean(fullErase);
                confirmDialog.openConfirm(
                    Tr.tr("dlg_format_confirm_title"),
                    Tr.arg2("dlg_format_confirm_body", driveName, targetFs.toUpperCase()),
                    Tr.tr("btn_format"),
                    true,
                    () => placesModel.formatDrive(targetObj, targetFs, targetLabel, targetErase)
                );
            }

            Timer {
                id: formatUnloadTimer
                interval: 400
                onTriggered: {
                    if (formatLoader.item && !formatLoader.item.open && !confirmDialog.open)
                        formatLoader.active = false;
                }
            }

            Connections {
                target: formatLoader.item
                function onOpenChanged(): void {
                    if (formatLoader.item && formatLoader.item.open)
                        formatUnloadTimer.stop();
                    else
                        formatUnloadTimer.restart();
                }
            }

            Loader {
                id: formatLoader

                anchors.fill: parent
                active: false
                asynchronous: false

                sourceComponent: Component {
                    FormatDriveDialog {
                        onFormatRequested: (dbusObjectPath, driveName, fsType, label, fullErase) => {
                            formatDialog.requestFormatDrive(dbusObjectPath, driveName, fsType, label, fullErase);
                        }
                    }
                }
            }
        }

        Item {
            id: propertiesDialog

            anchors.fill: parent
            z: 910
            readonly property bool open: propsLoader.item ? propsLoader.item.open : false

            function openForPaths(paths: var): void {
                propsLoader.active = true;
                if (propsLoader.item)
                    propsLoader.item.openForPaths(paths);
            }

            function close(): void {
                if (propsLoader.item)
                    propsLoader.item.close();
            }

            Timer {
                id: propsUnloadTimer
                interval: 400
                onTriggered: if (propsLoader.item && !propsLoader.item.open) propsLoader.active = false
            }

            Connections {
                target: propsLoader.item
                function onOpenChanged(): void {
                    if (propsLoader.item && propsLoader.item.open)
                        propsUnloadTimer.stop();
                    else
                        propsUnloadTimer.restart();
                }
            }

            Loader {
                id: propsLoader

                anchors.fill: parent
                active: false
                asynchronous: false

                sourceComponent: Component {
                    PropertiesDialog {}
                }
            }
        }

        Item {
            id: openWithDialog

            anchors.fill: parent
            z: 915
            readonly property bool open: openWithLoader.item ? openWithLoader.item.open : false

            function openForPaths(paths: var): void {
                openWithLoader.active = true;
                if (openWithLoader.item)
                    openWithLoader.item.openForPaths(paths);
            }

            function close(): void {
                if (openWithLoader.item)
                    openWithLoader.item.open = false;
            }

            Timer {
                id: openWithUnloadTimer
                interval: 400
                onTriggered: if (openWithLoader.item && !openWithLoader.item.open) openWithLoader.active = false
            }

            Connections {
                target: openWithLoader.item
                function onOpenChanged(): void {
                    if (openWithLoader.item && openWithLoader.item.open)
                        openWithUnloadTimer.stop();
                    else
                        openWithUnloadTimer.restart();
                }
            }

            Loader {
                id: openWithLoader

                anchors.fill: parent
                active: false
                asynchronous: false

                sourceComponent: Component {
                    OpenWithDialog {
                        mimeApps: mimeApps
                        onOpenBuiltinRequested: filePath => win.openBuiltinViewerForPath(filePath)
                        onOpenPluginViewerRequested: (viewerKey, filePath) => win.openPluginViewer(viewerKey, filePath)
                    }
                }
            }
        }
    }

    // Subtle crisp hairline + resize edges ONLY on non-tiling floating DEs
    Rectangle {
        anchors.fill: parent
        visible: win.frameless && win.visibility === Window.Windowed
        radius: surfaceBg.radius
        color: "transparent"
        border.width: 1
        border.color: Qt.alpha(Colours.palette.m3outlineVariant, 0.35)
    }

    ResizeEdge {
        edges: Qt.LeftEdge
        cursorShape: Qt.SizeHorCursor
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.topMargin: 10
        anchors.bottomMargin: 10
        width: 5
    }
    ResizeEdge {
        edges: Qt.RightEdge
        cursorShape: Qt.SizeHorCursor
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.topMargin: 38
        anchors.bottomMargin: 10
        width: 5
    }
    ResizeEdge {
        edges: Qt.TopEdge
        cursorShape: Qt.SizeVerCursor
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 10
        anchors.rightMargin: windowBtnRect.width + 6
        height: 5
    }
    ResizeEdge {
        edges: Qt.BottomEdge
        cursorShape: Qt.SizeVerCursor
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 10
        anchors.rightMargin: 10
        height: 5
    }
    ResizeEdge {
        edges: Qt.TopEdge | Qt.LeftEdge
        cursorShape: Qt.SizeFDiagCursor
        anchors.top: parent.top
        anchors.left: parent.left
        width: 10
        height: 10
    }
    ResizeEdge {
        edges: Qt.BottomEdge | Qt.LeftEdge
        cursorShape: Qt.SizeBDiagCursor
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        width: 10
        height: 10
    }
    ResizeEdge {
        edges: Qt.BottomEdge | Qt.RightEdge
        cursorShape: Qt.SizeFDiagCursor
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        width: 10
        height: 10
    }

    component ResizeEdge: MouseArea {
        required property int edges
        z: 980
        enabled: win.frameless && win.visibility === Window.Windowed && !win.fullscreenActive
        visible: enabled
        onPressed: win.startSystemResize(edges)
    }
}
