pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import Nest.Core
import Nest.Components

Item {
    id: root

    property bool open: false
    property bool isFullscreen: false
    property bool standalone: false
    property bool hideBackButton: false
    property bool closeTabMode: false
    property bool hudVisible: true
    property real topLeftReserve: 0
    property real topRightReserve: 0
    property real topHeaderTopMargin: Tokens.padding.medium

    readonly property bool topHeaderHovered: topHeaderHover.hovered

    property var playlist: []
    property int currentIndex: -1
    readonly property int playlistCount: playlist ? playlist.length : 0

    readonly property var currentItem: (currentIndex >= 0 && playlist && currentIndex < playlist.length)
        ? playlist[currentIndex] : null
    readonly property string currentPath: currentItem ? String(currentItem.path) : ""
    readonly property string currentTitle: currentItem ? String(currentItem.displayName || currentItem.name || "") : ""
    readonly property bool isVideo: currentItem ? Boolean(currentItem.isVideo) : false
    readonly property bool isAnimatedImage: {
        if (!currentItem || isVideo)
            return false;
        const mime = String(currentItem.mimeType || "").toLowerCase();
        const low = currentPath.toLowerCase();
        return mime === "image/gif" || low.endsWith(".gif");
    }
    readonly property bool videoPlaying: isVideo && videoPlayer.isPlaying
    readonly property int videoPosition: videoPlayer.position
    readonly property int videoDuration: videoPlayer.duration
    readonly property bool videoSeekable: videoPlayer.seekable

    property real zoom: 1.0
    property real visualZoom: zoom
    property real panX: 0
    property real panY: 0
    property bool muted: false
    readonly property real videoVolume: AppController.mediaVolume
    property real videoRate: 1.0
    property bool panningNow: false
    property bool mediaError: false
    readonly property bool videoFrameReady: videoStageLoader.item ? Boolean(videoStageLoader.item.frameReady) : false
    property int pendingSeekMs: -1
    property bool pendingAutoPlay: true
    property string _pendingHandoffFrom: ""
    property bool showLoader: false
    property bool _reloadingVideo: false
    readonly property int maxPhotoDecodePx: Math.min(3840, Math.max(2048, Math.round(Math.max(Screen.width, Screen.height) * Screen.devicePixelRatio * 1.5)))
    readonly property size photoDecodeSize: (!isVideo && !isAnimatedImage && open && currentPath.length > 0)
        ? AppController.cappedImageSourceSize(currentPath, maxPhotoDecodePx)
        : Qt.size(0, 0)
    property int _stepDirection: 0
    property int _skipAttempts: 0
    property int photoRotationSteps: 0
    property bool _animateRotation: false
    property var _rotationByPath: ({})
    readonly property bool isQuarterTurn: !isVideo && (Math.abs(photoRotationSteps) % 2 === 1)

    readonly property color fsLightOnDark: Colours.light ? Colours.palette.m3surfaceBright : Colours.palette.m3onSurface

    readonly property bool animShouldPlay: root.open && root.visible && !root.isVideo && root.isAnimatedImage
    onAnimShouldPlayChanged: Qt.callLater(restartAnimPlayback)

    function restartAnimPlayback(): void {
        if (!animShouldPlay || animImg.status !== AnimatedImage.Ready) {
            animImg.playing = false;
            return;
        }
        animImg.playing = false;
        animImg.currentFrame = 0;
        animImg.playing = true;
    }

    onVideoPlayingChanged: syncVideoMpris()
    onVideoDurationChanged: syncVideoMpris()
    onVideoSeekableChanged: syncVideoMpris()
    onCurrentPathChanged: syncVideoMpris()
    onIsVideoChanged: {
        if (!isVideo)
            releaseVideoMpris();
        else
            syncVideoMpris();
    }
    onOpenChanged: {
        if (!open)
            releaseVideoMpris();
        else if (isVideo)
            syncVideoMpris();
    }

    Behavior on visualZoom {
        enabled: !root.panningNow
        Anim {
            type: Anim.FastEffects
        }
    }

    readonly property bool photoReady: !isVideo && !mediaError && (isAnimatedImage
        ? animImg.status === AnimatedImage.Ready
        : photoImg.status === Image.Ready)

    readonly property real rawNatW: {
        if (isVideo)
            return (videoStageLoader.item && Number(videoStageLoader.item.sourceWidth) > 0)
                ? Number(videoStageLoader.item.sourceWidth) : 1280;
        const src = isAnimatedImage ? animImg : photoImg;
        return src.implicitWidth > 0 ? src.implicitWidth : 1;
    }
    readonly property real rawNatH: {
        if (isVideo)
            return (videoStageLoader.item && Number(videoStageLoader.item.sourceHeight) > 0)
                ? Number(videoStageLoader.item.sourceHeight) : 720;
        const src = isAnimatedImage ? animImg : photoImg;
        return src.implicitHeight > 0 ? src.implicitHeight : 1;
    }
    readonly property real natW: isQuarterTurn ? rawNatH : rawNatW
    readonly property real natH: isQuarterTurn ? rawNatW : rawNatH
    readonly property real fitScale: (stage.width > 0 && stage.height > 0 && natW > 0 && natH > 0)
        ? Math.min(stage.width / natW, stage.height / natH)
        : 1.0
    readonly property real baseW: Math.max(1, natW * fitScale)
    readonly property real baseH: Math.max(1, natH * fitScale)

    signal closeRequested()
    signal openInExplorerRequested(string currentPath)
    signal fullscreenToggled(bool fs)
    signal playbackStarted()
    signal mprisReleased()
    signal detachRequested(var items, int index, int positionMs, bool mutedState)
    signal contextMenuRequested(real wx, real wy)

    function syncVideoMpris(): void {
        if (!open || !isVideo || currentPath.length === 0)
            return;
        MprisController.updateTrack(
            currentPath,
            currentTitle,
            "",
            "",
            Math.max(0, videoPlayer.duration),
            videoPlaying,
            playlistCount > 1,
            playlistCount > 1,
            videoPlayer.seekable
        );
        MprisController.positionMs = Math.max(0, videoPlayer.position);
    }

    function releaseVideoMpris(): void {
        mprisReleased();
    }

    function formatMs(ms: int): string {
        if (ms < 0)
            return "0:00";
        const totalSec = Math.floor(ms / 1000);
        const hours = Math.floor(totalSec / 3600);
        const mins = Math.floor((totalSec % 3600) / 60);
        const secs = (totalSec % 60).toString().padStart(2, "0");
        if (hours > 0)
            return hours + ":" + mins.toString().padStart(2, "0") + ":" + secs;
        return mins + ":" + secs;
    }

    function fileUrlOf(p: string): string {
        if (!p)
            return "";
        const clean = encodeURI(p).replace(/#/g, "%23").replace(/\?/g, "%3F");
        return "file://" + clean;
    }

    function resetZoom(): void {
        zoom = 1.0;
        panX = 0;
        panY = 0;
    }

    function rotateRight(): void {
        if (isVideo || !photoReady)
            return;
        resetZoom();
        _animateRotation = true;
        photoRotationSteps += 1;
        if (currentPath.length > 0) {
            const nextMap = Object.assign({}, _rotationByPath);
            nextMap[currentPath] = ((photoRotationSteps % 4) + 4) % 4;
            _rotationByPath = nextMap;
        }
    }

    function clampPan(nextZoom: real): void {
        const imgW = root.baseW * nextZoom;
        const imgH = root.baseH * nextZoom;
        const clipW = root.isFullscreen ? stage.width : Math.min(stage.width, imgW);
        const clipH = root.isFullscreen ? stage.height : Math.min(stage.height, imgH);
        const maxX = Math.max(0, (imgW - clipW) * 0.5);
        const maxY = Math.max(0, (imgH - clipH) * 0.5);
        panX = Math.max(-maxX, Math.min(maxX, panX));
        panY = Math.max(-maxY, Math.min(maxY, panY));
    }

    function zoomAt(nextZoom: real, stageX: real, stageY: real): void {
        const clampedZ = Colours.clamp(nextZoom, 1.0, 6.0);
        if (clampedZ <= 1.01) {
            resetZoom();
            return;
        }
        const oldZ = Math.max(0.01, zoom);
        const cx = stageX - stage.width * 0.5;
        const cy = stageY - stage.height * 0.5;
        const ratio = clampedZ / oldZ;
        panX = cx - (cx - panX) * ratio;
        panY = cy - (cy - panY) * ratio;
        zoom = clampedZ;
        clampPan(clampedZ);
    }

    function clearVideoSurface(): void {
        if (videoStageLoader.item && typeof videoStageLoader.item.clearSurface === "function")
            videoStageLoader.item.clearSurface();
    }

    function loadCurrentItem(startPosMs: int, autoPlay: bool): void {
        resetZoom();
        _animateRotation = false;
        photoRotationSteps = (!isVideo && currentPath.length > 0 && _rotationByPath[currentPath] !== undefined)
            ? Number(_rotationByPath[currentPath]) : 0;
        mediaError = false;
        pendingSeekMs = startPosMs > 0 ? startPosMs : -1;
        pendingAutoPlay = autoPlay;

        if (!currentItem || !isVideo) {
            videoPlayer.stop();
            clearVideoSurface();
            if (videoPlayer.source !== "")
                videoPlayer.source = "";
            return;
        }
        const nextUrl = fileUrlOf(currentPath);
        if (videoStageLoader.item && videoPlayer.source !== nextUrl) {
            videoPlayer.stop();
            clearVideoSurface();
            videoPlayer.source = "";
            _reloadingVideo = true;
            AppController.trimMemory();
            Qt.callLater(() => {
                if (!root.open || !root.isVideo || root.fileUrlOf(root.currentPath) !== nextUrl) {
                    root._reloadingVideo = false;
                    return;
                }
                root._reloadingVideo = false;
                videoPlayer.source = nextUrl;
                if (autoPlay) {
                    videoPlayer.play();
                    root.playbackStarted();
                } else {
                    videoPlayer.pause();
                }
                root.syncVideoMpris();
            });
            return;
        }
        videoPlayer.stop();
        clearVideoSurface();
        videoPlayer.source = nextUrl;
        if (autoPlay) {
            videoPlayer.play();
            root.playbackStarted();
        } else {
            videoPlayer.pause();
        }
        syncVideoMpris();
    }

    function openItem(items: var, startPath: string): void {
        _stepDirection = 0;
        _skipAttempts = 0;
        const list = items || [];
        let found = -1;
        for (let i = 0; i < list.length; ++i) {
            if (list[i].path === startPath) {
                found = i;
                break;
            }
        }
        openAt(list, found >= 0 ? found : (list.length > 0 ? 0 : -1), 0, muted);
    }

    function openAt(items: var, index: int, startPosMs: int, startMuted: bool): void {
        _stepDirection = 0;
        _skipAttempts = 0;
        playlist = items || [];
        currentIndex = (index >= 0 && index < playlist.length) ? index : (playlist.length > 0 ? 0 : -1);
        muted = startMuted;
        isFullscreen = false;
        open = currentIndex >= 0;
        if (open)
            loadCurrentItem(startPosMs, true);
    }

    function captureState(): var {
        if (!open || currentIndex < 0 || !playlist || playlist.length === 0)
            return null;
        return {
            kind: "media",
            playlist: playlist,
            currentIndex: currentIndex,
            positionMs: isVideo ? videoPlayer.position : 0,
            wasPlaying: isVideo && videoPlayer.isPlaying,
            muted: muted,
            zoom: zoom,
            panX: panX,
            panY: panY
        };
    }

    function suspend(): void {
        if (isFullscreen) {
            isFullscreen = false;
            fullscreenToggled(false);
        }
        if (isVideo)
            videoPlayer.pause();
        clearVideoSurface();
        open = false;
    }

    function restoreState(st: var): void {
        if (!st || st.kind !== "media" || !st.playlist || st.playlist.length === 0)
            return;
        _stepDirection = 0;
        _skipAttempts = 0;
        const targetPath = (st.currentIndex >= 0 && st.currentIndex < st.playlist.length)
            ? st.playlist[st.currentIndex].path : "";
        const allowResume = !st.fromTabSwitch || AppController.resumeAudioAfterVideo;
        const shouldAutoPlay = (st.wasPlaying !== false) && allowResume;
        let startPos = Math.max(0, Number(st.positionMs || 0));
        if (shouldAutoPlay && typeof st.handoffSentAtMs === "number" && st.handoffSentAtMs > 0)
            startPos += Math.min(2000, Math.max(0, Date.now() - st.handoffSentAtMs));
        _pendingHandoffFrom = st.handoffFrom ? String(st.handoffFrom) : "";
        const sameItem = open && playlist && playlist.length === st.playlist.length && currentPath === targetPath;
        if (!sameItem) {
            playlist = st.playlist;
            currentIndex = Math.max(0, Math.min(playlist.length - 1, st.currentIndex));
            muted = Boolean(st.muted);
            isFullscreen = false;
            open = true;
            loadCurrentItem(startPos, shouldAutoPlay);
        } else {
            open = true;
            if (isVideo) {
                if (startPos > 0 && videoPlayer.seekable)
                    videoPlayer.seekTo(startPos);
                if (shouldAutoPlay) {
                    videoPlayer.play();
                    root.playbackStarted();
                } else {
                    videoPlayer.pause();
                }
            }
            if (_pendingHandoffFrom.length > 0) {
                const fromId = _pendingHandoffFrom;
                _pendingHandoffFrom = "";
                AppController.notifyHandoffComplete(fromId, "video");
            }
            syncVideoMpris();
        }
        if (st.zoom && st.zoom > 1.0) {
            zoom = st.zoom;
            panX = st.panX || 0;
            panY = st.panY || 0;
            clampPan(zoom);
        }
    }

    function updatePlaylistKeepingCurrent(items: var): void {
        const list = items || [];
        if (!currentPath || list.length === 0)
            return;
        let idx = -1;
        for (let i = 0; i < list.length; ++i) {
            if (list[i].path === currentPath) {
                idx = i;
                break;
            }
        }
        if (idx >= 0) {
            playlist = list;
            currentIndex = idx;
        }
    }

    function removePathFromPlaylist(filePath: string): bool {
        if (!playlist || playlist.length === 0) {
            close();
            return false;
        }
        const nextList = [];
        for (let i = 0; i < playlist.length; ++i) {
            if (String(playlist[i].path) !== filePath)
                nextList.push(playlist[i]);
        }
        if (nextList.length === 0) {
            close();
            return false;
        }
        playlist = nextList;
        currentIndex = Math.max(0, Math.min(currentIndex, nextList.length - 1));
        loadCurrentItem(0, true);
        return true;
    }

    function close(): void {
        loaderDelayTimer.stop();
        showLoader = false;
        if (isFullscreen) {
            isFullscreen = false;
            fullscreenToggled(false);
        }
        open = false;
        pendingSeekMs = -1;
        _pendingHandoffFrom = "";
        videoPlayer.stop();
        videoPlayer.source = "";
        clearVideoSurface();
        resetZoom();
        AppController.trimMemory();
    }

    function pauseVideo(): void {
        if (isVideo && videoPlayer.isPlaying)
            videoPlayer.pause();
    }

    function toggleVideoPlayPause(): void {
        if (!isVideo)
            return;
        if (videoPlayer.isPlaying) {
            videoPlayer.pause();
        } else {
            if (videoPlayer.isStopped || videoPlayer.isEndOfMedia)
                videoPlayer.seekTo(0);
            videoPlayer.play();
            root.playbackStarted();
        }
    }

    function seekRelative(deltaMs: int): void {
        if (!isVideo || !videoPlayer.seekable)
            return;
        const dur = Math.max(0, videoPlayer.duration);
        const target = Math.max(0, Math.min(dur, videoPlayer.position + deltaMs));
        videoPlayer.seekTo(target);
        MprisController.notifySeeked(target);
    }

    function seekToMs(ms: int): void {
        if (!isVideo || !videoPlayer.seekable)
            return;
        const dur = Math.max(0, videoPlayer.duration);
        const target = Math.max(0, Math.min(dur, ms));
        videoPlayer.seekTo(target);
        MprisController.notifySeeked(target);
    }

    function toggleMute(): void {
        muted = !muted;
    }

    function handleMediaLoadError(): void {
        if (_stepDirection !== 0 && playlist && playlist.length > 1 && _skipAttempts < playlist.length - 1) {
            _skipAttempts += 1;
            currentIndex = (currentIndex + _stepDirection + playlist.length) % playlist.length;
            Qt.callLater(() => loadCurrentItem(0, true));
            return;
        }
        _stepDirection = 0;
        mediaError = true;
    }

    function next(): void {
        if (!playlist || playlist.length <= 1)
            return;
        _stepDirection = 1;
        _skipAttempts = 0;
        currentIndex = (currentIndex + 1) % playlist.length;
        loadCurrentItem(0, true);
    }

    function prev(): void {
        if (!playlist || playlist.length <= 1)
            return;
        _stepDirection = -1;
        _skipAttempts = 0;
        currentIndex = (currentIndex - 1 + playlist.length) % playlist.length;
        loadCurrentItem(0, true);
    }

    function jumpToIndex(idx: int): void {
        if (!playlist || idx < 0 || idx >= playlist.length || idx === currentIndex)
            return;
        _stepDirection = idx > currentIndex ? 1 : -1;
        _skipAttempts = 0;
        currentIndex = idx;
        loadCurrentItem(0, true);
    }

    function toggleFullscreen(): void {
        isFullscreen = !isFullscreen;
        fullscreenToggled(isFullscreen);
    }

    function requestDetach(): void {
        if (standalone || !open || currentIndex < 0)
            return;
        detachRequested(playlist, currentIndex, isVideo ? videoPlayer.position : 0, muted);
    }

    clip: true

    Connections {
        target: MprisController
        enabled: root.open && root.isVideo

        function onPlayRequested(): void {
            if (!root.videoPlaying)
                root.toggleVideoPlayPause();
        }
        function onPauseRequested(): void {
            root.pauseVideo();
        }
        function onPlayPauseRequested(): void {
            root.toggleVideoPlayPause();
        }
        function onStopRequested(): void {
            videoPlayer.pause();
            videoPlayer.seekTo(0);
        }
        function onNextRequested(): void {
            root.next();
        }
        function onPreviousRequested(): void {
            root.prev();
        }
        function onSeekRelativeMsRequested(deltaMs: int): void {
            root.seekRelative(deltaMs);
        }
        function onSetPositionMsRequested(posMs: int): void {
            root.seekToMs(posMs);
        }
        function onVolumeChangedFromRemote(volume: real): void {
            AppController.mediaVolume = Colours.clamp(volume, 0.0, 1.0);
            root.muted = volume <= 0.01;
        }
    }

    Timer {
        id: loaderDelayTimer

        interval: 160
        repeat: false
        onTriggered: {
            if (root.open && !root.mediaError && !root.isVideo && !root.photoReady) {
                root.showLoader = true;
            }
        }
    }

    readonly property bool loaderCondition: root.open && !root.mediaError && !root.isVideo && !root.photoReady

    onLoaderConditionChanged: {
        if (loaderCondition) {
            loaderDelayTimer.restart();
        } else {
            loaderDelayTimer.stop();
            showLoader = false;
        }
    }

    QtObject {
        id: videoPlayer

        readonly property var _stage: videoStageLoader.item
        readonly property bool isPlaying: _stage ? Boolean(_stage.isPlaying) : false
        readonly property bool isStopped: _stage ? Boolean(_stage.isStopped) : true
        readonly property bool isEndOfMedia: _stage ? Boolean(_stage.isEndOfMedia) : false
        readonly property int duration: _stage ? Number(_stage.duration) : 0
        readonly property int position: _stage ? Number(_stage.position) : 0
        readonly property bool seekable: _stage ? Boolean(_stage.seekable) : false
        property url source: ""

        function play(): void {
            if (_stage)
                _stage.play();
        }

        function pause(): void {
            if (_stage)
                _stage.pause();
        }

        function stop(): void {
            if (_stage)
                _stage.stop();
        }

        function seekTo(ms: int): void {
            if (_stage)
                _stage.seekTo(ms);
        }
    }

    // Flush fullscreen top scrim (opacity fade only, never translated by spring)
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: Tokens.dp(104)
        z: 19
        visible: root.isFullscreen && opacity > 0.01
        opacity: root.hudVisible ? 1.0 : 0.0

        Behavior on opacity {
            Anim {
                type: Anim.FastEffects
            }
        }

        gradient: Gradient {
            GradientStop { position: 0.0; color: Qt.alpha("#000000", 0.74) }
            GradientStop { position: 0.52; color: Qt.alpha("#000000", 0.34) }
            GradientStop { position: 1.0; color: Qt.alpha("#000000", 0.0) }
        }
    }

    // Unified header row: inline at top or auto-hiding overlay in fullscreen, counter in top-right
    Item {
        id: topHeader

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.topMargin: root.isFullscreen ? 0 : root.topHeaderTopMargin
        height: root.isFullscreen ? Tokens.dp(46) : Tokens.dp(36)
        z: 20
        opacity: root.isFullscreen ? (root.hudVisible ? 1.0 : 0.0) : 1.0
        visible: opacity > 0.01
        enabled: opacity > 0.5

        Behavior on opacity {
            Anim {
                type: Anim.FastEffects
            }
        }

        transform: Translate {
            y: (root.isFullscreen && !root.hudVisible) ? -Tokens.dp(14) : 0

            Behavior on y {
                Anim {
                    type: Anim.FastSpatial
                }
            }
        }

        HoverHandler {
            id: topHeaderHover
        }

        MouseArea {
            anchors.fill: parent
            z: -1
            visible: root.standalone && !root.isFullscreen && !AppController.nativeTilingWm
            enabled: root.standalone && !root.isFullscreen && !AppController.nativeTilingWm
            acceptedButtons: Qt.LeftButton
            onPressed: {
                const w = root.Window.window;
                if (w)
                    w.startSystemMove();
            }
            onDoubleClicked: {
                const w = root.Window.window;
                if (!w)
                    return;
                if (w.visibility === Window.Maximized)
                    w.showNormal();
                else
                    w.showMaximized();
            }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: root.isFullscreen
                ? Tokens.padding.medium
                : (root.topLeftReserve > 0 ? Math.max(Tokens.padding.medium, root.topLeftReserve - Tokens.padding.medium + Tokens.padding.small) : Tokens.padding.medium)
            anchors.rightMargin: root.isFullscreen
                ? Tokens.padding.medium
                : (root.topRightReserve > 0 ? Math.max(Tokens.padding.medium, root.topRightReserve - Tokens.padding.medium + Tokens.padding.small) : Tokens.padding.medium)
            spacing: Tokens.spacing.small

            IconButton {
                visible: (!root.standalone && !root.hideBackButton) || root.isFullscreen
                icon: root.isFullscreen ? "arrow_back" : (root.closeTabMode ? "close" : "arrow_back")
                type: IconButton.Text
                isRound: true
                implicitWidth: Tokens.dp(36)
                implicitHeight: Tokens.dp(36)
                padding: 0
                font: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                label.grade: 25
                inactiveOnColour: root.isFullscreen ? root.fsLightOnDark : Colours.palette.m3onSurfaceVariant
                activeOnColour: root.isFullscreen ? root.fsLightOnDark : Colours.palette.m3primary
                onClicked: {
                    if (root.isFullscreen)
                        root.toggleFullscreen();
                    else
                        root.closeRequested();
                }
            }

            StyledText {
                Layout.fillWidth: true
                text: root.currentTitle
                font: Tokens.font.title.small
                color: root.isFullscreen ? root.fsLightOnDark : Colours.palette.m3onSurface
                elide: Text.ElideMiddle
            }

            TextButton {
                id: mediaCounterPill

                visible: root.playlistCount > 1
                type: TextButton.Tonal
                inactiveColour: Colours.ui.mediaCounterBg
                inactiveOnColour: Colours.ui.mediaCounterFg
                isRound: true
                font: Tokens.font.label.medium
                horizontalPadding: Tokens.padding.medium
                verticalPadding: Tokens.padding.extraSmall
                stateLayer.enabled: true
                text: (root.currentIndex + 1) + " / " + root.playlistCount
                onClicked: mediaJumpPopover.expanded = !mediaJumpPopover.expanded

                MouseArea {
                    id: mediaJumpPopover

                    property bool expanded: false
                    property int anchorTick: 0

                    parent: mediaCounterPill.Window.window ? mediaCounterPill.Window.window.contentItem : root
                    anchors.fill: parent
                    z: 960
                    enabled: expanded
                    visible: opacity > 0.01
                    opacity: expanded ? 1 : 0
                    acceptedButtons: Qt.AllButtons
                    hoverEnabled: expanded
                    onClicked: expanded = false
                    onExpandedChanged: {
                        if (expanded) {
                            anchorTick++;
                            Qt.callLater(() => {
                                if (root.currentIndex >= 0 && root.currentIndex < mediaJumpList.count)
                                    mediaJumpList.positionViewAtIndex(root.currentIndex, ListView.Center);
                            });
                        }
                    }

                    Behavior on opacity {
                        Anim {
                            type: Anim.FastEffects
                        }
                    }

                    Elevation {
                        x: {
                            const _t = mediaJumpPopover.anchorTick;
                            if (!mediaJumpPopover.parent)
                                return 0;
                            const raw = mediaCounterPill.mapToItem(mediaJumpPopover.parent, mediaCounterPill.width - width, 0).x;
                            return Math.max(Tokens.padding.small, Math.min(raw, mediaJumpPopover.parent.width - width - Tokens.padding.small));
                        }
                        y: {
                            const _t = mediaJumpPopover.anchorTick;
                            if (!mediaJumpPopover.parent)
                                return 0;
                            const raw = mediaCounterPill.mapToItem(mediaJumpPopover.parent, 0, mediaCounterPill.height).y + Tokens.spacing.small;
                            return Math.max(Tokens.padding.small, Math.min(raw, mediaJumpPopover.parent.height - height - Tokens.padding.small));
                        }
                        radius: Tokens.rounding.large
                        level: 3
                        implicitWidth: Tokens.dp(276)
                        implicitHeight: Math.min(Tokens.dp(320), mediaJumpList.contentHeight) + Tokens.padding.small * 2

                        transform: Scale {
                            yScale: mediaJumpPopover.expanded ? 1 : 0.85
                            origin.y: 0

                            Behavior on yScale {
                                Anim {
                                    type: Anim.FastSpatial
                                }
                            }
                        }

                        MouseArea {
                            anchors.fill: parent
                            hoverEnabled: true
                            acceptedButtons: Qt.AllButtons
                            onWheel: e => e.accepted = true
                        }

                        StyledRect {
                            anchors.fill: parent
                            radius: parent.radius
                            color: Colours.ui.popoverBg
                            border.width: 1
                            border.color: Qt.alpha(Colours.palette.m3outlineVariant, 0.35)

                            VerticalFadeListView {
                                id: mediaJumpList

                                anchors.fill: parent
                                anchors.margins: Tokens.padding.small
                                spacing: 2
                                clip: true
                                model: root.playlist

                                SmoothWheelHandler {
                                    flickable: mediaJumpList
                                }

                                StyledScrollBar.vertical: StyledScrollBar {
                                    flickable: mediaJumpList
                                }

                                delegate: StyledRect {
                                    id: mediaJumpRow

                                    required property int index
                                    required property var modelData
                                    readonly property bool isCurrent: index === root.currentIndex
                                    readonly property string itemPath: String((modelData && modelData.path) || "")
                                    readonly property bool itemIsVideo: Boolean(modelData && modelData.isVideo)
                                    readonly property string cleanLabel: {
                                        if (!modelData)
                                            return "";
                                        if (modelData.baseName && String(modelData.baseName).length > 0)
                                            return String(modelData.baseName);
                                        const raw = String(modelData.displayName || modelData.name || "");
                                        const dot = raw.lastIndexOf(".");
                                        if (dot > 0) {
                                            const ext = raw.substring(dot + 1);
                                            if (ext.length >= 1 && ext.length <= 12 && !/\s/.test(ext) && /[a-zA-Z]/.test(ext))
                                                return raw.substring(0, dot);
                                        }
                                        return raw;
                                    }

                                    width: mediaJumpList.width
                                    height: Tokens.dp(40)
                                    radius: Tokens.rounding.medium
                                    color: isCurrent ? Colours.palette.m3secondaryContainer : "transparent"

                                    StateLayer {
                                        radius: parent.radius
                                        color: mediaJumpRow.isCurrent ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface
                                        onClicked: {
                                            root.jumpToIndex(mediaJumpRow.index);
                                            mediaJumpPopover.expanded = false;
                                        }
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: Tokens.padding.small
                                        anchors.rightMargin: Tokens.padding.small
                                        spacing: Tokens.spacing.small

                                        StyledClippingRect {
                                            Layout.preferredWidth: Tokens.dp(28)
                                            Layout.preferredHeight: Tokens.dp(28)
                                            Layout.alignment: Qt.AlignVCenter
                                            radius: Tokens.rounding.small
                                            color: Colours.palette.m3surfaceContainerHighest

                                            MaterialIcon {
                                                anchors.centerIn: parent
                                                visible: jumpThumbImg.status !== Image.Ready
                                                text: mediaJumpRow.itemIsVideo ? "movie" : "image"
                                                fontStyle: Tokens.font.icon.small
                                                color: mediaJumpRow.isCurrent ? Colours.palette.m3primary : Colours.palette.m3onSurfaceVariant
                                            }

                                            Image {
                                                id: jumpThumbImg

                                                anchors.fill: parent
                                                asynchronous: true
                                                cache: false
                                                smooth: true
                                                fillMode: Image.PreserveAspectCrop
                                                sourceSize.width: 64
                                                sourceSize.height: 64
                                                source: mediaJumpRow.itemPath.length > 0
                                                    ? ("image://nest-thumb/" + encodeURIComponent(mediaJumpRow.itemPath))
                                                    : ""
                                            }

                                            StyledRect {
                                                anchors.centerIn: parent
                                                width: Tokens.dp(15)
                                                height: Tokens.dp(15)
                                                radius: Tokens.rounding.full
                                                visible: mediaJumpRow.itemIsVideo && jumpThumbImg.status === Image.Ready
                                                color: Qt.alpha("#000000", 0.58)

                                                MaterialIcon {
                                                    anchors.centerIn: parent
                                                    text: "play_arrow"
                                                    fill: 1
                                                    fontStyle: Tokens.font.icon.size(10 * Tokens.uiScale).build()
                                                    color: "#ffffff"
                                                }
                                            }
                                        }

                                        StyledText {
                                            Layout.fillWidth: true
                                            text: mediaJumpRow.cleanLabel
                                            font: mediaJumpRow.isCurrent ? Tokens.font.label.medium : Tokens.font.body.small
                                            color: mediaJumpRow.isCurrent ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface
                                            elide: Text.ElideRight
                                        }

                                        StyledText {
                                            text: (mediaJumpRow.index + 1)
                                            font: Tokens.font.mono.small
                                            color: mediaJumpRow.isCurrent ? Colours.palette.m3primary : Colours.palette.m3outline
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // Borderless media stage directly on nest background with symmetric left/right/bottom margins
    Item {
        id: stage

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.topMargin: root.isFullscreen ? 0 : (topHeader.anchors.topMargin + topHeader.height + Tokens.padding.medium)
        anchors.leftMargin: root.isFullscreen ? 0 : Tokens.padding.medium
        anchors.rightMargin: root.isFullscreen ? 0 : Tokens.padding.medium
        anchors.bottomMargin: root.isFullscreen ? 0 : Tokens.padding.medium
        clip: true

        onWidthChanged: root.clampPan(root.zoom)
        onHeightChanged: root.clampPan(root.zoom)

        // Unified zoom, pan, double-click zoom, single-click play/pause & right-click context across photos & videos
        MouseArea {
            id: mediaMouse

            anchors.fill: parent
            visible: !root.mediaError
            hoverEnabled: root.isVideo
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            cursorShape: {
                if (root.zoom > 1.02)
                    return root.panningNow ? Qt.ClosedHandCursor : Qt.OpenHandCursor;
                return (root.isVideo && isPointOnVideo(mouseX, mouseY)) ? Qt.PointingHandCursor : Qt.ArrowCursor;
            }

            function isPointOnVideo(mx: real, my: real): bool {
                if (!root.isVideo)
                    return false;
                const rw = root.baseW * root.visualZoom;
                const rh = root.baseH * root.visualZoom;
                if (rw <= 0 || rh <= 0 || width <= 0 || height <= 0)
                    return false;
                const rx = (width - rw) * 0.5 + root.panX;
                const ry = (height - rh) * 0.5 + root.panY;
                return mx >= rx && mx <= (rx + rw) && my >= ry && my <= (ry + rh);
            }

            property real pressX: 0
            property real pressY: 0
            property real lastX: 0
            property real lastY: 0
            property bool didDrag: false

            onPressed: mouse => {
                if (mouse.button === Qt.RightButton) {
                    didDrag = true;
                    const pt = mapToItem(null, mouse.x, mouse.y);
                    root.contextMenuRequested(pt.x, pt.y);
                    return;
                }
                pressX = mouse.x;
                pressY = mouse.y;
                lastX = mouse.x;
                lastY = mouse.y;
                didDrag = false;
                if (root.zoom > 1.02)
                    root.panningNow = true;
            }
            onPositionChanged: mouse => {
                if (!(mouse.buttons & Qt.LeftButton))
                    return;
                if (!didDrag && Math.hypot(mouse.x - pressX, mouse.y - pressY) > 5)
                    didDrag = true;
                if (root.zoom > 1.02) {
                    const dx = mouse.x - lastX;
                    const dy = mouse.y - lastY;
                    lastX = mouse.x;
                    lastY = mouse.y;
                    root.panX += dx;
                    root.panY += dy;
                    root.clampPan(root.zoom);
                } else {
                    lastX = mouse.x;
                    lastY = mouse.y;
                }
            }
            onReleased: mouse => {
                root.panningNow = false;
                if (mouse.button === Qt.LeftButton && !didDrag && root.isVideo && isPointOnVideo(mouse.x, mouse.y))
                    root.toggleVideoPlayPause();
                didDrag = false;
            }
            onCanceled: {
                root.panningNow = false;
                didDrag = false;
            }
            onDoubleClicked: mouse => {
                if (mouse.button !== Qt.LeftButton)
                    return;
                if (root.zoom > 1.05)
                    root.resetZoom();
                else if (!root.isVideo)
                    root.zoomAt(2.2, mouse.x, mouse.y);
            }
        }

        WheelHandler {
            enabled: root.open && !root.mediaError
            target: null
            acceptedDevices: PointerDevice.AllDevices

            onWheel: event => {
                const dy = event.angleDelta.y !== 0 ? event.angleDelta.y : event.pixelDelta.y;
                if (dy === 0) {
                    event.accepted = false;
                    return;
                }
                const steps = event.angleDelta.y !== 0 ? (event.angleDelta.y / 120.0) : (event.pixelDelta.y / 40.0);
                const factor = Math.pow(1.18, steps);
                root.zoomAt(root.zoom * factor, event.x, event.y);
                event.accepted = true;
            }
        }

        // Rounded clipping frame glued to exact photo / video aspect ratio (never padded with black)
        StyledClippingRect {
            id: mediaFrame

            anchors.centerIn: parent
            width: root.isFullscreen
                ? stage.width
                : Math.max(1, Math.min(stage.width, root.baseW * root.visualZoom))
            height: root.isFullscreen
                ? stage.height
                : Math.max(1, Math.min(stage.height, root.baseH * root.visualZoom))
            radius: root.isFullscreen ? 0 : Tokens.rounding.large
            color: "transparent"
            visible: !root.mediaError && (root.isVideo ? root.videoFrameReady : root.photoReady)

            Item {
                anchors.fill: parent
                visible: !root.isVideo

                Image {
                    id: photoImg

                    anchors.centerIn: parent
                    anchors.horizontalCenterOffset: root.panX
                    anchors.verticalCenterOffset: root.panY
                    width: (root.isQuarterTurn ? root.baseH : root.baseW) * root.visualZoom
                    height: (root.isQuarterTurn ? root.baseW : root.baseH) * root.visualZoom
                    rotation: root.photoRotationSteps * 90
                    visible: !root.isAnimatedImage

                    Behavior on rotation {
                        enabled: Tokens.animationsEnabled && root._animateRotation
                        NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
                    }
                    asynchronous: true
                    autoTransform: true
                    cache: false
                    smooth: true
                    fillMode: Image.PreserveAspectFit
                    sourceSize.width: root.photoDecodeSize.width
                    sourceSize.height: root.photoDecodeSize.height
                    source: (!root.isVideo && !root.isAnimatedImage && root.open && root.currentPath.length > 0)
                        ? root.fileUrlOf(root.currentPath) : ""

                    Behavior on anchors.horizontalCenterOffset {
                        enabled: !root.panningNow
                        Anim { type: Anim.FastEffects }
                    }
                    Behavior on anchors.verticalCenterOffset {
                        enabled: !root.panningNow
                        Anim { type: Anim.FastEffects }
                    }

                    onStatusChanged: {
                        if (status === Image.Error) {
                            root.handleMediaLoadError();
                        } else if (status === Image.Ready) {
                            root._stepDirection = 0;
                            root._skipAttempts = 0;
                            root.clampPan(root.zoom);
                        }
                    }
                }

                AnimatedImage {
                    id: animImg

                    anchors.centerIn: parent
                    anchors.horizontalCenterOffset: root.panX
                    anchors.verticalCenterOffset: root.panY
                    width: (root.isQuarterTurn ? root.baseH : root.baseW) * root.visualZoom
                    height: (root.isQuarterTurn ? root.baseW : root.baseH) * root.visualZoom
                    rotation: root.photoRotationSteps * 90
                    visible: root.isAnimatedImage

                    Behavior on rotation {
                        enabled: Tokens.animationsEnabled && root._animateRotation
                        NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
                    }
                    playing: false
                    paused: !root.animShouldPlay
                    asynchronous: true
                    cache: false
                    smooth: true
                    fillMode: Image.PreserveAspectFit
                    source: (!root.isVideo && root.isAnimatedImage && root.open && root.currentPath.length > 0)
                        ? root.fileUrlOf(root.currentPath) : ""

                    Behavior on anchors.horizontalCenterOffset {
                        enabled: !root.panningNow
                        Anim { type: Anim.FastEffects }
                    }
                    Behavior on anchors.verticalCenterOffset {
                        enabled: !root.panningNow
                        Anim { type: Anim.FastEffects }
                    }

                    onSourceChanged: Qt.callLater(root.restartAnimPlayback)
                    onStatusChanged: {
                        if (status === AnimatedImage.Error) {
                            root.handleMediaLoadError();
                        } else if (status === AnimatedImage.Ready) {
                            root._stepDirection = 0;
                            root._skipAttempts = 0;
                            root.clampPan(root.zoom);
                            Qt.callLater(root.restartAnimPlayback);
                        }
                    }
                }
            }

            Loader {
                id: videoStageLoader

                anchors.fill: parent
                active: !root._reloadingVideo && root.open && root.isVideo && String(videoPlayer.source).length > 0
                visible: root.isVideo && root.videoFrameReady
                asynchronous: false
                source: "VideoPlayerStage.qml"

                Binding { target: videoStageLoader.item; property: "source"; value: videoPlayer.source; when: videoStageLoader.item !== null }
                Binding { target: videoStageLoader.item; property: "playbackRate"; value: root.videoRate; when: videoStageLoader.item !== null }
                Binding { target: videoStageLoader.item; property: "volume"; value: root.muted ? 0.0 : root.videoVolume; when: videoStageLoader.item !== null }
                Binding { target: videoStageLoader.item; property: "pendingAutoPlay"; value: root.pendingAutoPlay; when: videoStageLoader.item !== null }
                Binding { target: videoStageLoader.item; property: "pendingSeekMs"; value: root.pendingSeekMs; when: videoStageLoader.item !== null }
                Binding { target: videoStageLoader.item; property: "pendingHandoffFrom"; value: root._pendingHandoffFrom; when: videoStageLoader.item !== null }
                Binding { target: videoStageLoader.item; property: "open"; value: root.open && root.isVideo; when: videoStageLoader.item !== null }
                Binding { target: videoStageLoader.item; property: "panningNow"; value: root.panningNow; when: videoStageLoader.item !== null }
                Binding { target: videoStageLoader.item; property: "panX"; value: root.panX; when: videoStageLoader.item !== null }
                Binding { target: videoStageLoader.item; property: "panY"; value: root.panY; when: videoStageLoader.item !== null }
                Binding { target: videoStageLoader.item; property: "videoWidth"; value: root.baseW * root.visualZoom; when: videoStageLoader.item !== null }
                Binding { target: videoStageLoader.item; property: "videoHeight"; value: root.baseH * root.visualZoom; when: videoStageLoader.item !== null }

                Connections {
                    target: videoStageLoader.item

                    function onPendingSeekConsumed(): void {
                        root.pendingSeekMs = -1;
                    }

                    function onHandoffCompleted(fromId: string): void {
                        root._pendingHandoffFrom = "";
                        AppController.notifyHandoffComplete(fromId, "video");
                    }

                    function onLoadedOrBuffered(): void {
                        root._stepDirection = 0;
                        root._skipAttempts = 0;
                    }

                    function onMprisUpdateRequested(): void {
                        root.syncVideoMpris();
                    }

                    function onPositionUpdated(posMs: int): void {
                        if (root.open && root.isVideo)
                            MprisController.positionMs = posMs;
                    }

                    function onMediaLoadError(): void {
                        root.handleMediaLoadError();
                    }
                }
            }
        }

        // Debounced loading indicator while initial photo decodes
        LoadingIndicator {
            anchors.centerIn: parent
            visible: root.showLoader
            animated: visible
            implicitSize: Tokens.dp(38)
        }

        // Error state
        ColumnLayout {
            anchors.centerIn: parent
            visible: root.mediaError
            spacing: Tokens.spacing.small

            MaterialIcon {
                Layout.alignment: Qt.AlignHCenter
                text: "broken_image"
                color: Colours.palette.m3outline
                fontStyle: Tokens.font.icon.extraLarge
            }

            StyledText {
                Layout.alignment: Qt.AlignHCenter
                text: Tr.empty + Tr.tr("media_error")
                font: Tokens.font.body.medium
                color: Colours.palette.m3outline
            }
        }
    }
}
