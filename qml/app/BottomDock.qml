pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import Nest.Core
import Nest.Components

Item {
    id: root

    required property FileModel activeModel
    required property FileOpsManager fileOps
    required property bool standaloneMode
    property var winCfg: AppController
    property bool fullscreenMode: false
    property bool hudVisible: true
    property bool settingsOpen: false
    property var mediaViewer: null
    property var textViewer: null
    property bool pluginViewerOpen: false
    property bool pluginPageOpen: false
    property var pluginStageItem: null
    property string pluginStageDockUrl: ""
    property var pluginStageApi: null
    property var pluginApiProvider: null

    readonly property bool hoveredOrDragging: dockHover.hovered || vidSlider.dragging || audioSlider.dragging || audioPopoverOpen || audioTrackListOpen || videoPopoverOpen
    readonly property color fsLightOnDark: Colours.light ? Colours.palette.m3surfaceBright : Colours.palette.m3onSurface

    property bool musicOpen: false
    property bool standaloneAudioMode: false
    property bool fullAudioStage: false
    property bool effectiveFullAudio: false
    property bool animateMusicCompactMode: false
    property bool viewerOnlyAudioTab: false
    property bool hasOtherExplorer: false
    readonly property alias audioSpectrum: spectrum
    property var tracks: []
    property int currentIndex: -1
    property bool shuffle: false
    property int loopMode: 0 // 0: Off, 1: Repeat All, 2: Repeat One
    readonly property real musicVolume: AppController.mediaVolume
    property real musicFadeFactor: 1.0
    property bool _pausedForVideo: false
    property real musicRate: 1.0
    property bool audioPopoverOpen: false
    property bool audioTrackListOpen: false
    property bool videoPopoverOpen: false

    onAudioPopoverOpenChanged: {
        if (audioPopoverOpen)
            audioTrackListOpen = false;
    }
    onAudioTrackListOpenChanged: {
        if (audioTrackListOpen)
            audioPopoverOpen = false;
    }
    property int _audioStepDirection: 0
    property int _audioSkipAttempts: 0
    property int lastTrackStepDir: 1
    property int _pendingAudioSeekMs: -1
    property bool _pendingAudioAutoPlay: true
    property string _pendingHandoffFrom: ""
    property string trackTitle: ""
    property string trackArtist: ""
    property string trackAlbum: ""

    property string pickerFilename: root.winCfg.pickerSuggestedName
    property int pickerFilterIndex: {
        const list = root.winCfg.pickerFilters || [];
        const idx = root.winCfg.pickerInitialFilterIndex;
        return (list.length > 0 && idx >= 0 && idx <= list.length) ? idx : 0;
    }
    property bool inlineExtractMode: false
    property string inlineExtractTargetFolderName: ""
    readonly property var pickerFilterList: root.winCfg.pickerFilters || []
    readonly property bool videoOwnsMpris: mediaViewer !== null && mediaViewer.open && mediaViewer.isVideo

    readonly property bool opsVisible: fileOps !== null && fileOps.count > 0 && !fullscreenMode
    readonly property bool mediaControlsVisible: mediaViewer !== null && mediaViewer.open && mediaViewer.visible && !settingsOpen && !(textViewer !== null && textViewer.open) && !pluginViewerOpen && !pluginPageOpen
    readonly property bool textControlsVisible: textViewer !== null && textViewer.open && !settingsOpen && !(mediaViewer !== null && mediaViewer.open && mediaViewer.visible) && !pluginViewerOpen && !pluginPageOpen
    readonly property bool pluginStageDockVisible: (pluginViewerOpen || pluginPageOpen) && !settingsOpen && !fullscreenMode && pluginStageDockUrl.length > 0
    readonly property bool videoControlsVisible: mediaControlsVisible && mediaViewer.isVideo
    readonly property bool photoControlsVisible: mediaControlsVisible && !mediaViewer.isVideo
    readonly property bool anyMediaControlsVisible: photoControlsVisible || videoControlsVisible
    readonly property bool archiveVisible: !fullscreenMode && !settingsOpen && !standaloneMode && !mediaControlsVisible && !textControlsVisible && !pluginViewerOpen && !pluginPageOpen && !root.inlineExtractMode && activeModel !== null && activeModel.isArchive
    readonly property bool isDiskImage: activeModel !== null && activeModel.isArchive && AppController.isDiskImageFile(activeModel.archiveFilePath)
    readonly property bool trashVisible: activeModel !== null && activeModel.isTrash && !settingsOpen && !mediaControlsVisible && !textControlsVisible && !pluginViewerOpen && !pluginPageOpen && !standaloneMode && !fullscreenMode
    readonly property bool clipboardVisible: AppController.showClipboardBanner && AppController.clipboardBannerVisible && !settingsOpen && !mediaControlsVisible && !textControlsVisible && !pluginViewerOpen && !pluginPageOpen && !trashVisible && !archiveVisible && !standaloneMode && !fullscreenMode
    readonly property bool musicRowVisible: musicOpen && !settingsOpen && !fullscreenMode && !videoControlsVisible && !photoControlsVisible && !textControlsVisible && (!standaloneMode || standaloneAudioMode) && (standaloneAudioMode || (AppController.windowMode !== "multi" && (AppController.audioPlayerView !== "full" || fullAudioStage)))
    readonly property bool inlineExtractVisible: root.inlineExtractMode && !settingsOpen && !fullscreenMode
    readonly property bool standalonePickerVisible: root.winCfg.isPickerMode && !root.inlineExtractMode && !settingsOpen && !fullscreenMode
    readonly property bool pickerVisible: inlineExtractVisible || standalonePickerVisible
    property int _pluginPanelsActiveCount: 0

    property real smoothAudioPosMs: 0
    property real smoothVideoPosMs: 0
    property real videoAnimPos: 0
    property real audioAnimPos: 0
    property real audioResetRatio: 0
    property real videoResetRatio: 0
    property real _lastVideoRatio: 0
    property real _lastRawAudioPosMs: -1
    property real _lastRawVideoPosMs: -1
    property real _videoAnchorPosMs: 0
    property double _videoAnchorClockMs: 0
    property double _videoSeekGraceUntil: 0
    property real _videoSeekTargetPos: -1
    property real _audioAnchorPosMs: 0
    property double _audioAnchorClockMs: 0
    property double _audioSeekGraceUntil: 0
    property real _audioSeekTargetPos: -1
    property string _lastSmoothAudioPath: ""
    property string _lastSmoothVideoPath: ""

    onVideoAnimPosChanged: {
        if (videoSeekAnim.running)
            root.smoothVideoPosMs = root.videoAnimPos;
    }
    onSmoothVideoPosMsChanged: {
        if (root.videoControlsVisible && root.mediaViewer && root.mediaViewer.videoDuration > 0 && !videoTrackResetAnim.running)
            root._lastVideoRatio = Colours.clamp(root.smoothVideoPosMs / root.mediaViewer.videoDuration, 0, 1);
    }
    onAudioAnimPosChanged: {
        if (audioSeekAnim.running)
            root.smoothAudioPosMs = root.audioAnimPos;
    }

    readonly property real rowHeight: Tokens.dp(44)
    readonly property real slotPad: Tokens.padding.medium
    readonly property real dividerBandH: slotPad * 2 + 1
    readonly property bool archiveOrExtractVisible: archiveVisible || inlineExtractVisible
    readonly property bool anyFolderBannerActive: archiveOrExtractVisible || trashVisible || clipboardVisible
    readonly property bool anyBannerAboveMusic: anyFolderBannerActive || opsVisible || anyMediaControlsVisible || textControlsVisible || pluginStageDockVisible || (_pluginPanelsActiveCount > 0)
    readonly property bool active: anyBannerAboveMusic || musicRowVisible || standalonePickerVisible
    readonly property real dockContentHeight: dockCol.implicitHeight
    readonly property real bezelExtraHeight: dockContentHeight > 0.5
        ? (dockContentHeight + Math.min(1, dockContentHeight / root.rowHeight) * root.slotPad)
        : 0
    implicitHeight: dockContentHeight > 0.5 ? (dockContentHeight + (root.fullscreenMode ? Tokens.padding.small : 0)) : 0

    readonly property bool videoPlayingNow: videoControlsVisible && mediaViewer !== null && mediaViewer.videoPlaying && mediaViewer.videoDuration > 0
    readonly property bool audioPlayingNow: musicOpen && audioPlayer.isPlaying && audioPlayer.duration > 0

    readonly property var currentTrack: (currentIndex >= 0 && tracks && currentIndex < tracks.length)
        ? tracks[currentIndex] : null
    readonly property string currentPath: currentTrack ? String(currentTrack.path) : ""
    readonly property string currentIcon: currentTrack ? String(currentTrack.iconName || "audio-x-generic") : "audio-x-generic"
    readonly property bool musicPlaying: musicOpen && audioPlayer.isPlaying

    readonly property bool compactMusic: root.width < 560
    readonly property real musicMetaMaxW: Math.max(Tokens.dp(84), Math.min(Tokens.dp(186),
        root.width - musicTransportRow.implicitWidth - Tokens.dp(174) - Tokens.padding.extraSmall * 2 - musicRow.spacing * 2))

    readonly property int selectedOpenFileCount: {
        if (!activeModel || root.winCfg.pickerMode !== "open" || activeModel.selectedCount < 0)
            return 0;
        const paths = activeModel.selectedPaths();
        let files = 0;
        for (let i = 0; i < paths.length; ++i) {
            const idx = activeModel.indexOfPath(paths[i]);
            if (idx >= 0 && !activeModel.get(idx).isDir)
                ++files;
        }
        return files;
    }
    readonly property bool pickerCanConfirmOpen: {
        if (root.winCfg.pickerMode !== "open")
            return false;
        if (root.winCfg.pickerDirectory)
            return root.activeModel !== null && !root.activeModel.isTrash && !root.activeModel.isArchive && !root.activeModel.isRecent;
        if (mediaViewer && mediaViewer.open)
            return true;
        if (textViewer && textViewer.open)
            return true;
        return selectedOpenFileCount > 0;
    }

    signal emptyTrashRequested()
    signal deleteSelectedTrashRequested()
    signal musicPlaybackStarted()
    signal pasteClipboardRequested()
    signal pasteAsLinkRequested()
    signal revealFileRequested(string filePath)
    signal extractArchiveRequested()
    signal writeDiskImageRequested(string imagePath)
    signal pickerConfirmRequested(string textValue)
    signal pickerCancelRequested()
    signal pickerFilterChanged(var extensions)
    signal inlineExtractConfirmRequested(string folderName)
    signal inlineExtractCancelRequested()
    signal musicContextRequested(real wx, real wy)
    signal textContextRequested(real wx, real wy)
    signal detachPhotoRequested()
    signal detachVideoRequested()
    signal toggleMediaStandaloneRequested()
    signal detachTextRequested()
    signal toggleTextStandaloneRequested()
    signal toggleAudioStandaloneRequested()
    signal detachAudioRequested()
    signal moveMediaToMainRequested()
    signal moveTextToMainRequested()
    signal moveAudioToMainRequested()

    function nearestRateIndex(rates: var, rate: real): int {
        if (!rates || rates.length === 0)
            return 0;
        let best = 0;
        let bestDiff = Math.abs(rates[0] - rate);
        for (let i = 1; i < rates.length; ++i) {
            const d = Math.abs(rates[i] - rate);
            if (d < bestDiff) {
                best = i;
                bestDiff = d;
            }
        }
        return best;
    }

    function formatRateLabel(rate: real): string {
        return (Math.round(rate * 100) / 100) + "x";
    }

    function formatMs(ms: int): string {
        if (ms < 0)
            return "0:00";
        const totalSec = Math.floor(ms / 1000);
        const mins = Math.floor(totalSec / 60);
        const secs = (totalSec % 60).toString().padStart(2, "0");
        return mins + ":" + secs;
    }

    function fileUrlOf(p: string): string {
        if (!p)
            return "";
        return "file://" + encodeURI(p).replace(/#/g, "%23").replace(/\?/g, "%3F");
    }

    function setPickerSuggestedText(name: string): void {
        const val = name || "";
        if (typeof extractField !== "undefined" && extractField)
            extractField.text = val;
        if (typeof pickerField !== "undefined" && pickerField)
            pickerField.text = val;
        root.pickerFilename = val;
    }

    function syncMusicMpris(): void {
        if (videoOwnsMpris)
            return;
        if (musicOpen && currentPath.length > 0) {
            MprisController.updateTrack(
                currentPath,
                trackTitle,
                trackArtist,
                trackAlbum,
                Math.max(0, audioPlayer.duration),
                musicPlaying,
                tracks && tracks.length > 1,
                tracks && tracks.length > 1,
                audioPlayer.seekable
            );
            MprisController.shuffle = shuffle;
            MprisController.loopStatus = loopMode === 2 ? "Track" : (loopMode === 1 ? "Playlist" : "None");
            MprisController.positionMs = Math.max(0, audioPlayer.position);
        } else {
            MprisController.active = false;
            MprisController.playbackStatus = "Stopped";
        }
    }

    onMusicPlayingChanged: syncMusicMpris()
    onShuffleChanged: syncMusicMpris()
    onLoopModeChanged: syncMusicMpris()
    onVideoOwnsMprisChanged: {
        if (!videoOwnsMpris)
            syncMusicMpris();
    }

    function pruneMissingTracks(): void {
        if (!musicOpen && (!tracks || tracks.length === 0))
            return;
        const oldCurrentPath = currentPath;
        const oldIdx = currentIndex;
        const kept = [];
        let newIdx = -1;
        for (let i = 0; i < (tracks ? tracks.length : 0); ++i) {
            const trItem = tracks[i];
            if (trItem && trItem.path && AppController.fileExists(String(trItem.path))) {
                if (String(trItem.path) === oldCurrentPath)
                    newIdx = kept.length;
                kept.push(trItem);
            }
        }
        if (tracks && kept.length === tracks.length)
            return;
        if (kept.length === 0) {
            stopMusic();
            return;
        }
        tracks = kept;
        if (newIdx >= 0) {
            currentIndex = newIdx;
            syncMusicMpris();
        } else {
            audioPlayer.stop();
            const safeIdx = Math.max(0, Math.min(kept.length - 1, oldIdx));
            const nextItem = kept[safeIdx];
            currentIndex = safeIdx;
            const meta = AppController.readAudioMeta(nextItem.path);
            trackTitle = meta.title || nextItem.displayName || nextItem.name || "";
            trackArtist = meta.artist || "";
            trackAlbum = meta.album || "";
            audioPlayer.source = fileUrlOf(nextItem.path);
            audioPlayer.pause();
            syncMusicMpris();
        }
    }

    function loadTrackAt(idx: int): void {
        loadTrackInternal(idx, true, -1, "");
    }

    function loadTrackInternal(idx: int, autoPlay: bool, seekMs: int, handoffFrom: string): void {
        _pendingAudioSeekMs = seekMs;
        _pendingAudioAutoPlay = autoPlay;
        _pendingHandoffFrom = handoffFrom;
        pruneMissingTracks();
        if (!tracks || idx < 0 || idx >= tracks.length)
            return;
        const item = tracks[idx];
        if (!item || !AppController.fileExists(String(item.path))) {
            pruneMissingTracks();
            return;
        }
        currentIndex = idx;
        const wasOpen = musicOpen;
        const prevRatio = audioTrackResetAnim.running
            ? root.audioResetRatio
            : (audioPlayer.duration > 0 ? Colours.clamp(smoothAudioPosMs / audioPlayer.duration, 0, 1) : 0);
        audioSeekAnim.stop();
        audioTrackResetAnim.stop();
        if (wasOpen && Tokens.animationsEnabled && seekMs <= 0 && prevRatio > 0.005) {
            audioResetRatio = prevRatio;
            audioTrackResetAnim.from = prevRatio;
            audioTrackResetAnim.to = 0;
            audioTrackResetAnim.start();
        } else {
            audioResetRatio = 0;
        }
        _lastSmoothAudioPath = String(item.path);
        _lastRawAudioPosMs = 0;
        _audioAnchorPosMs = 0;
        _audioAnchorClockMs = Date.now();
        smoothAudioPosMs = 0;
        const meta = AppController.readAudioMeta(item.path);
        trackTitle = meta.title || item.displayName || item.name || "";
        trackArtist = meta.artist || "";
        trackAlbum = meta.album || "";
        titleMarquee.stop();
        titleFlick.contentX = 0;
        musicFadeAnim.stop();
        musicFadeFactor = 1.0;
        _pausedForVideo = false;
        audioPlayer.stop();
        musicOpen = true;
        audioPlayer.source = fileUrlOf(item.path);
        if (autoPlay)
            audioPlayer.play();
        else
            audioPlayer.pause();
        musicPlaybackStarted();
        syncMusicMpris();
    }

    Component.onCompleted: {
        effectiveFullAudio = fullAudioStage;
        animateMusicCompactMode = musicRowVisible;
    }

    onMusicRowVisibleChanged: {
        if (musicRowVisible) {
            if (musicSlot.height < root.rowHeight * 0.9) {
                animateMusicCompactMode = false;
                effectiveFullAudio = fullAudioStage;
                Qt.callLater(() => {
                    if (root.musicRowVisible) {
                        root.effectiveFullAudio = root.fullAudioStage;
                        root.animateMusicCompactMode = true;
                    }
                });
            } else {
                animateMusicCompactMode = true;
                effectiveFullAudio = fullAudioStage;
            }
        } else {
            audioPopoverOpen = false;
            audioTrackListOpen = false;
            // Keep effectiveFullAudio frozen while the bar collapses so
            // cover/title and close X never pop or animate back in on close.
        }
    }

    onFullAudioStageChanged: {
        if (!musicRowVisible)
            return;
        effectiveFullAudio = fullAudioStage;
    }
    onVideoControlsVisibleChanged: {
        if (!videoControlsVisible) {
            videoPopoverOpen = false;
            videoSeekAnim.stop();
            videoTrackResetAnim.stop();
            videoResetRatio = 0;
            _lastVideoRatio = 0;
            _lastSmoothVideoPath = "";
        }
    }

    function openTrack(trackList: var, startPath: string): void {
        if (!startPath || !AppController.fileExists(startPath))
            return;
        lastTrackStepDir = musicOpen ? 1 : 0;
        _audioStepDirection = 0;
        _audioSkipAttempts = 0;
        const valid = [];
        for (let i = 0; i < (trackList ? trackList.length : 0); ++i) {
            const it = trackList[i];
            if (it && it.path && AppController.fileExists(String(it.path)))
                valid.push(it);
        }
        tracks = valid;
        let idx = -1;
        for (let i = 0; i < tracks.length; ++i) {
            if (tracks[i].path === startPath) {
                idx = i;
                break;
            }
        }
        if (idx >= 0)
            loadTrackAt(idx);
    }

    function pauseMusic(): void {
        if (musicOpen && audioPlayer.isPlaying)
            audioPlayer.pause();
    }

    function suspendAudio(): void {
        spectrum.releaseOutput();
        musicFadeAnim.stop();
        audioSeekAnim.stop();
        audioTrackResetAnim.stop();
        audioResetRatio = 0;
        musicFadeFactor = 1.0;
        _pausedForVideo = false;
        _pendingAudioSeekMs = -1;
        _pendingAudioAutoPlay = true;
        _pendingHandoffFrom = "";
        if (audioPlayer.isPlaying)
            audioPlayer.pause();
        musicOpen = false;
        syncMusicMpris();
    }

    function fadeOutForVideo(): void {
        if (!musicOpen || !audioPlayer.isPlaying)
            return;
        _pausedForVideo = true;
        musicFadeAnim.stop();
        if (!Tokens.animationsEnabled) {
            musicFadeFactor = 0.0;
            audioPlayer.pause();
            return;
        }
        musicFadeAnim.from = musicFadeFactor;
        musicFadeAnim.to = 0.0;
        musicFadeAnim.start();
    }

    function fadeInAfterVideo(): void {
        if (!musicOpen || !AppController.resumeAudioAfterVideo || !_pausedForVideo)
            return;
        _pausedForVideo = false;
        if (currentPath.length === 0 || !AppController.fileExists(currentPath))
            return;
        musicFadeAnim.stop();
        musicFadeFactor = Tokens.animationsEnabled ? 0.0 : 1.0;
        audioPlayer.play();
        if (Tokens.animationsEnabled) {
            musicFadeAnim.from = 0.0;
            musicFadeAnim.to = 1.0;
            musicFadeAnim.start();
        }
        syncMusicMpris();
    }

    function captureAudioState(): var {
        if (!musicOpen || currentPath.length === 0)
            return null;
        return {
            tracks: tracks || [],
            currentIndex: currentIndex,
            currentPath: currentPath,
            positionMs: Math.max(0, audioPlayer.position),
            playing: audioPlayer.isPlaying,
            shuffle: shuffle,
            loopMode: loopMode,
            volume: musicVolume,
            rate: musicRate
        };
    }

    function restoreAudioState(st: var): void {
        if (!st || !st.currentPath)
            return;
        const p = String(st.currentPath);
        const list = (st.tracks && st.tracks.length > 0) ? st.tracks : [{
            path: p,
            name: p.split("/").pop() || p,
            displayName: p.split("/").pop() || p,
            mimeType: "audio/mpeg",
            iconName: "audio-x-generic"
        }];
        tracks = list;
        let idx = typeof st.currentIndex === "number" ? st.currentIndex : -1;
        if (idx < 0 || idx >= list.length || String(list[idx].path) !== p)
            idx = list.findIndex(it => String(it.path) === p);
        if (idx < 0)
            idx = 0;
        shuffle = Boolean(st.shuffle);
        loopMode = typeof st.loopMode === "number" ? st.loopMode : 0;
        if (typeof st.volume === "number")
            AppController.mediaVolume = Colours.clamp(st.volume, 0.0, 1.0);
        if (typeof st.rate === "number")
            musicRate = st.rate;
        const allowResume = !st.fromTabSwitch || AppController.resumeAudioAfterVideo;
        const shouldAutoPlay = (st.playing !== false) && allowResume;
        const pos = Math.max(0, Number(st.positionMs || 0));
        const adjustedPos = (shouldAutoPlay && typeof st.handoffSentAtMs === "number" && st.handoffSentAtMs > 0)
            ? (pos + Math.min(2000, Math.max(0, Date.now() - st.handoffSentAtMs)))
            : pos;
        musicFadeAnim.stop();
        musicFadeFactor = 1.0;
        _pausedForVideo = false;
        loadTrackInternal(idx, shouldAutoPlay, adjustedPos, st.handoffFrom ? String(st.handoffFrom) : "");
        if (adjustedPos > 0)
            root.smoothAudioPosMs = adjustedPos;
    }

    function stopMusic(): void {
        spectrum.releaseOutput();
        musicFadeAnim.stop();
        audioSeekAnim.stop();
        audioTrackResetAnim.stop();
        audioResetRatio = 0;
        musicFadeFactor = 1.0;
        _pausedForVideo = false;
        audioPlayer.stop();
        audioPlayer.source = "";
        musicOpen = false;
        tracks = [];
        currentIndex = -1;
        trackTitle = "";
        trackArtist = "";
        trackAlbum = "";
        syncMusicMpris();
        AppController.trimMemory();
    }

    property real _preMuteMusicVolume: 1.0

    function toggleMusicMute(): void {
        if (!musicOpen)
            return;
        if (musicVolume > 0.005) {
            _preMuteMusicVolume = musicVolume;
            AppController.mediaVolume = 0.0;
        } else {
            AppController.mediaVolume = _preMuteMusicVolume > 0.05 ? _preMuteMusicVolume : 1.0;
        }
    }

    function togglePlayPause(): void {
        pruneMissingTracks();
        if (!musicOpen)
            return;
        if (audioPlayer.isPlaying) {
            _pausedForVideo = false;
            audioPlayer.pause();
        } else if (currentPath.length > 0 && AppController.fileExists(currentPath)) {
            musicFadeAnim.stop();
            musicFadeFactor = 1.0;
            _pausedForVideo = false;
            audioPlayer.play();
            musicPlaybackStarted();
        }
    }

    function pickNextIndex(fromAutoEnd: bool): int {
        if (!tracks || tracks.length === 0)
            return -1;
        if (fromAutoEnd && loopMode === 2)
            return currentIndex;
        if (shuffle && tracks.length > 1) {
            let nextIdx = currentIndex;
            for (let attempt = 0; attempt < 6 && nextIdx === currentIndex; ++attempt)
                nextIdx = Math.floor(Math.random() * tracks.length);
            return nextIdx;
        }
        if (currentIndex + 1 < tracks.length)
            return currentIndex + 1;
        if (!fromAutoEnd || loopMode === 1)
            return 0;
        return -1;
    }

    function nextTrack(): void {
        pruneMissingTracks();
        const idx = pickNextIndex(false);
        if (idx >= 0) {
            lastTrackStepDir = 1;
            _audioStepDirection = 1;
            _audioSkipAttempts = 0;
            loadTrackAt(idx);
        }
    }

    function prevTrack(): void {
        pruneMissingTracks();
        if (!tracks || tracks.length === 0)
            return;
        if (audioPlayer.position > 3000) {
            const now = Date.now();
            audioTrackResetAnim.stop();
            audioSeekAnim.stop();
            root._audioSeekTargetPos = 0;
            root._audioAnchorPosMs = 0;
            root._audioAnchorClockMs = now;
            root._lastRawAudioPosMs = 0;
            if (Tokens.animationsEnabled && root.smoothAudioPosMs > 50) {
                root.audioAnimPos = root.smoothAudioPosMs;
                audioSeekAnim.from = root.smoothAudioPosMs;
                audioSeekAnim.to = 0;
                root._audioSeekGraceUntil = now + 480;
                audioSeekAnim.start();
            } else {
                root._audioSeekGraceUntil = now + 350;
                root.smoothAudioPosMs = 0;
            }
            audioPlayer.seekTo(0);
            MprisController.notifySeeked(0);
            return;
        }
        lastTrackStepDir = -1;
        _audioStepDirection = -1;
        _audioSkipAttempts = 0;
        const prevIdx = (currentIndex - 1 + tracks.length) % tracks.length;
        loadTrackAt(prevIdx);
    }

    function cycleLoopMode(): void {
        loopMode = (loopMode + 1) % 3;
    }

    visible: fullscreenMode ? (active && (opacity > 0.01 || hudVisible)) : (dockContentHeight > 0.5 || active)
    opacity: fullscreenMode ? (hudVisible ? 1 : 0) : 1

    Behavior on opacity {
        Anim {
            type: Anim.FastEffects
        }
    }

    Connections {
        target: root.mediaViewer

        function onCurrentPathChanged(): void {
            const p = root.mediaViewer ? String(root.mediaViewer.currentPath) : "";
            if (p !== root._lastSmoothVideoPath) {
                const prevPath = root._lastSmoothVideoPath;
                const prevRatio = videoTrackResetAnim.running ? root.videoResetRatio : root._lastVideoRatio;
                root._lastSmoothVideoPath = p;
                const pos = root.mediaViewer ? root.mediaViewer.videoPosition : 0;
                root._lastRawVideoPosMs = pos;
                root._videoAnchorPosMs = pos;
                root._videoAnchorClockMs = Date.now();
                root.smoothVideoPosMs = pos;
                videoSeekAnim.stop();
                videoTrackResetAnim.stop();
                if (root.videoControlsVisible && prevPath.length > 0 && p.length > 0
                        && pos <= 300 && Tokens.animationsEnabled && prevRatio > 0.005) {
                    root.videoResetRatio = prevRatio;
                    videoTrackResetAnim.from = prevRatio;
                    videoTrackResetAnim.to = 0;
                    videoTrackResetAnim.start();
                } else {
                    root.videoResetRatio = 0;
                }
            }
        }

        function onVideoPlayingChanged(): void {
            if (!root.mediaViewer)
                return;
            const pos = root.mediaViewer.videoPosition;
            root._videoAnchorPosMs = pos;
            root._videoAnchorClockMs = Date.now();
            root._lastRawVideoPosMs = pos;
            if (!root.mediaViewer.videoPlaying)
                root.smoothVideoPosMs = pos;
        }

        function onVideoPositionChanged(): void {
            if (!root.mediaViewer || videoSeekAnim.running)
                return;
            const p = String(root.mediaViewer.currentPath || "");
            const raw = root.mediaViewer.videoPosition;
            const now = Date.now();
            if (p !== root._lastSmoothVideoPath) {
                root._lastSmoothVideoPath = p;
                root._videoSeekGraceUntil = 0;
                root._videoAnchorPosMs = raw;
                root._videoAnchorClockMs = now;
                root._lastRawVideoPosMs = raw;
                root.smoothVideoPosMs = raw;
                return;
            }
            if (now < root._videoSeekGraceUntil) {
                if (Math.abs(raw - root._videoSeekTargetPos) <= 450) {
                    root._videoSeekGraceUntil = 0;
                } else {
                    return;
                }
            }
            if (raw !== root._lastRawVideoPosMs) {
                root._videoAnchorPosMs = raw;
                root._videoAnchorClockMs = now;
                root._lastRawVideoPosMs = raw;
            }
            if (!root.mediaViewer.videoPlaying || vidSlider.dragging
                    || Math.abs(raw - root.smoothVideoPosMs) > 350 || raw < root.smoothVideoPosMs - 80) {
                const jumpedToStart = !vidSlider.dragging
                    && Tokens.animationsEnabled
                    && raw <= 300
                    && root.smoothVideoPosMs > 600
                    && root.mediaViewer.videoDuration > 0;
                root._videoAnchorPosMs = raw;
                root._videoAnchorClockMs = now;
                if (jumpedToStart) {
                    videoTrackResetAnim.stop();
                    videoSeekAnim.stop();
                    root._videoSeekTargetPos = raw;
                    root.videoAnimPos = root.smoothVideoPosMs;
                    videoSeekAnim.from = root.smoothVideoPosMs;
                    videoSeekAnim.to = raw;
                    root._videoSeekGraceUntil = now + 480;
                    videoSeekAnim.start();
                } else {
                    root.smoothVideoPosMs = raw;
                }
            }
        }
    }

    NumberAnimation {
        id: videoSeekAnim

        target: root
        property: "videoAnimPos"
        duration: Tokens.animationsEnabled ? 180 : 0
        easing.type: Easing.OutCubic
        onFinished: {
            if (root._videoSeekTargetPos >= 0) {
                root.smoothVideoPosMs = root._videoSeekTargetPos;
                root._videoAnchorPosMs = root._videoSeekTargetPos;
                root._videoAnchorClockMs = Date.now();
            }
        }
    }

    NumberAnimation {
        id: audioSeekAnim

        target: root
        property: "audioAnimPos"
        duration: Tokens.animationsEnabled ? 180 : 0
        easing.type: Easing.OutCubic
        onFinished: {
            if (root._audioSeekTargetPos >= 0) {
                root.smoothAudioPosMs = root._audioSeekTargetPos;
                root._audioAnchorPosMs = root._audioSeekTargetPos;
                root._audioAnchorClockMs = Date.now();
            }
        }
    }

    NumberAnimation {
        id: audioTrackResetAnim

        target: root
        property: "audioResetRatio"
        duration: Tokens.animationsEnabled ? 200 : 0
        easing.type: Easing.OutCubic
    }

    NumberAnimation {
        id: videoTrackResetAnim

        target: root
        property: "videoResetRatio"
        duration: Tokens.animationsEnabled ? 200 : 0
        easing.type: Easing.OutCubic
    }

    FrameAnimation {
        id: smoothProgressAnim

        running: (root.videoPlayingNow && !vidSlider.dragging && !videoSeekAnim.running)
            || (root.audioPlayingNow && !audioSlider.dragging && !audioSeekAnim.running)
        onTriggered: {
            const dtMs = frameTime * 1000.0;
            const now = Date.now();
            const alpha = Math.min(1.0, frameTime * 10.0);

            if (root.videoPlayingNow && !vidSlider.dragging && !videoSeekAnim.running && root.mediaViewer) {
                const dur = root.mediaViewer.videoDuration;
                const est = Math.min(dur, root._videoAnchorPosMs + Math.min(350, Math.max(0, now - root._videoAnchorClockMs)));
                let next = Math.min(dur, root.smoothVideoPosMs + dtMs);
                next += (est - next) * alpha;
                root.smoothVideoPosMs = Math.max(0, Math.min(dur, next));
            }

            if (root.audioPlayingNow && !audioSlider.dragging && !audioSeekAnim.running) {
                const dur = audioPlayer.duration;
                const est = Math.min(dur, root._audioAnchorPosMs + Math.min(350, Math.max(0, now - root._audioAnchorClockMs)));
                let next = Math.min(dur, root.smoothAudioPosMs + dtMs);
                next += (est - next) * alpha;
                root.smoothAudioPosMs = Math.max(0, Math.min(dur, next));
            }
        }
    }

    HoverHandler {
        id: dockHover
    }

    Connections {
        target: MprisController
        enabled: !root.videoOwnsMpris

        function onPlayRequested(): void {
            if (root.musicOpen && !root.musicPlaying)
                root.togglePlayPause();
        }
        function onPauseRequested(): void {
            root.pauseMusic();
        }
        function onPlayPauseRequested(): void {
            root.togglePlayPause();
        }
        function onStopRequested(): void {
            if (root.musicOpen) {
                audioPlayer.pause();
                audioPlayer.seekTo(0);
            }
        }
        function onNextRequested(): void {
            root.nextTrack();
        }
        function onPreviousRequested(): void {
            root.prevTrack();
        }
        function onSeekRelativeMsRequested(deltaMs: int): void {
            if (root.musicOpen && audioPlayer.seekable) {
                const dur = Math.max(0, audioPlayer.duration);
                const next = Math.max(0, Math.min(dur, audioPlayer.position + deltaMs));
                audioPlayer.seekTo(next);
                MprisController.notifySeeked(next);
            }
        }
        function onSetPositionMsRequested(posMs: int): void {
            if (root.musicOpen && audioPlayer.seekable) {
                const dur = Math.max(0, audioPlayer.duration);
                const next = Math.max(0, Math.min(dur, posMs));
                audioPlayer.seekTo(next);
                MprisController.notifySeeked(next);
            }
        }
        function onShuffleChangedFromRemote(v: bool): void {
            root.shuffle = v;
        }
        function onLoopStatusChangedFromRemote(s: string): void {
            if (s === "Track")
                root.loopMode = 2;
            else if (s === "Playlist")
                root.loopMode = 1;
            else
                root.loopMode = 0;
        }
        function onVolumeChangedFromRemote(v: real): void {
            AppController.mediaVolume = Colours.clamp(v, 0.0, 1.0);
        }
    }

    AudioSpectrum {
        id: spectrum

        active: root.musicOpen && (root.standaloneAudioMode || root.fullAudioStage)
        playing: root.musicPlaying
        volume: root.musicVolume * root.musicFadeFactor
    }

    Component.onDestruction: {
        spectrum.releaseOutput();
    }

    NumberAnimation {
        id: musicFadeAnim

        target: root
        property: "musicFadeFactor"
        duration: Tokens.animationsEnabled ? 340 : 0
        easing.type: Easing.OutCubic
        onFinished: {
            if (root.musicFadeFactor <= 0.01 && audioPlayer.isPlaying)
                audioPlayer.pause();
        }
    }

    QtObject {
        id: audioPlayer

        readonly property var _backend: audioPlayerLoader.item
        readonly property bool isPlaying: _backend ? Boolean(_backend.isPlaying) : false
        readonly property bool isStopped: _backend ? Boolean(_backend.isStopped) : true
        readonly property bool isEndOfMedia: _backend ? Boolean(_backend.isEndOfMedia) : false
        readonly property int duration: _backend ? Number(_backend.duration) : 0
        readonly property int position: _backend ? Number(_backend.position) : 0
        readonly property bool seekable: _backend ? Boolean(_backend.seekable) : false
        property url source: ""

        function play(): void {
            if (_backend)
                _backend.play();
        }

        function pause(): void {
            if (_backend)
                _backend.pause();
        }

        function stop(): void {
            if (_backend)
                _backend.stop();
        }

        function seekTo(ms: int): void {
            if (_backend)
                _backend.seekTo(ms);
        }
    }

    Loader {
        id: audioPlayerLoader

        active: root.musicOpen && String(audioPlayer.source).length > 0
        asynchronous: false
        source: "AudioPlayerBackend.qml"

        onLoaded: {
            if (item) {
                item.spectrumObj = spectrum;
                if (spectrum.active)
                    spectrum.ensureOutput();
            }
        }

        Binding { target: audioPlayerLoader.item; property: "source"; value: audioPlayer.source; when: audioPlayerLoader.item !== null }
        Binding { target: audioPlayerLoader.item; property: "playbackRate"; value: root.musicRate; when: audioPlayerLoader.item !== null }
        Binding { target: audioPlayerLoader.item; property: "volume"; value: root.musicVolume * root.musicFadeFactor; when: audioPlayerLoader.item !== null }
        Binding { target: audioPlayerLoader.item; property: "audioBufferOutput"; value: root.musicOpen ? spectrum.output : null; when: audioPlayerLoader.item !== null }
        Binding { target: audioPlayerLoader.item; property: "spectrumObj"; value: spectrum; when: audioPlayerLoader.item !== null }
        Binding { target: audioPlayerLoader.item; property: "pendingAutoPlay"; value: root._pendingAudioAutoPlay; when: audioPlayerLoader.item !== null }
        Binding { target: audioPlayerLoader.item; property: "pendingSeekMs"; value: root._pendingAudioSeekMs; when: audioPlayerLoader.item !== null }
        Binding { target: audioPlayerLoader.item; property: "pendingHandoffFrom"; value: root._pendingHandoffFrom; when: audioPlayerLoader.item !== null }
        Binding { target: audioPlayerLoader.item; property: "activeTrackOpen"; value: root.musicOpen; when: audioPlayerLoader.item !== null }

        Connections {
            target: audioPlayerLoader.item

            function onSeekApplied(targetMs: int): void {
                root.smoothAudioPosMs = targetMs;
                root._audioAnchorPosMs = targetMs;
                root._audioAnchorClockMs = Date.now();
                root._lastRawAudioPosMs = targetMs;
                root._pendingAudioSeekMs = -1;
            }

            function onHandoffCompleted(fromId: string): void {
                root._pendingHandoffFrom = "";
                AppController.notifyHandoffComplete(fromId, "audio");
            }

            function onLoadedReady(): void {
                root._audioStepDirection = 0;
                root._audioSkipAttempts = 0;
                root._pendingAudioAutoPlay = true;
                if (root._pendingAudioSeekMs === 0)
                    root._pendingAudioSeekMs = -1;
                root.syncMusicMpris();
            }

            function onTrackEnded(): void {
                if (!root.musicOpen)
                    return;
                const idx = root.pickNextIndex(true);
                if (idx >= 0) {
                    root.lastTrackStepDir = 1;
                    root._audioStepDirection = 1;
                    root._audioSkipAttempts = 0;
                    root.loadTrackAt(idx);
                }
            }

            function onPlaybackStateUpdated(playing: bool, posMs: int): void {
                const clamped = root.musicDurationMs > 0 ? Math.min(root.musicDurationMs, Math.max(0, posMs)) : Math.max(0, posMs);
                root._audioAnchorPosMs = clamped;
                root._audioAnchorClockMs = Date.now();
                root._lastRawAudioPosMs = clamped;
                if (!playing)
                    root.smoothAudioPosMs = clamped;
            }

            function onPositionUpdated(posMs: int): void {
                if (root.musicOpen && !audioSlider.dragging && !audioSeekAnim.running) {
                    const now = Date.now();
                    if (now < root._audioSeekGraceUntil) {
                        if (Math.abs(posMs - root._audioSeekTargetPos) <= 450) {
                            root._audioSeekGraceUntil = 0;
                        } else {
                            if (root.musicOpen && !root.videoOwnsMpris)
                                MprisController.positionMs = posMs;
                            return;
                        }
                    }
                    if (posMs !== root._lastRawAudioPosMs) {
                        root._audioAnchorPosMs = posMs;
                        root._audioAnchorClockMs = now;
                        root._lastRawAudioPosMs = posMs;
                    }
                    if (!root.audioPlayingNow || Math.abs(posMs - root.smoothAudioPosMs) > 350 || posMs < root.smoothAudioPosMs - 80) {
                        root._audioAnchorPosMs = posMs;
                        root._audioAnchorClockMs = now;
                        root.smoothAudioPosMs = posMs;
                    }
                }
                if (root.musicOpen && !root.videoOwnsMpris)
                    MprisController.positionMs = posMs;
            }

            function onMediaLoadError(): void {
                if (!root.musicOpen)
                    return;
                if (root._audioStepDirection !== 0 && root.tracks && root.tracks.length > 1
                        && root._audioSkipAttempts < root.tracks.length - 1) {
                    root._audioSkipAttempts += 1;
                    const step = root._audioStepDirection;
                    const nextIdx = (root.currentIndex + step + root.tracks.length) % root.tracks.length;
                    Qt.callLater(() => root.loadTrackAt(nextIdx));
                    return;
                }
                root._audioStepDirection = 0;
                root.pruneMissingTracks();
            }
        }
    }

    // Flush fullscreen bottom shadow vignette (opacity fade only, never translated off screen edge)
    Rectangle {
        id: fsShadowScrim

        visible: root.fullscreenMode && root.active
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: root.dockContentHeight + Tokens.dp(56)

        gradient: Gradient {
            GradientStop { position: 0.0; color: Qt.alpha("#000000", 0.0) }
            GradientStop { position: 0.45; color: Qt.alpha("#000000", 0.36) }
            GradientStop { position: 1.0; color: Qt.alpha("#000000", 0.78) }
        }
    }

    ColumnLayout {
        id: dockCol

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: root.fullscreenMode ? Tokens.padding.large : 0
        anchors.rightMargin: root.fullscreenMode ? Tokens.padding.large : 0
        spacing: 0

        transform: Translate {
            y: (root.fullscreenMode && !root.hudVisible) ? Tokens.dp(20) : 0

            Behavior on y {
                Anim {
                    type: Anim.FastSpatial
                }
            }
        }

        // Slot 1: Unified Archive / Disk Image <-> Inline Extract Bar
        Item {
            id: archiveExtractSlot

            property bool _snapDiskImage: false
            property string _snapArchiveName: ""
            property bool _snapArchiveHasSel: false

            function syncArchiveSnap(): void {
                if (!root.archiveVisible)
                    return;
                _snapDiskImage = root.isDiskImage;
                const af = root.activeModel ? root.activeModel.archiveFilePath : "";
                _snapArchiveName = af ? af.split("/").pop() : "";
                _snapArchiveHasSel = root.activeModel !== null && root.activeModel.selectedCount > 0;
            }

            Component.onCompleted: syncArchiveSnap()
            Connections {
                target: root
                function onArchiveVisibleChanged(): void { archiveExtractSlot.syncArchiveSnap(); }
                function onIsDiskImageChanged(): void { archiveExtractSlot.syncArchiveSnap(); }
            }
            Connections {
                target: root.activeModel
                function onPathChanged(): void { archiveExtractSlot.syncArchiveSnap(); }
                function onSelectionChanged(): void { archiveExtractSlot.syncArchiveSnap(); }
            }

            Layout.fillWidth: true
            Layout.preferredHeight: root.archiveOrExtractVisible ? root.rowHeight : 0
            Layout.maximumHeight: Layout.preferredHeight
            opacity: root.archiveOrExtractVisible ? 1 : 0
            enabled: root.archiveOrExtractVisible
            clip: true
            layer.enabled: opacity > 0.01 && opacity < 0.99

            Behavior on Layout.preferredHeight {
                enabled: Tokens.animationsEnabled
                NumberAnimation { duration: Math.round(210 * Tokens.anim.durations.scale); easing.type: Easing.OutCubic }
            }
            Behavior on opacity {
                enabled: Tokens.animationsEnabled
                NumberAnimation {
                    duration: Math.round((root.archiveOrExtractVisible ? 180 : 85) * Tokens.anim.durations.scale)
                    easing.type: root.archiveOrExtractVisible ? Easing.OutCubic : Easing.OutQuad
                }
            }

            // Inner container centered vertically so collapsing never slices content from bottom
            Item {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                height: root.rowHeight
                visible: parent.height > 0.5

                // Layer 1: Archive / Disk Image Banner
                RowLayout {
                    id: archiveBannerRow

                    anchors.fill: parent
                    anchors.leftMargin: Tokens.padding.extraSmall
                    anchors.rightMargin: Tokens.padding.extraSmall
                    spacing: Tokens.spacing.medium
                    opacity: root.archiveVisible ? 1 : 0
                    enabled: root.archiveVisible
                    visible: opacity > 0.01
                    layer.enabled: opacity > 0.01 && opacity < 0.99

                    transform: Translate {
                        y: root.archiveVisible ? 0 : -Tokens.dp(6)
                        Behavior on y { Anim { type: Anim.FastSpatial } }
                    }
                    Behavior on opacity { Anim { type: Anim.FastEffects } }

                    StyledRect {
                        Layout.alignment: Qt.AlignVCenter
                        implicitWidth: Tokens.dp(34)
                        implicitHeight: Tokens.dp(34)
                        radius: Tokens.rounding.full
                        color: Colours.ui.archiveIconBg

                        MaterialIcon {
                            anchors.centerIn: parent
                            text: "album"
                            fill: 1
                            fontStyle: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                            grade: 25
                            color: Colours.ui.archiveIconFg
                            opacity: archiveExtractSlot._snapDiskImage ? 1 : 0
                            scale: archiveExtractSlot._snapDiskImage ? 1 : 0.8
                            Behavior on opacity { Anim { type: Anim.FastEffects } }
                            Behavior on scale { Anim { type: Anim.FastSpatial } }
                        }

                        MaterialIcon {
                            anchors.centerIn: parent
                            text: "folder_zip"
                            fill: 1
                            fontStyle: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                            grade: 25
                            color: Colours.ui.archiveIconFg
                            opacity: archiveExtractSlot._snapDiskImage ? 0 : 1
                            scale: archiveExtractSlot._snapDiskImage ? 0.8 : 1
                            Behavior on opacity { Anim { type: Anim.FastEffects } }
                            Behavior on scale { Anim { type: Anim.FastSpatial } }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignVCenter
                        spacing: 0

                        StyledText {
                            Layout.fillWidth: true
                            text: Tr.empty + (archiveExtractSlot._snapDiskImage ? Tr.tr("banner_disk_image") : Tr.tr("archive_banner_title"))
                            font: Tokens.font.body.medium
                            elide: Text.ElideRight
                        }

                        StyledText {
                            Layout.fillWidth: true
                            text: archiveExtractSlot._snapArchiveName
                            font: Tokens.font.label.small
                            color: Colours.palette.m3onSurfaceVariant
                            elide: Text.ElideMiddle
                        }
                    }

                    RowLayout {
                        Layout.alignment: Qt.AlignVCenter
                        spacing: 0

                        DockRevealSlot {
                            shown: archiveExtractSlot._snapDiskImage
                            frozen: !root.archiveVisible
                            gapAfter: Tokens.spacing.small
                            alignLeft: false
                            Layout.alignment: Qt.AlignVCenter

                            ButtonRow {
                                spacing: Tokens.spacing.small

                                IconTextButton {
                                    icon: "album"
                                    text: Tr.empty + Tr.tr("ctx_mount_image")
                                    type: IconTextButton.Tonal
                                    isRound: true
                                    onClicked: if (root.activeModel) AppController.mountDiskImage(root.activeModel.archiveFilePath)
                                }

                                IconTextButton {
                                    icon: "system_update_alt"
                                    text: Tr.empty + Tr.tr("btn_write_image")
                                    type: IconTextButton.Tonal
                                    isRound: true
                                    onClicked: if (root.activeModel) root.writeDiskImageRequested(root.activeModel.archiveFilePath)
                                }
                            }
                        }

                        IconTextButton {
                            Layout.alignment: Qt.AlignVCenter
                            Layout.preferredWidth: implicitWidth
                            icon: "unarchive"
                            text: Tr.empty + (archiveExtractSlot._snapArchiveHasSel ? Tr.tr("ctx_extract_selected") : Tr.tr("btn_extract"))
                            type: IconTextButton.Tonal
                            isRound: true
                            onClicked: root.extractArchiveRequested()

                            Behavior on implicitWidth {
                                enabled: Tokens.animationsEnabled && root.archiveVisible
                                NumberAnimation { duration: Math.round(210 * Tokens.anim.durations.scale); easing.type: Easing.OutCubic }
                            }
                        }
                    }
                }

                // Layer 2: Inline Extract Bar
                RowLayout {
                    id: inlineExtractRow

                    anchors.fill: parent
                    anchors.leftMargin: Tokens.padding.extraSmall
                    anchors.rightMargin: Tokens.padding.extraSmall
                    spacing: Tokens.spacing.small
                    opacity: root.inlineExtractVisible ? 1 : 0
                    enabled: root.inlineExtractVisible
                    visible: opacity > 0.01
                    layer.enabled: opacity > 0.01 && opacity < 0.99

                    transform: Translate {
                        y: root.inlineExtractVisible ? 0 : Tokens.dp(6)
                        Behavior on y { Anim { type: Anim.FastSpatial } }
                    }
                    Behavior on opacity { Anim { type: Anim.FastEffects } }

                    StyledTextField {
                        id: extractField

                        visible: root.inlineExtractTargetFolderName.length === 0
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignVCenter
                        Layout.topMargin: Tokens.dp(4)
                        implicitHeight: Tokens.dp(34)
                        text: root.winCfg.pickerSuggestedName
                        placeholderText: Tr.empty + Tr.tr("picker_extract_folder")
                        verticalPadding: Tokens.dp(4)
                        onTextChanged: root.pickerFilename = text
                        onAccepted: root.inlineExtractConfirmRequested(extractField.text)
                    }

                    StyledText {
                        visible: root.inlineExtractTargetFolderName.length > 0
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignVCenter
                        elide: Text.ElideMiddle
                        font: Tokens.font.body.small
                        color: Colours.palette.m3onSurface
                        text: Tr.empty + Tr.arg1("extract_to_folder", root.inlineExtractTargetFolderName)
                    }

                    TextButton {
                        Layout.alignment: Qt.AlignVCenter
                        text: Tr.empty + Tr.tr("btn_cancel")
                        type: TextButton.Text
                        isRound: true
                        horizontalPadding: Tokens.padding.large
                        verticalPadding: Tokens.padding.small
                        onClicked: root.inlineExtractCancelRequested()
                    }

                    TextButton {
                        Layout.alignment: Qt.AlignVCenter
                        text: Tr.empty + Tr.tr("btn_extract")
                        type: TextButton.Filled
                        isRound: true
                        horizontalPadding: Tokens.padding.large
                        verticalPadding: Tokens.padding.small
                        disabled: root.activeModel === null || root.activeModel.isTrash || root.activeModel.isArchive || root.activeModel.isRecent
                        onClicked: root.inlineExtractConfirmRequested(extractField.text)
                    }
                }
            }
        }

        // Slot 2: Trash Banner Row
        DockDivider {
            shown: root.trashVisible && root.archiveOrExtractVisible
        }

        Item {
            id: trashSlot

            property string _snapTrashSize: ""
            property bool _snapHasAny: false
            property bool _snapHasSelection: false

            function syncTrashSnap(): void {
                if (!root.trashVisible || !root.activeModel)
                    return;
                _snapTrashSize = root.activeModel.formattedTrashSize || "";
                _snapHasAny = root.activeModel.count > 0;
                _snapHasSelection = root.activeModel.selectedCount > 0;
            }

            Component.onCompleted: syncTrashSnap()
            Connections {
                target: root
                function onTrashVisibleChanged(): void { trashSlot.syncTrashSnap(); }
            }
            Connections {
                target: root.activeModel
                function onModelResetCompleted(): void { trashSlot.syncTrashSnap(); }
                function onSelectionChanged(): void { trashSlot.syncTrashSnap(); }
                function onCountChanged(): void { trashSlot.syncTrashSnap(); }
            }

            Layout.fillWidth: true
            Layout.preferredHeight: root.trashVisible ? root.rowHeight : 0
            Layout.maximumHeight: Layout.preferredHeight
            opacity: root.trashVisible ? 1 : 0
            enabled: root.trashVisible
            clip: true
            layer.enabled: opacity > 0.01 && opacity < 0.99

            Behavior on Layout.preferredHeight {
                enabled: Tokens.animationsEnabled
                NumberAnimation { duration: Math.round(210 * Tokens.anim.durations.scale); easing.type: Easing.OutCubic }
            }
            Behavior on opacity {
                enabled: Tokens.animationsEnabled
                NumberAnimation {
                    duration: Math.round((root.trashVisible ? 180 : 85) * Tokens.anim.durations.scale)
                    easing.type: root.trashVisible ? Easing.OutCubic : Easing.OutQuad
                }
            }

            ColumnLayout {
                visible: parent.height > 0.5
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                height: root.rowHeight
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.preferredHeight: root.rowHeight
                    Layout.minimumHeight: root.rowHeight
                    Layout.maximumHeight: root.rowHeight
                    Layout.leftMargin: Tokens.padding.extraSmall
                    Layout.rightMargin: Tokens.padding.extraSmall
                    spacing: Tokens.spacing.medium

                    StyledRect {
                        Layout.alignment: Qt.AlignVCenter
                        implicitWidth: Tokens.dp(34)
                        implicitHeight: Tokens.dp(34)
                        radius: Tokens.rounding.full
                        color: Colours.ui.trashIconBg

                        MaterialIcon {
                            anchors.centerIn: parent
                            text: "delete_sweep"
                            fill: 1
                            fontStyle: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                            grade: 25
                            color: Colours.ui.trashIconFg
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignVCenter
                        spacing: 0

                        StyledText {
                            Layout.fillWidth: true
                            text: Tr.empty + Tr.tr("trash_banner_title")
                            font: Tokens.font.body.medium
                            elide: Text.ElideRight
                        }

                        StyledText {
                            Layout.fillWidth: true
                            text: trashSlot._snapTrashSize
                            font: Tokens.font.label.small
                            color: Colours.palette.m3onSurfaceVariant
                            elide: Text.ElideRight
                        }
                    }

                    // Unified text-editor-grade morphing: "Restore" glides open/closed while persistent button morphs "Empty trash" <-> "Delete permanently"
                    RowLayout {
                        id: trashActionsWrap

                        Layout.alignment: Qt.AlignVCenter
                        spacing: 0
                        visible: trashSlot._snapHasAny

                        DockRevealSlot {
                            shown: trashSlot._snapHasSelection
                            frozen: !root.trashVisible
                            gapAfter: Tokens.spacing.small
                            alignLeft: false
                            Layout.alignment: Qt.AlignVCenter

                            IconTextButton {
                                id: restoreSelBtn

                                icon: "restore_from_trash"
                                text: Tr.empty + Tr.tr("restore_selected")
                                type: IconTextButton.Tonal
                                isRound: true
                                enabled: root.trashVisible && trashSlot._snapHasAny && trashSlot._snapHasSelection
                                onClicked: root.fileOps.restoreTrashItems(root.activeModel.selectedTrashNames())
                            }
                        }

                        IconTextButton {
                            id: emptyOrDeleteBtn

                            Layout.alignment: Qt.AlignVCenter
                            Layout.preferredWidth: implicitWidth
                            icon: trashSlot._snapHasSelection ? "delete" : "delete_forever"
                            text: Tr.empty + (trashSlot._snapHasSelection ? Tr.tr("btn_delete_perm") : Tr.tr("empty_trash"))
                            type: IconTextButton.Tonal
                            isRound: true
                            inactiveColour: Colours.ui.destructiveBg
                            inactiveOnColour: Colours.ui.destructiveFg
                            enabled: root.trashVisible && trashSlot._snapHasAny
                            onClicked: {
                                if (trashSlot._snapHasSelection)
                                    root.deleteSelectedTrashRequested();
                                else
                                    root.emptyTrashRequested();
                            }

                            Behavior on implicitWidth {
                                enabled: Tokens.animationsEnabled && root.trashVisible
                                NumberAnimation { duration: Math.round(220 * Tokens.anim.durations.scale); easing.type: Easing.OutCubic }
                            }
                        }
                    }
                }
            }
        }

        // Slot 3: Unified Clipboard Paste Banner Row (Copy <-> Cut morphs in place)
        DockDivider {
            shown: root.clipboardVisible && (root.archiveOrExtractVisible || root.trashVisible)
        }

        Item {
            id: clipboardSlot

            property bool _snapIsCut: false
            property string _snapTitle: ""
            property string _snapSub: ""
            property bool _snapShowPasteLink: false

            function syncClipSnap(): void {
                if (!root.clipboardVisible)
                    return;
                _snapIsCut = AppController.clipboardIsCut;
                _snapTitle = AppController.clipboardIsCut ? Tr.tr("clip_cut_title") : Tr.tr("clip_copied_title");
                _snapSub = (AppController.clipboardCount === 1 && AppController.clipboardFirstName.length > 0)
                    ? AppController.clipboardFirstName
                    : Tr.pluralItems(AppController.clipboardCount);
                _snapShowPasteLink = AppController.hasClipboardFiles && !AppController.clipboardIsCut;
            }

            Component.onCompleted: syncClipSnap()
            Connections {
                target: root
                function onClipboardVisibleChanged(): void { clipboardSlot.syncClipSnap(); }
            }
            Connections {
                target: AppController
                function onClipboardChanged(): void { clipboardSlot.syncClipSnap(); }
            }

            Layout.fillWidth: true
            Layout.preferredHeight: root.clipboardVisible ? root.rowHeight : 0
            Layout.maximumHeight: Layout.preferredHeight
            opacity: root.clipboardVisible ? 1 : 0
            enabled: root.clipboardVisible
            clip: true
            layer.enabled: opacity > 0.01 && opacity < 0.99

            Behavior on Layout.preferredHeight {
                enabled: Tokens.animationsEnabled
                NumberAnimation { duration: Math.round(210 * Tokens.anim.durations.scale); easing.type: Easing.OutCubic }
            }
            Behavior on opacity {
                enabled: Tokens.animationsEnabled
                NumberAnimation {
                    duration: Math.round((root.clipboardVisible ? 180 : 85) * Tokens.anim.durations.scale)
                    easing.type: root.clipboardVisible ? Easing.OutCubic : Easing.OutQuad
                }
            }

            ColumnLayout {
                visible: parent.height > 0.5
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                height: root.rowHeight
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.preferredHeight: root.rowHeight
                    Layout.minimumHeight: root.rowHeight
                    Layout.maximumHeight: root.rowHeight
                    Layout.leftMargin: Tokens.padding.extraSmall
                    Layout.rightMargin: Tokens.padding.extraSmall
                    spacing: Tokens.spacing.medium

                    StyledRect {
                        Layout.alignment: Qt.AlignVCenter
                        implicitWidth: Tokens.dp(34)
                        implicitHeight: Tokens.dp(34)
                        radius: Tokens.rounding.full
                        color: clipboardSlot._snapIsCut ? Colours.ui.clipboardCutIconBg : Colours.ui.clipboardCopyIconBg

                        MaterialIcon {
                            anchors.centerIn: parent
                            text: "content_cut"
                            fill: 1
                            fontStyle: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                            grade: 25
                            color: Colours.ui.clipboardCutIconFg
                            opacity: clipboardSlot._snapIsCut ? 1 : 0
                            scale: clipboardSlot._snapIsCut ? 1 : 0.8
                            Behavior on opacity { Anim { type: Anim.FastEffects } }
                            Behavior on scale { Anim { type: Anim.FastSpatial } }
                        }

                        MaterialIcon {
                            anchors.centerIn: parent
                            text: "content_copy"
                            fill: 1
                            fontStyle: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                            grade: 25
                            color: Colours.ui.clipboardCopyIconFg
                            opacity: clipboardSlot._snapIsCut ? 0 : 1
                            scale: clipboardSlot._snapIsCut ? 0.8 : 1
                            Behavior on opacity { Anim { type: Anim.FastEffects } }
                            Behavior on scale { Anim { type: Anim.FastSpatial } }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignVCenter
                        spacing: 0

                        StyledText {
                            Layout.fillWidth: true
                            text: Tr.empty + clipboardSlot._snapTitle
                            font: Tokens.font.body.medium
                            elide: Text.ElideRight
                        }

                        StyledText {
                            Layout.fillWidth: true
                            text: Tr.empty + clipboardSlot._snapSub
                            font: Tokens.font.label.small
                            color: Colours.palette.m3onSurfaceVariant
                            elide: Text.ElideMiddle
                        }
                    }

                    RowLayout {
                        Layout.alignment: Qt.AlignVCenter
                        spacing: 0

                        IconTextButton {
                            icon: "content_paste"
                            text: Tr.empty + Tr.tr("ctx_paste")
                            type: IconTextButton.Tonal
                            isRound: true
                            onClicked: root.pasteClipboardRequested()
                        }

                        DockRevealSlot {
                            shown: clipboardSlot._snapShowPasteLink
                            frozen: !root.clipboardVisible
                            gapBefore: Tokens.spacing.small
                            alignLeft: true
                            Layout.alignment: Qt.AlignVCenter

                            IconTextButton {
                                id: pasteLinkBtn

                                icon: "add_link"
                                text: Tr.empty + Tr.tr("ctx_paste_as_link")
                                type: IconTextButton.Tonal
                                isRound: true
                                onClicked: root.pasteAsLinkRequested()
                            }
                        }

                        Item {
                            implicitWidth: Tokens.spacing.small
                            Layout.preferredWidth: Tokens.spacing.small
                        }

                        TextButton {
                            text: Tr.empty + Tr.tr("btn_cancel")
                            type: TextButton.Text
                            isRound: true
                            onClicked: AppController.clearClipboard()
                        }
                    }
                }
            }
        }

        // Slot 5: Background File & Archive Operations Progress
        DockDivider {
            shown: root.opsVisible && root.anyFolderBannerActive
        }

        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: root.opsVisible ? opsCol.implicitHeight : 0
            Layout.maximumHeight: Layout.preferredHeight
            opacity: root.opsVisible ? 1 : 0
            enabled: root.opsVisible
            clip: true
            layer.enabled: opacity > 0.01 && opacity < 0.99

            Behavior on Layout.preferredHeight {
                enabled: Tokens.animationsEnabled
                NumberAnimation { duration: Math.round(210 * Tokens.anim.durations.scale); easing.type: Easing.OutCubic }
            }
            Behavior on opacity {
                enabled: Tokens.animationsEnabled
                NumberAnimation {
                    duration: Math.round((root.opsVisible ? 180 : 85) * Tokens.anim.durations.scale)
                    easing.type: root.opsVisible ? Easing.OutCubic : Easing.OutQuad
                }
            }

            ColumnLayout {
                id: opsCol

                visible: parent.height > 0.5
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: Tokens.spacing.small

                Repeater {
                    model: root.fileOps

                    RowLayout {
                        id: jobRow

                        required property int jobId
                        required property string title
                        required property string detail
                        required property real progress
                        required property string speedText
                        required property bool indeterminate
                        required property bool done
                        required property bool cancelled

                        Layout.fillWidth: true
                        Layout.preferredHeight: root.rowHeight
                        Layout.minimumHeight: root.rowHeight
                        Layout.maximumHeight: root.rowHeight
                        Layout.leftMargin: Tokens.padding.extraSmall
                        Layout.rightMargin: Tokens.padding.extraSmall
                        spacing: Tokens.spacing.medium

                        Item {
                            Layout.alignment: Qt.AlignVCenter
                            implicitWidth: Tokens.dp(34)
                            implicitHeight: Tokens.dp(34)

                            StyledRect {
                                anchors.fill: parent
                                visible: jobRow.done || jobRow.cancelled
                                radius: Tokens.rounding.full
                                color: jobRow.cancelled
                                    ? Qt.alpha(Colours.palette.m3error, Colours.light ? 0.14 : 0.2)
                                    : Colours.palette.m3secondaryContainer

                                MaterialIcon {
                                    anchors.centerIn: parent
                                    text: jobRow.cancelled ? "error" : "task_alt"
                                    fill: 1
                                    fontStyle: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                                    grade: 25
                                    color: jobRow.cancelled ? Colours.palette.m3error : Colours.palette.m3onSecondaryContainer
                                }
                            }

                            LoadingIndicator {
                                anchors.centerIn: parent
                                visible: !jobRow.done && !jobRow.cancelled
                                animated: visible
                                implicitSize: Tokens.dp(30)
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: false
                            Layout.preferredWidth: Math.min(Tokens.dp(220), implicitWidth)
                            Layout.maximumWidth: Tokens.dp(220)
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 0

                            StyledText {
                                Layout.fillWidth: true
                                text: jobRow.title
                                font: Tokens.font.label.large
                                color: Colours.palette.m3onSurface
                                elide: Text.ElideMiddle
                            }

                            StyledText {
                                Layout.fillWidth: true
                                text: jobRow.cancelled
                                    ? (Tr.empty + Tr.tr("ops_cancelled"))
                                    : (jobRow.detail || (Tr.empty + Tr.tr("ops_done")))
                                font: Tokens.font.label.small
                                color: Colours.palette.m3onSurfaceVariant
                                elide: Text.ElideMiddle
                            }
                        }

                        StyledProgressBar {
                            Layout.fillWidth: true
                            Layout.minimumWidth: Tokens.dp(80)
                            Layout.alignment: Qt.AlignVCenter
                            implicitHeight: Tokens.dp(6)
                            value: jobRow.progress
                            indeterminate: !jobRow.done && jobRow.indeterminate
                            wavy: !jobRow.done
                            waveLength: 36 * Tokens.uiScale
                            waveDuration: 1800
                            fgColour: jobRow.cancelled ? Colours.palette.m3error : Colours.palette.m3primary
                            bgColour: Colours.palette.m3secondaryContainer
                        }

                        RowLayout {
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 0

                            StyledText {
                                visible: jobRow.speedText.length > 0
                                text: jobRow.speedText
                                font: Tokens.font.label.small
                                color: Colours.palette.m3primary
                            }

                            DockRevealSlot {
                                id: cancelMorphWrap

                                shown: !jobRow.done && !jobRow.cancelled
                                gapBefore: jobRow.speedText.length > 0 ? Tokens.spacing.extraSmall : 0
                                alignLeft: false
                                Layout.alignment: Qt.AlignVCenter

                                IconTextButton {
                                    id: cancelJobBtn

                                    type: IconTextButton.Tonal
                                    isRound: true
                                    icon: "close"
                                    inactiveColour: Qt.alpha(Colours.palette.m3error, Colours.light ? 0.12 : 0.16)
                                    inactiveOnColour: Colours.palette.m3error
                                    text: Tr.empty + Tr.tr("btn_cancel")
                                    onClicked: root.fileOps.cancelJob(jobRow.jobId)
                                }
                            }
                        }
                    }
                }
            }
        }

        // Slot 5 + 6: Unified Media Controls Row (smooth page transition between Photo & Video)
        DockDivider {
            shown: root.anyMediaControlsVisible && (root.anyFolderBannerActive || root.opsVisible)
        }

        Item {
            id: mediaSlot

            Layout.fillWidth: true
            Layout.preferredHeight: root.anyMediaControlsVisible ? root.rowHeight : 0
            Layout.maximumHeight: Layout.preferredHeight
            opacity: root.anyMediaControlsVisible ? 1 : 0
            enabled: root.anyMediaControlsVisible
            clip: true
            layer.enabled: opacity > 0.01 && opacity < 0.99

            Behavior on Layout.preferredHeight {
                enabled: Tokens.animationsEnabled
                NumberAnimation { duration: Math.round(210 * Tokens.anim.durations.scale); easing.type: Easing.OutCubic }
            }
            Behavior on opacity {
                enabled: Tokens.animationsEnabled
                NumberAnimation {
                    duration: Math.round((root.anyMediaControlsVisible ? 180 : 85) * Tokens.anim.durations.scale)
                    easing.type: root.anyMediaControlsVisible ? Easing.OutCubic : Easing.OutQuad
                }
            }

            Item {
                visible: parent.height > 0.5
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                height: root.rowHeight

                RowLayout {
                    id: mediaControlsRow

                    anchors.fill: parent
                    anchors.leftMargin: Tokens.padding.extraSmall
                    anchors.rightMargin: Tokens.padding.extraSmall
                    spacing: Tokens.spacing.small

                    ButtonRow {
                        Layout.alignment: Qt.AlignVCenter
                        spacing: Tokens.spacing.extraSmall

                        IconButton {
                            visible: root.mediaViewer && root.mediaViewer.playlistCount > 1
                            type: IconButton.Tonal
                            icon: "skip_previous"
                            isRound: false
                            defaultRadius: Tokens.dp(10)
                            shapeMorph: true
                            font: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                            label.grade: 25
                            padding: Tokens.dp(7)
                            onClicked: if (root.mediaViewer) root.mediaViewer.prev()
                        }

                        IconButton {
                            visible: root.mediaViewer && root.mediaViewer.playlistCount > 1
                            type: IconButton.Tonal
                            icon: "skip_next"
                            isRound: false
                            defaultRadius: Tokens.dp(10)
                            shapeMorph: true
                            font: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                            label.grade: 25
                            padding: Tokens.dp(7)
                            onClicked: if (root.mediaViewer) root.mediaViewer.next()
                        }

                        IconButton {
                            visible: root.photoControlsVisible
                            type: IconButton.Tonal
                            icon: "rotate_90_degrees_cw"
                            isRound: false
                            defaultRadius: Tokens.dp(10)
                            shapeMorph: true
                            font: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                            label.grade: 25
                            padding: Tokens.dp(7)
                            onClicked: if (root.mediaViewer) root.mediaViewer.rotateRight()
                        }

                        IconButton {
                            id: vidPlayBtn

                            visible: root.videoControlsVisible
                            type: IconButton.Filled
                            icon: (root.mediaViewer && root.mediaViewer.videoPlaying) ? "pause" : "play_arrow"
                            isRound: true
                            shapeMorph: true
                            font: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                            label.grade: 25
                            padding: Tokens.dp(7)
                            implicitWidth: Math.round(implicitHeight * 1.24)
                            onClicked: if (root.mediaViewer) root.mediaViewer.toggleVideoPlayPause()
                        }
                    }

                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumWidth: root.videoControlsVisible ? Tokens.dp(120) : 0
                        Layout.alignment: Qt.AlignVCenter

                        RowLayout {
                            id: vidTimelineRow

                            anchors.fill: parent
                            spacing: Tokens.spacing.small
                            opacity: root.videoControlsVisible ? 1 : 0
                            enabled: root.videoControlsVisible

                            transform: Translate {
                                y: root.videoControlsVisible ? 0 : 6

                                Behavior on y {
                                    Anim { type: Anim.FastSpatial }
                                }
                            }

                            Behavior on opacity {
                                Anim { type: Anim.FastEffects }
                            }

                            TextMetrics {
                                id: vidTimeMetrics
                                text: root.mediaViewer
                                    ? root.formatMs(Math.max(root.mediaViewer.videoPosition, root.mediaViewer.videoDuration)).replace(/[1-9]/g, "0")
                                    : "0:00"
                                font: Tokens.font.label.small
                            }

                            StyledText {
                                id: vidPosLbl

                                visible: root.videoControlsVisible || vidTimelineRow.opacity > 0.01
                                Layout.preferredWidth: vidTimeMetrics.width + 2
                                Layout.alignment: Qt.AlignVCenter
                                text: root.mediaViewer ? root.formatMs(Math.round(root.smoothVideoPosMs)) : "0:00"
                                color: root.fullscreenMode ? root.fsLightOnDark : Colours.palette.m3onSurfaceVariant
                                font: vidTimeMetrics.font
                                horizontalAlignment: Text.AlignHCenter
                            }

                            StyledSlider {
                                id: vidSlider

                                visible: root.videoControlsVisible || vidTimelineRow.opacity > 0.01
                                Layout.fillWidth: true
                                Layout.minimumWidth: Tokens.dp(56)
                                Layout.alignment: Qt.AlignVCenter
                                implicitHeight: Tokens.dp(12)
                                radius: Tokens.rounding.full
                                fgColour: enabled ? Colours.ui.mediaAccent : Qt.alpha(Colours.palette.m3onSurface, 0.38)
                                bgColour: root.fullscreenMode
                                    ? Qt.alpha(root.fsLightOnDark, 0.28)
                                    : (enabled ? Colours.palette.m3secondaryContainer : Qt.alpha(Colours.palette.m3onSurface, 0.14))
                                value: videoTrackResetAnim.running
                                    ? root.videoResetRatio
                                    : ((root.mediaViewer && root.mediaViewer.videoDuration > 0)
                                        ? (root.smoothVideoPosMs / root.mediaViewer.videoDuration) : 0)
                                enabled: root.mediaViewer !== null && root.mediaViewer.videoSeekable && root.mediaViewer.videoDuration > 0
                                wavy: true
                                animateWave: root.mediaViewer !== null && root.mediaViewer.videoPlaying && root.mediaControlsVisible
                                waveLength: 36 * Tokens.uiScale
                                waveDuration: 1800
                                interactionOnMove: false
                                internalSeekAnim: false
                                onDraggingChanged: {
                                    if (dragging) {
                                        videoSeekAnim.stop();
                                        videoTrackResetAnim.stop();
                                    }
                                }
                                onInteraction: v => {
                                    if (root.mediaViewer && root.mediaViewer.videoDuration > 0) {
                                        const targetMs = Math.round(v * root.mediaViewer.videoDuration);
                                        const now = Date.now();
                                        const startPos = videoTrackResetAnim.running
                                            ? Math.round(root.videoResetRatio * root.mediaViewer.videoDuration)
                                            : root.smoothVideoPosMs;
                                        videoTrackResetAnim.stop();
                                        root._videoSeekTargetPos = targetMs;
                                        root._videoAnchorPosMs = targetMs;
                                        root._videoAnchorClockMs = now;
                                        root._lastRawVideoPosMs = targetMs;
                                        if (vidSlider.releasedFromDrag) {
                                            videoSeekAnim.stop();
                                            root._videoSeekGraceUntil = now + 350;
                                            root.smoothVideoPosMs = targetMs;
                                        } else {
                                            videoSeekAnim.stop();
                                            root.videoAnimPos = startPos;
                                            videoSeekAnim.from = startPos;
                                            videoSeekAnim.to = targetMs;
                                            root._videoSeekGraceUntil = now + 480;
                                            videoSeekAnim.start();
                                        }
                                        root.mediaViewer.seekToMs(targetMs);
                                    }
                                }

                                Binding {
                                    target: vidPosLbl
                                    property: "text"
                                    value: root.mediaViewer ? root.formatMs(Math.round(vidSlider.pos * root.mediaViewer.videoDuration)) : "0:00"
                                    when: vidSlider.dragging
                                }
                            }

                            StyledText {
                                visible: root.videoControlsVisible || vidTimelineRow.opacity > 0.01
                                Layout.preferredWidth: vidTimeMetrics.width + 2
                                Layout.alignment: Qt.AlignVCenter
                                text: (root.mediaViewer && root.mediaViewer.videoDuration > 0)
                                    ? root.formatMs(root.mediaViewer.videoDuration) : "--:--"
                                color: root.fullscreenMode ? root.fsLightOnDark : Colours.palette.m3onSurfaceVariant
                                font: vidTimeMetrics.font
                                horizontalAlignment: Text.AlignHCenter
                            }
                        }
                    }

                    RowLayout {
                        Layout.alignment: Qt.AlignVCenter
                        spacing: Tokens.spacing.extraSmall

                        Item {
                            id: vidSettingsWrap

                            visible: Layout.preferredWidth > 0.5
                            Layout.alignment: Qt.AlignVCenter
                            Layout.preferredWidth: root.videoControlsVisible ? (videoSettingsBtn.implicitWidth + Tokens.spacing.extraSmall) : 0
                            Layout.preferredHeight: videoSettingsBtn.implicitHeight
                            clip: true
                            opacity: root.videoControlsVisible ? 1 : 0
                            enabled: root.videoControlsVisible

                            Behavior on Layout.preferredWidth {
                                enabled: Tokens.animationsEnabled
                                NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
                            }
                            Behavior on opacity {
                                Anim { type: Anim.FastEffects }
                            }

                            IconButton {
                                id: videoSettingsBtn

                                anchors.left: parent.left
                                anchors.verticalCenter: parent.verticalCenter
                                type: IconButton.Text
                                icon: "tune"
                                isRound: true
                                padding: Tokens.dp(2)
                                checked: root.videoPopoverOpen
                                font: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                                label.grade: 25
                                inactiveOnColour: root.fullscreenMode ? root.fsLightOnDark : Colours.palette.m3onSurfaceVariant
                                activeOnColour: Colours.palette.m3primary
                                onClicked: root.videoPopoverOpen = !root.videoPopoverOpen
                            }
                        }

                        IconButton {
                            visible: !root.fullscreenMode && !root.winCfg.isPickerMode
                                && AppController.windowMode !== "multi"
                                && (AppController.windowMode === "single" || root.standaloneMode || AppController.windowMode === "balanced")
                            type: IconButton.Tonal
                            icon: root.standaloneMode
                                ? "folder"
                                : (AppController.windowMode === "single" ? "visibility_off" : "open_in_new")
                            isRound: false
                            defaultRadius: Tokens.dp(10)
                            shapeMorph: true
                            font: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                            label.grade: 25
                            label.fill: root.standaloneMode ? 1 : 0
                            padding: Tokens.dp(7)
                            onClicked: {
                                if (!root.mediaViewer)
                                    return;
                                if (root.standaloneMode || AppController.windowMode === "single")
                                    root.toggleMediaStandaloneRequested();
                                else if (root.mediaViewer.isVideo)
                                    root.detachVideoRequested();
                                else
                                    root.detachPhotoRequested();
                            }
                        }

                        IconButton {
                            visible: !root.winCfg.isPickerMode
                            type: IconButton.Tonal
                            icon: (root.mediaViewer && root.mediaViewer.isFullscreen) ? "close_fullscreen" : "open_in_full"
                            isRound: false
                            defaultRadius: Tokens.dp(10)
                            shapeMorph: true
                            font: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                            label.grade: 25
                            padding: Tokens.dp(7)
                            onClicked: if (root.mediaViewer) root.mediaViewer.toggleFullscreen()
                        }
                    }
                }
            }
        }

        // Slot 7: Text Viewer / Editor Controls Row
        DockDivider {
            shown: root.textControlsVisible && (root.anyFolderBannerActive || root.opsVisible || root.anyMediaControlsVisible)
        }

        Item {
            id: textSlot

            Layout.fillWidth: true
            Layout.preferredHeight: root.textControlsVisible ? root.rowHeight : 0
            Layout.maximumHeight: Layout.preferredHeight
            opacity: root.textControlsVisible ? 1 : 0
            enabled: root.textControlsVisible
            clip: true
            layer.enabled: opacity > 0.01 && opacity < 0.99

            Behavior on Layout.preferredHeight {
                enabled: Tokens.animationsEnabled
                NumberAnimation { duration: Math.round(210 * Tokens.anim.durations.scale); easing.type: Easing.OutCubic }
            }
            Behavior on opacity {
                enabled: Tokens.animationsEnabled
                NumberAnimation {
                    duration: Math.round((root.textControlsVisible ? 180 : 85) * Tokens.anim.durations.scale)
                    easing.type: root.textControlsVisible ? Easing.OutCubic : Easing.OutQuad
                }
            }

            ColumnLayout {
                visible: parent.height > 0.5
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                height: root.rowHeight
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.preferredHeight: root.rowHeight
                    Layout.minimumHeight: root.rowHeight
                    Layout.maximumHeight: root.rowHeight
                    Layout.leftMargin: Tokens.padding.extraSmall
                    Layout.rightMargin: Tokens.padding.extraSmall
                    spacing: Tokens.spacing.small

                    RowLayout {
                        Layout.alignment: Qt.AlignVCenter
                        spacing: 0

                        // Single persistent button morphing smoothly: "Edit" (Tonal) <-> "Save" (Filled)
                        IconTextButton {
                            readonly property bool isEditing: root.textViewer !== null && root.textViewer.editing
                            readonly property bool adminRo: root.textViewer !== null && root.textViewer.readOnlyFile && AppController.hasPkexec

                            Layout.preferredWidth: implicitWidth
                            visible: !root.winCfg.isPickerMode && root.textViewer !== null
                            icon: adminRo ? "admin_panel_settings" : (isEditing ? "save" : "edit")
                            text: Tr.empty + (isEditing
                                ? (adminRo ? Tr.tr("text_admin_save") : Tr.tr("text_save"))
                                : Tr.tr("text_edit"))
                            type: isEditing ? IconTextButton.Filled : IconTextButton.Tonal
                            isRound: true
                            disabled: root.textViewer === null || (isEditing
                                ? !root.textViewer.isDirty
                                : ((root.textViewer.readOnlyFile && !AppController.hasPkexec) || root.textViewer.loadError.length > 0))
                            onClicked: {
                                if (!root.textViewer)
                                    return;
                                if (isEditing)
                                    root.textViewer.saveFile();
                                else
                                    root.textViewer.startEditing();
                            }

                            Behavior on implicitWidth {
                                enabled: Tokens.animationsEnabled
                                NumberAnimation { duration: Math.round(220 * Tokens.anim.durations.scale); easing.type: Easing.OutCubic }
                            }
                        }

                        // "Discard" / "Done" glides open/closed smoothly, shifting Search sideways without snapping
                        DockRevealSlot {
                            shown: !root.winCfg.isPickerMode && root.textViewer !== null && root.textViewer.editing
                            frozen: !root.textControlsVisible
                            gapBefore: Tokens.spacing.extraSmall
                            alignLeft: true
                            Layout.alignment: Qt.AlignVCenter

                            TextButton {
                                id: textDiscardBtn

                                text: Tr.empty + ((root.textViewer && root.textViewer.isDirty) ? Tr.tr("text_discard") : Tr.tr("btn_done"))
                                type: TextButton.Text
                                isRound: true
                                onClicked: if (root.textViewer) root.textViewer.requestDiscardChanges()
                            }
                        }

                        Item {
                            implicitWidth: Tokens.spacing.extraSmall
                            Layout.preferredWidth: Tokens.spacing.extraSmall
                        }

                        IconButton {
                            type: root.textViewer !== null && root.textViewer.searchOpen ? IconButton.Filled : IconButton.Tonal
                            icon: "search"
                            isRound: true
                            shapeMorph: true
                            font: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                            label.grade: 25
                            padding: Tokens.dp(7)
                            disabled: root.textViewer === null || root.textViewer.loadError.length > 0
                            onClicked: if (root.textViewer) root.textViewer.toggleSearch()
                        }
                    }

                    Item {
                        Layout.fillWidth: true
                    }

                    ButtonRow {
                        Layout.alignment: Qt.AlignVCenter
                        spacing: Tokens.spacing.small

                        IconButton {
                            id: textMoreBtn

                            visible: !root.winCfg.isPickerMode
                            type: IconButton.Text
                            icon: "more_vert"
                            isRound: true
                            padding: Tokens.dp(2)
                            font: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                            label.grade: 25
                            inactiveOnColour: Colours.palette.m3onSurfaceVariant
                            onClicked: {
                                const pt = mapToItem(null, width * 0.5, 0);
                                root.textContextRequested(pt.x, pt.y);
                            }
                        }

                        IconButton {
                            visible: !root.winCfg.isPickerMode
                                && AppController.windowMode !== "multi"
                                && (AppController.windowMode === "single" || root.standaloneMode || AppController.windowMode === "balanced")
                            type: IconButton.Tonal
                            icon: root.standaloneMode
                                ? "folder"
                                : (AppController.windowMode === "single" ? "visibility_off" : "open_in_new")
                            isRound: false
                            defaultRadius: Tokens.dp(10)
                            shapeMorph: true
                            font: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                            label.grade: 25
                            label.fill: root.standaloneMode ? 1 : 0
                            padding: Tokens.dp(7)
                            onClicked: {
                                if (!root.textViewer)
                                    return;
                                if (root.standaloneMode || AppController.windowMode === "single")
                                    root.toggleTextStandaloneRequested();
                                else
                                    root.detachTextRequested();
                            }
                        }
                    }
                }
            }
        }

        // Slot 7b: Active Plugin Viewer / Page Controls Row
        DockDivider {
            shown: root.pluginStageDockVisible && (root.anyFolderBannerActive || root.opsVisible || root.anyMediaControlsVisible || root.textControlsVisible)
        }

        Item {
            id: pluginStageDockSlot

            readonly property real targetSlotH: (pluginStageDockLoader.item && pluginStageDockLoader.item.implicitHeight > 0)
                ? pluginStageDockLoader.item.implicitHeight : root.rowHeight

            Layout.fillWidth: true
            Layout.preferredHeight: root.pluginStageDockVisible ? targetSlotH : 0
            Layout.maximumHeight: Layout.preferredHeight
            opacity: root.pluginStageDockVisible ? 1 : 0
            enabled: root.pluginStageDockVisible
            clip: true
            layer.enabled: opacity > 0.01 && opacity < 0.99

            Behavior on Layout.preferredHeight {
                enabled: Tokens.animationsEnabled
                NumberAnimation { duration: Math.round(210 * Tokens.anim.durations.scale); easing.type: Easing.OutCubic }
            }
            Behavior on opacity {
                enabled: Tokens.animationsEnabled
                NumberAnimation {
                    duration: Math.round((root.pluginStageDockVisible ? 180 : 85) * Tokens.anim.durations.scale)
                    easing.type: root.pluginStageDockVisible ? Easing.OutCubic : Easing.OutQuad
                }
            }

            Loader {
                id: pluginStageDockLoader

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                height: pluginStageDockSlot.targetSlotH
                active: root.pluginStageDockVisible && root.pluginStageDockUrl.length > 0
                asynchronous: false
                source: active ? root.pluginStageDockUrl : ""
                onLoaded: {
                    if (item) {
                        if ("stageItem" in item)
                            item.stageItem = root.pluginStageItem;
                        if ("pluginApi" in item)
                            item.pluginApi = root.pluginStageApi;
                        if ("standaloneMode" in item)
                            item.standaloneMode = root.standaloneMode;
                        if ("rowHeight" in item)
                            item.rowHeight = root.rowHeight;
                    }
                }
            }

            Connections {
                target: root
                function onPluginStageItemChanged(): void {
                    if (pluginStageDockLoader.item && ("stageItem" in pluginStageDockLoader.item))
                        pluginStageDockLoader.item.stageItem = root.pluginStageItem;
                }
                function onPluginStageApiChanged(): void {
                    if (pluginStageDockLoader.item && ("pluginApi" in pluginStageDockLoader.item))
                        pluginStageDockLoader.item.pluginApi = root.pluginStageApi;
                }
                function onStandaloneModeChanged(): void {
                    if (pluginStageDockLoader.item && ("standaloneMode" in pluginStageDockLoader.item))
                        pluginStageDockLoader.item.standaloneMode = root.standaloneMode;
                }
            }
        }

        // Slot 7c: Dynamic Plugin Bottom Panels
        Repeater {
            id: pluginPanelsRep

            model: root.winCfg.isPickerMode ? [] : PluginManager.bottomPanels

            ColumnLayout {
                id: pluginPanelWrap

                required property var modelData
                required property int index

                readonly property bool panelShown: !root.settingsOpen
                    && (!root.fullscreenMode || Boolean(modelData.fullscreenVisible))
                    && panelLoader.status === Loader.Ready
                    && panelLoader.item !== null
                    && (panelLoader.item.panelVisible !== undefined ? Boolean(panelLoader.item.panelVisible) : true)
                readonly property real panelH: (panelLoader.item && panelLoader.item.implicitHeight > 0)
                    ? panelLoader.item.implicitHeight : root.rowHeight

                function syncActiveCount(): void {
                    let cnt = 0;
                    for (let i = 0; i < pluginPanelsRep.count; ++i) {
                        const it = pluginPanelsRep.itemAt(i);
                        if (it && it.panelShown)
                            ++cnt;
                    }
                    root._pluginPanelsActiveCount = cnt;
                }

                onPanelShownChanged: syncActiveCount()
                Component.onCompleted: Qt.callLater(syncActiveCount)
                Component.onDestruction: Qt.callLater(syncActiveCount)

                Layout.fillWidth: true
                spacing: 0

                DockDivider {
                    shown: pluginPanelWrap.panelShown && (root.anyFolderBannerActive || root.opsVisible || root.anyMediaControlsVisible || root.textControlsVisible || root.pluginStageDockVisible || pluginPanelWrap.index > 0)
                }

                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: pluginPanelWrap.panelShown ? pluginPanelWrap.panelH : 0
                    Layout.maximumHeight: Layout.preferredHeight
                    opacity: pluginPanelWrap.panelShown ? 1 : 0
                    enabled: pluginPanelWrap.panelShown
                    clip: true
                    layer.enabled: opacity > 0.01 && opacity < 0.99

                    Behavior on Layout.preferredHeight {
                        enabled: Tokens.animationsEnabled
                        NumberAnimation { duration: Math.round(210 * Tokens.anim.durations.scale); easing.type: Easing.OutCubic }
                    }
                    Behavior on opacity {
                        enabled: Tokens.animationsEnabled
                        NumberAnimation {
                            duration: Math.round((pluginPanelWrap.panelShown ? 180 : 85) * Tokens.anim.durations.scale)
                            easing.type: pluginPanelWrap.panelShown ? Easing.OutCubic : Easing.OutQuad
                        }
                    }

                    Loader {
                        id: panelLoader

                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        height: pluginPanelWrap.panelH
                        active: !root.winCfg.isPickerMode && (!root.fullscreenMode || Boolean(pluginPanelWrap.modelData.fullscreenVisible))
                        asynchronous: false
                        source: active ? String(pluginPanelWrap.modelData.qmlUrl || "") : ""
                        onStatusChanged: {
                            if (status === Loader.Error)
                                PluginManager.reportPluginError(String(pluginPanelWrap.modelData.pluginId || ""), "Failed to load bottom panel QML");
                        }
                        onLoaded: {
                            if (item) {
                                if ("pluginId" in item)
                                    item.pluginId = String(pluginPanelWrap.modelData.pluginId || "");
                                if ("panelId" in item)
                                    item.panelId = String(pluginPanelWrap.modelData.panelId || "");
                                if ("pluginApi" in item && root.pluginApiProvider)
                                    item.pluginApi = root.pluginApiProvider(String(pluginPanelWrap.modelData.pluginId || ""));
                                if ("activeModel" in item)
                                    item.activeModel = root.activeModel;
                                if ("fileOps" in item)
                                    item.fileOps = root.fileOps;
                                if ("rowHeight" in item)
                                    item.rowHeight = root.rowHeight;
                            }
                            pluginPanelWrap.syncActiveCount();
                        }
                    }
                }
            }
        }

        // Slot 8: Embedded Music Player Row (strictly separate row below Photo/Clipboard/Trash/Archive)
        DockDivider {
            shown: root.musicRowVisible && root.anyBannerAboveMusic
        }

        Item {
            id: musicSlot

            Layout.fillWidth: true
            Layout.preferredHeight: root.musicRowVisible ? root.rowHeight : 0
            Layout.maximumHeight: Layout.preferredHeight
            opacity: root.musicRowVisible ? 1 : 0
            enabled: root.musicRowVisible
            clip: true
            layer.enabled: opacity > 0.01 && opacity < 0.99

            Behavior on Layout.preferredHeight {
                enabled: Tokens.animationsEnabled
                NumberAnimation { duration: Math.round(210 * Tokens.anim.durations.scale); easing.type: Easing.OutCubic }
            }
            Behavior on opacity {
                enabled: Tokens.animationsEnabled
                NumberAnimation {
                    duration: Math.round((root.musicRowVisible ? 180 : 85) * Tokens.anim.durations.scale)
                    easing.type: root.musicRowVisible ? Easing.OutCubic : Easing.OutQuad
                }
            }

            MouseArea {
                anchors.fill: parent
                z: -1
                acceptedButtons: Qt.RightButton
                enabled: root.musicRowVisible
                onClicked: root.audioPopoverOpen = !root.audioPopoverOpen
            }

            ColumnLayout {
                visible: parent.height > 0.5
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                spacing: 0

                RowLayout {
                    id: musicRow

                    Layout.fillWidth: true
                    Layout.preferredHeight: root.rowHeight
                    Layout.minimumHeight: root.rowHeight
                    Layout.maximumHeight: root.rowHeight
                    Layout.leftMargin: Tokens.padding.extraSmall
                    Layout.rightMargin: Tokens.padding.extraSmall
                    spacing: root.compactMusic ? Tokens.spacing.small : Tokens.spacing.medium

                    // Left: Clickable metadata block
                    StyledRect {
                        id: musicMetaBtn

                        readonly property bool hasCover: coverImg.status === Image.Ready
                        readonly property bool showMeta: !root.standaloneAudioMode && !root.effectiveFullAudio
                        readonly property real coverInset: Math.round((Layout.preferredHeight - Tokens.dp(36)) * 0.5)
                        readonly property real naturalMetaW: Math.min(root.musicMetaMaxW,
                            (hasCover ? (coverInset + Tokens.dp(36) + Tokens.spacing.small) : Tokens.padding.small)
                            + Math.max(titleMeasure.width, artistMeasure.width) + Tokens.padding.small + 2)

                        visible: Layout.preferredWidth > 0.5 || opacity > 0.01
                        enabled: showMeta
                        clip: true
                        opacity: showMeta ? 1 : 0
                        Layout.fillWidth: false
                        Layout.preferredWidth: showMeta ? naturalMetaW : 0
                        Layout.rightMargin: showMeta ? 0 : -musicRow.spacing
                        Layout.maximumWidth: root.musicMetaMaxW
                        Layout.preferredHeight: Tokens.dp(44)
                        Layout.alignment: Qt.AlignVCenter
                        radius: Tokens.rounding.medium
                        color: "transparent"

                        Behavior on Layout.preferredWidth {
                            enabled: Tokens.animationsEnabled && root.animateMusicCompactMode
                            NumberAnimation { duration: 240; easing.type: Easing.OutCubic }
                        }
                        Behavior on Layout.rightMargin {
                            enabled: Tokens.animationsEnabled && root.animateMusicCompactMode
                            NumberAnimation { duration: 240; easing.type: Easing.OutCubic }
                        }
                        Behavior on opacity {
                            enabled: Tokens.animationsEnabled && root.animateMusicCompactMode
                            Anim {
                                type: Anim.FastEffects
                            }
                        }

                        StateLayer {
                            radius: parent.radius
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onClicked: mouse => {
                                if (mouse.button === Qt.RightButton) {
                                    const pt = mapToItem(null, mouse.x, mouse.y);
                                    root.musicContextRequested(pt.x, pt.y);
                                } else if (root.tracks && root.tracks.length > 0) {
                                    root.audioPopoverOpen = false;
                                    root.audioTrackListOpen = !root.audioTrackListOpen;
                                }
                            }
                        }

                        Item {
                            id: musicMetaClip

                            anchors.fill: parent
                            clip: true

                            Connections {
                                target: root
                                function onCurrentPathChanged(): void {
                                    if (root.musicOpen && root.musicRowVisible) {
                                        const dir = root.lastTrackStepDir !== 0 ? root.lastTrackStepDir : 1;
                                        trackSwitchAnim.stop();
                                        musicMetaShift.x = dir * Tokens.dp(24);
                                        musicMetaContent.opacity = 0;
                                        trackSwitchAnim.start();
                                    }
                                }
                            }

                            ParallelAnimation {
                                id: trackSwitchAnim

                                NumberAnimation {
                                    target: musicMetaContent
                                    property: "opacity"
                                    to: 1
                                    duration: Tokens.animationsEnabled ? 180 : 0
                                    easing.type: Easing.OutCubic
                                }
                                NumberAnimation {
                                    target: musicMetaShift
                                    property: "x"
                                    to: 0
                                    duration: Tokens.animationsEnabled ? 220 : 0
                                    easing.type: Easing.OutCubic
                                }
                            }

                            RowLayout {
                                id: musicMetaContent

                                anchors.fill: parent
                                anchors.leftMargin: musicMetaBtn.hasCover ? musicMetaBtn.coverInset : Tokens.padding.small
                                anchors.rightMargin: Tokens.padding.small
                                spacing: musicMetaBtn.hasCover ? Tokens.spacing.small : 0

                                transform: Translate {
                                    id: musicMetaShift
                                    x: 0
                                }

                                TextMetrics {
                                    id: titleMeasure
                                    font: Tokens.font.label.large
                                    text: root.trackTitle
                                }

                                TextMetrics {
                                    id: artistMeasure
                                    font: Tokens.font.label.small
                                    text: root.trackArtist.length > 0 ? root.trackArtist : (Tr.empty + Tr.tr("music_unknown_artist"))
                                }

                                Item {
                                    readonly property real coverPx: Tokens.dp(36)

                                    Layout.alignment: Qt.AlignVCenter
                                    Layout.preferredWidth: musicMetaBtn.hasCover ? coverPx : 0
                                    Layout.minimumWidth: musicMetaBtn.hasCover ? coverPx : 0
                                    Layout.maximumWidth: musicMetaBtn.hasCover ? coverPx : 0
                                    Layout.preferredHeight: coverPx
                                    Layout.minimumHeight: coverPx
                                    Layout.maximumHeight: coverPx
                                    implicitWidth: musicMetaBtn.hasCover ? coverPx : 0
                                    implicitHeight: coverPx
                                    opacity: musicMetaBtn.hasCover ? 1 : 0

                                    StyledClippingRect {
                                        width: parent.width
                                        height: parent.height
                                        anchors.centerIn: parent
                                        radius: Math.max(Tokens.dp(6), musicMetaBtn.radius - musicMetaBtn.coverInset)
                                        visible: musicMetaBtn.hasCover
                                        color: Colours.palette.m3surfaceContainerHighest

                                        Image {
                                            id: coverImg

                                            anchors.fill: parent
                                            asynchronous: true
                                            cache: false
                                            smooth: true
                                            fillMode: Image.PreserveAspectCrop
                                            sourceSize.width: 96
                                            sourceSize.height: 96
                                            source: root.musicOpen && root.currentPath.length > 0
                                                ? ("image://nest-thumb/" + encodeURIComponent(root.currentPath)) : ""
                                        }
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.alignment: Qt.AlignVCenter
                                    spacing: 0

                                    Flickable {
                                        id: titleFlick

                                        readonly property real overflowPx: Math.max(0, titleTxt.implicitWidth - width)
                                        readonly property real fadePx: Math.min(Tokens.dp(18), width * 0.24)
                                        readonly property real fadeRatio: width > 0 ? Math.min(0.24, fadePx / width) : 0.1
                                        readonly property real leftFadeOpacity: overflowPx > 1
                                            ? (1.0 - Math.min(1.0, Math.max(0.0, contentX / Math.max(1, fadePx))))
                                            : 1.0
                                        readonly property real rightFadeOpacity: overflowPx > 1
                                            ? (1.0 - Math.min(1.0, Math.max(0.0, (overflowPx - contentX) / Math.max(1, fadePx))))
                                            : 1.0

                                        Layout.fillWidth: true
                                        implicitHeight: titleTxt.implicitHeight
                                        clip: true
                                        flickableDirection: Flickable.HorizontalFlick
                                        boundsBehavior: Flickable.StopAtBounds
                                        contentWidth: Math.max(width, titleTxt.implicitWidth)
                                        contentHeight: titleTxt.implicitHeight
                                        interactive: false

                                        layer.enabled: leftFadeOpacity < 0.999 || rightFadeOpacity < 0.999
                                        layer.effect: Mask {
                                            maskSource: titleFadeMask

                                            Rectangle {
                                                id: titleFadeMask

                                                anchors.fill: parent
                                                visible: false
                                                layer.enabled: titleFlick.layer.enabled

                                                gradient: Gradient {
                                                    orientation: Gradient.Horizontal

                                                    GradientStop {
                                                        position: 0
                                                        color: Qt.rgba(0, 0, 0, titleFlick.leftFadeOpacity)
                                                    }
                                                    GradientStop {
                                                        position: titleFlick.fadeRatio
                                                        color: Qt.rgba(0, 0, 0, 1)
                                                    }
                                                    GradientStop {
                                                        position: 1 - titleFlick.fadeRatio
                                                        color: Qt.rgba(0, 0, 0, 1)
                                                    }
                                                    GradientStop {
                                                        position: 1
                                                        color: Qt.rgba(0, 0, 0, titleFlick.rightFadeOpacity)
                                                    }
                                                }
                                            }
                                        }

                                        SequentialAnimation {
                                            id: titleMarquee

                                            running: Tokens.animationsEnabled && root.musicRowVisible && titleFlick.overflowPx > 2
                                            loops: Animation.Infinite
                                            onRunningChanged: {
                                                if (!running)
                                                    titleFlick.contentX = 0;
                                            }

                                            PauseAnimation { duration: 2200 }
                                            NumberAnimation {
                                                target: titleFlick
                                                property: "contentX"
                                                from: 0
                                                to: titleFlick.overflowPx
                                                duration: Math.max(1100, Math.round(titleFlick.overflowPx * 30))
                                                easing.type: Easing.InOutSine
                                            }
                                            PauseAnimation { duration: 1500 }
                                            NumberAnimation {
                                                target: titleFlick
                                                property: "contentX"
                                                to: 0
                                                duration: 650
                                                easing.type: Easing.OutCubic
                                            }
                                        }

                                        StyledText {
                                            id: titleTxt

                                            text: root.trackTitle
                                            font: Tokens.font.label.large
                                            color: Colours.palette.m3onSurface
                                        }
                                    }

                                    StyledText {
                                        Layout.fillWidth: true
                                        text: root.trackArtist.length > 0 ? root.trackArtist : (Tr.empty + Tr.tr("music_unknown_artist"))
                                        font: Tokens.font.label.small
                                        color: Colours.palette.m3onSurfaceVariant
                                        elide: Text.ElideRight
                                    }
                                }
                            }
                        }
                    }

                    // Center: Constant-wavelength sleek wavy timeline
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.minimumWidth: Tokens.dp(116)
                        Layout.alignment: Qt.AlignVCenter
                        spacing: Tokens.spacing.small

                        TextMetrics {
                            id: audioTimeMetrics
                            text: root.formatMs(Math.max(audioPlayer.position, audioPlayer.duration)).replace(/[1-9]/g, "0")
                            font: Tokens.font.label.small
                        }

                        StyledText {
                            id: audioPosLbl

                            Layout.preferredWidth: Math.max(Tokens.dp(30), audioTimeMetrics.width + 2)
                            Layout.alignment: Qt.AlignVCenter
                            text: root.formatMs(Math.round(root.smoothAudioPosMs))
                            color: Colours.palette.m3onSurfaceVariant
                            font: audioTimeMetrics.font
                            horizontalAlignment: Text.AlignHCenter
                        }

                        StyledSlider {
                            id: audioSlider

                            Layout.fillWidth: true
                            Layout.minimumWidth: Tokens.dp(48)
                            Layout.alignment: Qt.AlignVCenter
                            implicitHeight: Tokens.dp(12)
                            radius: Tokens.rounding.full
                            fgColour: enabled ? Colours.ui.mediaAccent : Qt.alpha(Colours.palette.m3onSurface, 0.38)
                            value: audioTrackResetAnim.running
                                ? root.audioResetRatio
                                : (audioPlayer.duration > 0 ? (root.smoothAudioPosMs / audioPlayer.duration) : 0)
                            enabled: audioPlayer.seekable && audioPlayer.duration > 0
                            wavy: true
                            animateWave: root.musicPlaying
                            waveLength: 36 * Tokens.uiScale
                            waveDuration: 1800
                            interactionOnMove: false
                            internalSeekAnim: false
                            onDraggingChanged: {
                                if (dragging) {
                                    audioSeekAnim.stop();
                                    audioTrackResetAnim.stop();
                                }
                            }
                            onInteraction: v => {
                                if (audioPlayer.seekable && audioPlayer.duration > 0) {
                                    const pos = Math.round(v * audioPlayer.duration);
                                    const now = Date.now();
                                    const startPos = audioTrackResetAnim.running
                                        ? Math.round(root.audioResetRatio * audioPlayer.duration)
                                        : root.smoothAudioPosMs;
                                    audioTrackResetAnim.stop();
                                    root._audioSeekTargetPos = pos;
                                    root._audioAnchorPosMs = pos;
                                    root._audioAnchorClockMs = now;
                                    root._lastRawAudioPosMs = pos;
                                    if (audioSlider.releasedFromDrag) {
                                        audioSeekAnim.stop();
                                        root._audioSeekGraceUntil = now + 350;
                                        root.smoothAudioPosMs = pos;
                                    } else {
                                        audioSeekAnim.stop();
                                        root.audioAnimPos = startPos;
                                        audioSeekAnim.from = startPos;
                                        audioSeekAnim.to = pos;
                                        root._audioSeekGraceUntil = now + 480;
                                        audioSeekAnim.start();
                                    }
                                    audioPlayer.seekTo(pos);
                                    MprisController.notifySeeked(pos);
                                }
                            }

                            Binding {
                                target: audioPosLbl
                                property: "text"
                                value: root.formatMs(Math.round(audioSlider.pos * audioPlayer.duration))
                                when: audioSlider.dragging
                            }
                        }

                        StyledText {
                            Layout.preferredWidth: Math.max(Tokens.dp(30), audioTimeMetrics.width + 2)
                            Layout.alignment: Qt.AlignVCenter
                            text: audioPlayer.duration > 0 ? root.formatMs(audioPlayer.duration) : "--:--"
                            color: Colours.palette.m3onSurfaceVariant
                            font: audioTimeMetrics.font
                            horizontalAlignment: Text.AlignHCenter
                        }
                    }

                    // Right: Equal spacing around transport buttons (tune <-> transport <-> close)
                    RowLayout {
                        id: musicTransportRow

                        Layout.fillWidth: false
                        Layout.alignment: Qt.AlignVCenter
                        spacing: root.compactMusic ? 2 : Tokens.spacing.extraSmall

                        IconButton {
                            id: audioSettingsBtn

                            Layout.alignment: Qt.AlignVCenter
                            icon: "tune"
                            type: IconButton.Text
                            isRound: true
                            checked: root.audioPopoverOpen
                            padding: Tokens.dp(2)
                            font: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                            label.grade: 25
                            inactiveOnColour: Colours.palette.m3onSurfaceVariant
                            activeOnColour: Colours.palette.m3primary
                            onClicked: root.audioPopoverOpen = !root.audioPopoverOpen
                        }

                        ButtonRow {
                            spacing: root.compactMusic ? 2 : Tokens.spacing.extraSmall

                            IconButton {
                                type: IconButton.Tonal
                                icon: "skip_previous"
                                isRound: false
                                defaultRadius: Tokens.dp(10)
                                shapeMorph: true
                                font: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                                label.grade: 25
                                padding: root.compactMusic ? Tokens.dp(4) : Tokens.dp(6)
                                disabled: !root.tracks || root.tracks.length === 0
                                onClicked: root.prevTrack()
                            }

                            IconButton {
                                type: IconButton.Filled
                                icon: root.musicPlaying ? "pause" : "play_arrow"
                                isRound: true
                                shapeMorph: true
                                font: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                                label.grade: 25
                                padding: root.compactMusic ? Tokens.dp(4) : Tokens.dp(6)
                                implicitWidth: Math.round(implicitHeight * (root.compactMusic ? 1.12 : 1.22))
                                onClicked: root.togglePlayPause()
                            }

                            IconButton {
                                type: IconButton.Tonal
                                icon: "skip_next"
                                isRound: false
                                defaultRadius: Tokens.dp(10)
                                shapeMorph: true
                                font: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                                label.grade: 25
                                padding: root.compactMusic ? Tokens.dp(4) : Tokens.dp(6)
                                disabled: !root.tracks || root.tracks.length <= 1
                                onClicked: root.nextTrack()
                            }
                        }

                        Item {
                            id: musicCloseWrap

                            readonly property bool showClose: !root.standaloneAudioMode && !root.effectiveFullAudio

                            visible: Layout.preferredWidth > 0.5 || opacity > 0.01
                            enabled: showClose
                            clip: true
                            opacity: showClose ? 1 : 0
                            Layout.alignment: Qt.AlignVCenter
                            Layout.preferredWidth: showClose ? musicCloseBtn.implicitWidth : 0
                            Layout.leftMargin: showClose ? 0 : -musicTransportRow.spacing
                            Layout.preferredHeight: musicCloseBtn.implicitHeight

                            Behavior on Layout.preferredWidth {
                                enabled: Tokens.animationsEnabled && root.animateMusicCompactMode
                                NumberAnimation { duration: 240; easing.type: Easing.OutCubic }
                            }
                            Behavior on Layout.leftMargin {
                                enabled: Tokens.animationsEnabled && root.animateMusicCompactMode
                                NumberAnimation { duration: 240; easing.type: Easing.OutCubic }
                            }
                            Behavior on opacity {
                                enabled: Tokens.animationsEnabled && root.animateMusicCompactMode
                                Anim {
                                    type: Anim.FastEffects
                                }
                            }

                            IconButton {
                                id: musicCloseBtn

                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                icon: "close"
                                type: IconButton.Text
                                isRound: true
                                padding: Tokens.dp(2)
                                font: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                                label.grade: 25
                                inactiveOnColour: Colours.palette.m3onSurfaceVariant
                                onClicked: root.stopMusic()
                            }
                        }
                    }
                }
            }
        }

        // Slot 9: Save / Extract / Open Picker Confirmation Bar (ALWAYS bottom-most!)
        DockDivider {
            shown: root.standalonePickerVisible && (root.anyBannerAboveMusic || root.musicRowVisible)
        }

        Item {
            id: pickerSlot

            readonly property real slotHeight: root.rowHeight

            Layout.fillWidth: true
            Layout.preferredHeight: root.standalonePickerVisible ? slotHeight : 0
            Layout.maximumHeight: Layout.preferredHeight
            opacity: root.standalonePickerVisible ? 1 : 0
            enabled: root.standalonePickerVisible
            clip: true
            layer.enabled: opacity > 0.01 && opacity < 0.99

            Behavior on Layout.preferredHeight {
                enabled: Tokens.animationsEnabled
                NumberAnimation { duration: Math.round(210 * Tokens.anim.durations.scale); easing.type: Easing.OutCubic }
            }
            Behavior on opacity {
                enabled: Tokens.animationsEnabled
                NumberAnimation {
                    duration: Math.round((root.standalonePickerVisible ? 180 : 85) * Tokens.anim.durations.scale)
                    easing.type: root.standalonePickerVisible ? Easing.OutCubic : Easing.OutQuad
                }
            }

            ColumnLayout {
                visible: parent.height > 0.5
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                height: pickerSlot.slotHeight
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.preferredHeight: pickerSlot.slotHeight
                    Layout.minimumHeight: pickerSlot.slotHeight
                    Layout.maximumHeight: pickerSlot.slotHeight
                    Layout.leftMargin: Tokens.padding.extraSmall
                    Layout.rightMargin: Tokens.padding.extraSmall
                    spacing: Tokens.spacing.small

                    StyledTextField {
                        id: pickerField

                        visible: root.winCfg.pickerMode === "save"
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignVCenter
                        Layout.topMargin: Tokens.dp(4)
                        implicitHeight: Tokens.dp(34)
                        text: root.winCfg.pickerSuggestedName
                        placeholderText: Tr.empty + (root.winCfg.pickerExtractMode
                            ? Tr.tr("picker_extract_folder")
                            : Tr.tr("picker_filename"))
                        verticalPadding: Tokens.dp(4)
                        onTextChanged: root.pickerFilename = text
                        onAccepted: root.pickerConfirmRequested(pickerField.text)
                    }

                    StyledText {
                        visible: root.winCfg.pickerMode === "open"
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignVCenter
                        elide: Text.ElideMiddle
                        font: Tokens.font.body.small
                        color: root.pickerCanConfirmOpen ? Colours.palette.m3onSurface : Colours.palette.m3onSurfaceVariant
                        text: {
                            const selTick = root.activeModel ? root.activeModel.selectedCount : 0;
                            if (selTick < 0)
                                return "";
                            if (root.winCfg.pickerDirectory && root.activeModel) {
                                const paths = root.activeModel.selectedPaths();
                                const dirNames = [];
                                for (let i = 0; i < paths.length; ++i) {
                                    const idx = root.activeModel.indexOfPath(paths[i]);
                                    if (idx >= 0 && root.activeModel.get(idx).isDir)
                                        dirNames.push(root.activeModel.get(idx).name);
                                }
                                if (dirNames.length === 1)
                                    return Tr.empty + Tr.arg1("picker_selected_folder", dirNames[0]);
                                if (dirNames.length > 1)
                                    return Tr.empty + Tr.pluralItems(dirNames.length);
                                const cur = (root.activeModel.path || "/").replace(/\/+$/, "");
                                const base = cur.split("/").pop() || "/";
                                return Tr.empty + Tr.arg1("picker_selected_folder", base);
                            }
                            if (root.mediaViewer && root.mediaViewer.open)
                                return Tr.empty + Tr.arg1("picker_selected_viewing", root.mediaViewer.currentTitle);
                            if (root.textViewer && root.textViewer.open)
                                return Tr.empty + Tr.arg1("picker_selected_viewing", root.textViewer.fileName);
                            if (root.selectedOpenFileCount > 0 && root.activeModel) {
                                const paths = root.activeModel.selectedPaths();
                                const names = [];
                                for (let i = 0; i < paths.length; ++i) {
                                    const idx = root.activeModel.indexOfPath(paths[i]);
                                    if (idx >= 0 && !root.activeModel.get(idx).isDir)
                                        names.push(root.activeModel.get(idx).name);
                                }
                                if (names.length === 1)
                                    return names[0];
                                if (names.length > 1)
                                    return Tr.empty + Tr.pluralFiles(names.length);
                            }
                            return Tr.empty + Tr.tr("picker_selected_none");
                        }
                    }

                    // Filter type selector when --filters was passed
                    SplitButton {
                        id: pickerFilterBtn

                        Layout.alignment: Qt.AlignVCenter
                        visible: root.winCfg.pickerMode === "open" && root.pickerFilterList.length > 0
                        type: SplitButton.Tonal
                        menuOnTop: true
                        fallbackIcon: "filter_alt"
                        fallbackText: root.pickerFilterList.length > 0 && root.pickerFilterIndex < root.pickerFilterList.length
                            ? String(root.pickerFilterList[root.pickerFilterIndex].label || "")
                            : (Tr.empty + Tr.tr("picker_all_files"))

                        function rebuildItems(): void {
                            let hasAll = false;
                            for (let j = 0; j < root.pickerFilterList.length; ++j) {
                                const ex = root.pickerFilterList[j].extensions;
                                if (!ex || ex.length === 0) {
                                    hasAll = true;
                                    break;
                                }
                            }
                            const src = hasAll
                                ? root.pickerFilterList
                                : root.pickerFilterList.concat([{ label: Tr.tr("picker_all_files"), extensions: [] }]);
                            const built = [];
                            for (let i = 0; i < src.length; ++i) {
                                const obj = filterMenuItemComp.createObject(pickerFilterBtn, {
                                    filterIdx: i,
                                    filterData: src[i]
                                });
                                if (obj)
                                    built.push(obj);
                            }
                            menuItems = built;
                        }

                        Component.onCompleted: rebuildItems()
                        stateLayer.onClicked: expanded = !expanded

                        Component {
                            id: filterMenuItemComp

                            MenuItem {
                                id: fItem
                                property int filterIdx: 0
                                property var filterData: ({})
                                text: String(filterData.label || "")
                                activeIcon: "filter_alt"
                                icon: root.pickerFilterIndex === filterIdx ? "check" : ""
                                onClicked: {
                                    root.pickerFilterIndex = fItem.filterIdx;
                                    root.pickerFilterChanged(fItem.filterData.extensions || []);
                                }
                            }
                        }
                    }

                    TextButton {
                        Layout.alignment: Qt.AlignVCenter
                        text: Tr.empty + Tr.tr("btn_cancel")
                        type: TextButton.Text
                        isRound: true
                        horizontalPadding: Tokens.padding.large
                        verticalPadding: Tokens.padding.small
                        onClicked: root.pickerCancelRequested()
                    }

                    TextButton {
                        Layout.alignment: Qt.AlignVCenter
                        text: {
                            if (root.winCfg.pickerMode === "save" && root.winCfg.pickerExtractMode)
                                return Tr.empty + Tr.tr("btn_extract");
                            if (root.winCfg.pickerAcceptLabel.length > 0)
                                return root.winCfg.pickerAcceptLabel;
                            if (root.winCfg.pickerMode === "save")
                                return Tr.empty + Tr.tr("btn_save");
                            if (root.winCfg.pickerDirectory)
                                return Tr.empty + Tr.tr("btn_select_folder");
                            return Tr.empty + Tr.tr("btn_launch");
                        }
                        type: TextButton.Filled
                        isRound: true
                        horizontalPadding: Tokens.padding.large
                        verticalPadding: Tokens.padding.small
                        disabled: {
                            if (root.winCfg.pickerMode === "save")
                                return !root.winCfg.pickerExtractMode && pickerField.text.trim().length === 0;
                            return !root.pickerCanConfirmOpen;
                        }
                        onClicked: root.pickerConfirmRequested(pickerField.text)
                    }
                }
            }
        }
    }

    component DockDivider: Item {
        required property bool shown

        Layout.fillWidth: true
        Layout.preferredHeight: shown ? root.dividerBandH : 0
        Layout.maximumHeight: Layout.preferredHeight
        opacity: shown ? 1 : 0
        visible: Layout.preferredHeight > 0.5 || opacity > 0.01
        clip: true

        Behavior on Layout.preferredHeight {
            enabled: Tokens.animationsEnabled
            NumberAnimation { duration: Math.round(210 * Tokens.anim.durations.scale); easing.type: Easing.OutCubic }
        }
        Behavior on opacity {
            enabled: Tokens.animationsEnabled
            NumberAnimation { duration: Math.round((shown ? 160 : 85) * Tokens.anim.durations.scale); easing.type: Easing.OutQuad }
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: Tokens.padding.small
            anchors.rightMargin: Tokens.padding.small
            height: 1
            color: Qt.alpha(Colours.palette.m3outlineVariant, 0.25)
        }
    }

    component UpwardPopoverFrame: MouseArea {
        id: popOverlay

        required property Item anchorBtn
        property bool open: false
        default property alias body: popCol.data

        signal dismissRequested()

        parent: popOverlay.anchorBtn && popOverlay.anchorBtn.Window.window
            ? popOverlay.anchorBtn.Window.window.contentItem : null
        anchors.fill: parent
        z: 950
        enabled: open
        visible: opacity > 0.01
        opacity: open ? 1 : 0
        acceptedButtons: Qt.AllButtons
        hoverEnabled: open
        onClicked: popOverlay.dismissRequested()

        Behavior on opacity {
            Anim {
                type: Anim.FastEffects
            }
        }

        property int anchorTick: 0
        onOpenChanged: if (open) anchorTick++

        Elevation {
            id: popCard

            x: {
                const _t = popOverlay.anchorTick;
                if (!popOverlay.parent || !popOverlay.anchorBtn)
                    return 0;
                const raw = popOverlay.anchorBtn.mapToItem(popOverlay.parent, popOverlay.anchorBtn.width - width, 0).x;
                return Math.max(Tokens.padding.small, Math.min(raw, popOverlay.parent.width - width - Tokens.padding.small));
            }
            y: {
                const _t = popOverlay.anchorTick;
                if (!popOverlay.parent || !popOverlay.anchorBtn)
                    return 0;
                const raw = popOverlay.anchorBtn.mapToItem(popOverlay.parent, 0, 0).y - height - Tokens.spacing.small;
                return Math.max(Tokens.padding.small, Math.min(raw, popOverlay.parent.height - height - Tokens.padding.small));
            }
            radius: Tokens.rounding.large
            level: 3
            implicitWidth: Tokens.dp(256)
            implicitHeight: popCol.implicitHeight + popCol.anchors.margins * 2

            transform: Scale {
                yScale: popOverlay.open ? 1 : 0.85
                origin.y: popCard.height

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
                border.color: Qt.alpha(Colours.palette.m3outlineVariant, 0.25)

                ColumnLayout {
                    id: popCol

                    anchors.fill: parent
                    anchors.margins: Tokens.padding.small
                    spacing: Tokens.spacing.small
                }
            }
        }
    }

    // Compact dock track list popover (centered horizontally above music bar)
    MouseArea {
        id: dockTrackListPopover

        readonly property bool open: root.audioTrackListOpen && root.musicRowVisible && !root.effectiveFullAudio && !root.standaloneAudioMode
        property int anchorTick: 0
        property var titleCache: ({})

        function resolveTrackTitle(item: var): string {
            if (!item)
                return "";
            const p = String(item.path || "");
            if (p.length > 0) {
                if (titleCache[p] !== undefined)
                    return titleCache[p];
                const meta = AppController.readAudioMeta(p);
                const metaTitle = meta && meta.title ? String(meta.title).trim() : "";
                if (metaTitle.length > 0) {
                    titleCache[p] = metaTitle;
                    return metaTitle;
                }
            }
            if (item.baseName && String(item.baseName).length > 0)
                return String(item.baseName);
            const raw = String(item.displayName || item.name || "");
            const dot = raw.lastIndexOf(".");
            if (dot > 0) {
                const ext = raw.substring(dot + 1);
                if (ext.length >= 1 && ext.length <= 12 && !/\s/.test(ext) && /[a-zA-Z]/.test(ext))
                    return raw.substring(0, dot);
            }
            return raw;
        }

        Connections {
            target: root

            function onTracksChanged(): void {
                dockTrackListPopover.titleCache = ({});
            }
        }

        parent: musicRow.Window.window ? musicRow.Window.window.contentItem : root
        anchors.fill: parent
        z: 955
        enabled: open
        visible: opacity > 0.01
        opacity: open ? 1 : 0
        acceptedButtons: Qt.AllButtons
        hoverEnabled: open
        onClicked: root.audioTrackListOpen = false
        onOpenChanged: {
            if (open) {
                anchorTick++;
                Qt.callLater(() => {
                    if (root.currentIndex >= 0 && root.currentIndex < dockTrackList.count)
                        dockTrackList.positionViewAtIndex(root.currentIndex, ListView.Center);
                });
            }
        }

        Behavior on opacity {
            Anim {
                type: Anim.FastEffects
            }
        }

        Elevation {
            id: dockTrackListCard

            x: {
                const _t = dockTrackListPopover.anchorTick;
                if (!dockTrackListPopover.parent)
                    return 0;
                const raw = musicMetaBtn.mapToItem(dockTrackListPopover.parent, 0, 0).x;
                return Math.round(Math.max(Tokens.padding.small, Math.min(raw, dockTrackListPopover.parent.width - width - Tokens.padding.small)));
            }
            y: {
                const _t = dockTrackListPopover.anchorTick;
                if (!dockTrackListPopover.parent)
                    return 0;
                const raw = musicMetaBtn.mapToItem(dockTrackListPopover.parent, 0, 0).y - height - Tokens.spacing.small;
                return Math.round(Math.max(Tokens.padding.small, Math.min(raw, dockTrackListPopover.parent.height - height - Tokens.padding.small)));
            }
            radius: Tokens.rounding.large
            level: 3
            implicitWidth: Math.round(Tokens.dp(276))
            implicitHeight: Math.round(Math.min(Tokens.dp(320), dockTrackList.contentHeight) + Tokens.padding.small * 2)

            transform: Scale {
                yScale: dockTrackListPopover.open ? 1 : 0.85
                origin.y: dockTrackListCard.height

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
                    id: dockTrackList

                    anchors.fill: parent
                    anchors.margins: Tokens.padding.small
                    spacing: 2
                    clip: true
                    model: root.tracks || []

                    SmoothWheelHandler {
                        flickable: dockTrackList
                    }

                    StyledScrollBar.vertical: StyledScrollBar {
                        flickable: dockTrackList
                    }

                    delegate: StyledRect {
                        id: dockTrackRow

                        required property int index
                        required property var modelData
                        readonly property bool isCurrent: index === root.currentIndex
                        readonly property string trackPath: String((modelData && modelData.path) || "")
                        readonly property string cleanLabel: dockTrackListPopover.resolveTrackTitle(modelData)

                        width: dockTrackList.width
                        height: Tokens.dp(40)
                        radius: Tokens.rounding.medium
                        color: isCurrent ? Colours.palette.m3secondaryContainer : "transparent"

                        StateLayer {
                            radius: parent.radius
                            color: dockTrackRow.isCurrent ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface
                            onClicked: {
                                root.loadTrackAt(dockTrackRow.index);
                                root.audioTrackListOpen = false;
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
                                    visible: dockTrackCover.status !== Image.Ready
                                    text: "music_note"
                                    fontStyle: Tokens.font.icon.small
                                    color: dockTrackRow.isCurrent ? Colours.palette.m3primary : Colours.palette.m3onSurfaceVariant
                                }

                                Image {
                                    id: dockTrackCover

                                    anchors.fill: parent
                                    asynchronous: true
                                    cache: false
                                    smooth: true
                                    fillMode: Image.PreserveAspectCrop
                                    sourceSize.width: 64
                                    sourceSize.height: 64
                                    source: dockTrackRow.trackPath.length > 0
                                        ? ("image://nest-thumb/" + encodeURIComponent(dockTrackRow.trackPath))
                                        : ""
                                }
                            }

                            StyledText {
                                Layout.fillWidth: true
                                text: dockTrackRow.cleanLabel
                                font: dockTrackRow.isCurrent ? Tokens.font.label.medium : Tokens.font.body.small
                                color: dockTrackRow.isCurrent ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface
                                elide: Text.ElideRight
                            }

                            StyledText {
                                text: (dockTrackRow.index + 1)
                                font: Tokens.font.mono.small
                                color: dockTrackRow.isCurrent ? Colours.palette.m3primary : Colours.palette.m3outline
                            }
                        }
                    }
                }
            }
        }
    }

    // Audio player upward settings popover
    UpwardPopoverFrame {
        anchorBtn: audioSettingsBtn
        open: root.audioPopoverOpen && root.musicRowVisible
        onDismissRequested: root.audioPopoverOpen = false
        onOpenChanged: if (open) root.hasOtherExplorer = AppController.hasOtherExplorerWindow(root.winCfg.windowInstanceId)

        StyledRect {
            Layout.fillWidth: true
            implicitHeight: Tokens.dp(34)
            radius: Tokens.rounding.medium
            color: root.loopMode > 0 ? Colours.ui.mediaToggleActiveBg : "transparent"

            StateLayer {
                radius: parent.radius
                onClicked: root.cycleLoopMode()
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Tokens.padding.small
                anchors.rightMargin: Tokens.padding.small
                spacing: Tokens.spacing.small

                MaterialIcon {
                    text: root.loopMode === 2 ? "repeat_one" : "repeat"
                    fontStyle: Tokens.font.icon.small
                    color: root.loopMode > 0 ? Colours.ui.mediaToggleActiveFg : Colours.palette.m3onSurfaceVariant
                }

                StyledText {
                    Layout.fillWidth: true
                    text: Tr.empty + Tr.tr("music_repeat")
                    font: Tokens.font.body.small
                    color: (root.loopMode > 0 && !Colours.caelestiaActive) ? Colours.ui.mediaToggleActiveFg : Colours.palette.m3onSurface
                }

                StyledText {
                    text: Tr.empty + (root.loopMode === 0 ? Tr.tr("music_repeat_off") : (root.loopMode === 1 ? Tr.tr("music_repeat_all") : Tr.tr("music_repeat_one")))
                    font: Tokens.font.label.small
                    color: root.loopMode > 0 ? Colours.ui.mediaToggleActiveFg : Colours.palette.m3onSurfaceVariant
                }
            }
        }

        StyledRect {
            Layout.fillWidth: true
            implicitHeight: Tokens.dp(34)
            radius: Tokens.rounding.medium
            color: root.shuffle ? Colours.ui.mediaToggleActiveBg : "transparent"
            opacity: (root.tracks && root.tracks.length > 1) ? 1.0 : 0.45

            StateLayer {
                disabled: !root.tracks || root.tracks.length <= 1
                radius: parent.radius
                onClicked: root.shuffle = !root.shuffle
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Tokens.padding.small
                anchors.rightMargin: Tokens.padding.small
                spacing: Tokens.spacing.small

                MaterialIcon {
                    text: "shuffle"
                    fontStyle: Tokens.font.icon.small
                    color: root.shuffle ? Colours.ui.mediaToggleActiveFg : Colours.palette.m3onSurfaceVariant
                }

                StyledText {
                    Layout.fillWidth: true
                    text: Tr.empty + Tr.tr("music_shuffle")
                    font: Tokens.font.body.small
                    color: (root.shuffle && !Colours.caelestiaActive) ? Colours.ui.mediaToggleActiveFg : Colours.palette.m3onSurface
                }

                MaterialIcon {
                    visible: root.shuffle
                    text: "check"
                    fontStyle: Tokens.font.icon.small
                    color: Colours.ui.mediaToggleActiveFg
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: Qt.alpha(Colours.palette.m3outlineVariant, 0.35)
        }

        // Single-row aligned volume slider + percentage
        Item {
            Layout.fillWidth: true
            implicitHeight: Tokens.dp(34)

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Tokens.padding.small
                anchors.rightMargin: Tokens.padding.small
                spacing: Tokens.spacing.small

                MaterialIcon {
                    Layout.alignment: Qt.AlignVCenter
                    text: root.musicVolume <= 0.01 ? "volume_off" : "volume_up"
                    fontStyle: Tokens.font.icon.small
                    fill: 1
                    color: Colours.palette.m3onSurfaceVariant

                    MouseArea {
                        anchors.fill: parent
                        anchors.margins: -Tokens.dp(4)
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.toggleMusicMute()
                    }
                }

                StyledSlider {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    implicitHeight: Tokens.dp(8)
                    value: root.musicVolume
                    wavy: false
                    onInteraction: v => AppController.mediaVolume = Colours.clamp(v, 0.0, 1.0)
                }

                StyledText {
                    Layout.preferredWidth: Tokens.dp(36)
                    Layout.alignment: Qt.AlignVCenter
                    horizontalAlignment: Text.AlignRight
                    text: Math.round(root.musicVolume * 100) + "%"
                    font: Tokens.font.label.small
                    color: Colours.palette.m3onSurfaceVariant
                }
            }
        }

        // Single-row aligned discrete speed slider + speed label
        Item {
            id: audioSpeedRow

            readonly property var speedStops: [0.5, 0.75, 1.0, 1.25, 1.5, 2.0]

            Layout.fillWidth: true
            implicitHeight: Tokens.dp(34)

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Tokens.padding.small
                anchors.rightMargin: Tokens.padding.small
                spacing: Tokens.spacing.small

                MaterialIcon {
                    Layout.alignment: Qt.AlignVCenter
                    text: "speed"
                    fontStyle: Tokens.font.icon.small
                    color: Colours.palette.m3onSurfaceVariant
                }

                StyledSlider {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    implicitHeight: Tokens.dp(8)
                    wavy: false
                    tickCount: audioSpeedRow.speedStops.length
                    value: root.nearestRateIndex(audioSpeedRow.speedStops, root.musicRate) / (audioSpeedRow.speedStops.length - 1)
                    onInteraction: v => {
                        const stops = audioSpeedRow.speedStops;
                        const idx = Math.max(0, Math.min(stops.length - 1, Math.round(v * (stops.length - 1))));
                        root.musicRate = stops[idx];
                    }
                }

                StyledText {
                    Layout.preferredWidth: Tokens.dp(36)
                    Layout.alignment: Qt.AlignVCenter
                    horizontalAlignment: Text.AlignRight
                    text: root.formatRateLabel(root.musicRate)
                    font: Tokens.font.label.small
                    color: Colours.palette.m3onSurfaceVariant
                }
            }
        }

        Rectangle {
            visible: !root.standaloneAudioMode && !root.winCfg.isPickerMode && AppController.windowMode !== "multi" && !root.viewerOnlyAudioTab
            Layout.fillWidth: true
            height: 1
            color: Qt.alpha(Colours.palette.m3outlineVariant, 0.35)
        }

        StyledRect {
            visible: !root.standaloneAudioMode && !root.winCfg.isPickerMode && AppController.windowMode !== "multi" && !root.viewerOnlyAudioTab
            Layout.fillWidth: true
            implicitHeight: Tokens.dp(34)
            radius: Tokens.rounding.medium
            color: AppController.audioPlayerView === "dock" ? Qt.alpha(Colours.palette.m3secondaryContainer, 0.72) : "transparent"

            StateLayer {
                radius: parent.radius
                onClicked: {
                    AppController.audioPlayerView = (AppController.audioPlayerView === "dock") ? "full" : "dock";
                    root.audioPopoverOpen = false;
                }
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Tokens.padding.small
                anchors.rightMargin: Tokens.padding.small
                spacing: Tokens.spacing.small

                MaterialIcon {
                    text: "dock_to_bottom"
                    fontStyle: Tokens.font.icon.small
                    color: AppController.audioPlayerView === "dock" ? Colours.palette.m3primary : Colours.palette.m3onSurfaceVariant
                }

                StyledText {
                    Layout.fillWidth: true
                    text: Tr.empty + Tr.tr("music_compact_player")
                    font: Tokens.font.body.small
                    color: Colours.palette.m3onSurface
                }

                MaterialIcon {
                    visible: AppController.audioPlayerView === "dock"
                    text: "check"
                    fontStyle: Tokens.font.icon.small
                    color: Colours.palette.m3primary
                }
            }
        }

        Rectangle {
            visible: !root.winCfg.isPickerMode && (root.standaloneAudioMode || (AppController.windowMode === "single" && !root.standaloneMode))
            Layout.fillWidth: true
            height: 1
            color: Qt.alpha(Colours.palette.m3outlineVariant, 0.35)
        }

        StyledRect {
            visible: !root.winCfg.isPickerMode && (root.standaloneAudioMode || (AppController.windowMode === "single" && !root.standaloneMode))
            Layout.fillWidth: true
            implicitHeight: Tokens.dp(34)
            radius: Tokens.rounding.medium
            color: "transparent"

            StateLayer {
                radius: parent.radius
                onClicked: {
                    root.audioPopoverOpen = false;
                    if (root.standaloneAudioMode || AppController.windowMode === "single")
                        root.toggleAudioStandaloneRequested();
                    else
                        root.detachAudioRequested();
                }
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Tokens.padding.small
                anchors.rightMargin: Tokens.padding.small
                spacing: Tokens.spacing.small

                MaterialIcon {
                    text: root.standaloneAudioMode
                        ? "folder"
                        : (AppController.windowMode === "single" ? "visibility_off" : "open_in_new")
                    fontStyle: Tokens.font.icon.small
                    fill: root.standaloneAudioMode ? 1 : 0
                    color: Colours.palette.m3onSurfaceVariant
                }

                StyledText {
                    Layout.fillWidth: true
                    text: Tr.empty + (root.standaloneAudioMode
                        ? Tr.tr("player_show_ui")
                        : (AppController.windowMode === "single" ? Tr.tr("player_hide_ui") : Tr.tr("player_detach_window")))
                    font: Tokens.font.body.small
                    color: Colours.palette.m3onSurface
                }
            }
        }
    }

    // Video player upward settings popover
    UpwardPopoverFrame {
        anchorBtn: videoSettingsBtn
        open: root.videoPopoverOpen && root.videoControlsVisible
        onDismissRequested: root.videoPopoverOpen = false
        onOpenChanged: if (open) root.hasOtherExplorer = AppController.hasOtherExplorerWindow(root.winCfg.windowInstanceId)

        // Single-row aligned volume slider + percentage
        Item {
            Layout.fillWidth: true
            implicitHeight: Tokens.dp(34)

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Tokens.padding.small
                anchors.rightMargin: Tokens.padding.small
                spacing: Tokens.spacing.small

                MaterialIcon {
                    Layout.alignment: Qt.AlignVCenter
                    text: (root.mediaViewer && (root.mediaViewer.muted || root.mediaViewer.videoVolume <= 0.01)) ? "volume_off" : "volume_up"
                    fontStyle: Tokens.font.icon.small
                    fill: 1
                    color: Colours.palette.m3onSurfaceVariant

                    MouseArea {
                        anchors.fill: parent
                        anchors.margins: -Tokens.dp(4)
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (!root.mediaViewer)
                                return;
                            if (root.mediaViewer.muted || root.mediaViewer.videoVolume <= 0.01) {
                                root.mediaViewer.muted = false;
                                if (AppController.mediaVolume <= 0.01)
                                    AppController.mediaVolume = 1.0;
                            } else {
                                root.mediaViewer.muted = true;
                            }
                        }
                    }
                }

                StyledSlider {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    implicitHeight: Tokens.dp(8)
                    value: root.mediaViewer ? (root.mediaViewer.muted ? 0.0 : root.mediaViewer.videoVolume) : 1.0
                    wavy: false
                    onInteraction: v => {
                        if (root.mediaViewer) {
                            AppController.mediaVolume = Colours.clamp(v, 0.0, 1.0);
                            root.mediaViewer.muted = v <= 0.01;
                        }
                    }
                }

                StyledText {
                    Layout.preferredWidth: Tokens.dp(36)
                    Layout.alignment: Qt.AlignVCenter
                    horizontalAlignment: Text.AlignRight
                    text: root.mediaViewer
                        ? ((root.mediaViewer.muted ? 0 : Math.round(root.mediaViewer.videoVolume * 100)) + "%")
                        : "100%"
                    font: Tokens.font.label.small
                    color: Colours.palette.m3onSurfaceVariant
                }
            }
        }

        // Single-row aligned discrete speed slider + speed label
        Item {
            id: videoSpeedRow

            readonly property var speedStops: [0.5, 0.75, 1.0, 1.25, 1.5, 2.0]

            Layout.fillWidth: true
            implicitHeight: Tokens.dp(34)

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Tokens.padding.small
                anchors.rightMargin: Tokens.padding.small
                spacing: Tokens.spacing.small

                MaterialIcon {
                    Layout.alignment: Qt.AlignVCenter
                    text: "speed"
                    fontStyle: Tokens.font.icon.small
                    color: Colours.palette.m3onSurfaceVariant
                }

                StyledSlider {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    implicitHeight: Tokens.dp(8)
                    wavy: false
                    tickCount: videoSpeedRow.speedStops.length
                    value: root.nearestRateIndex(videoSpeedRow.speedStops, root.mediaViewer ? root.mediaViewer.videoRate : 1.0)
                        / (videoSpeedRow.speedStops.length - 1)
                    onInteraction: v => {
                        if (root.mediaViewer) {
                            const stops = videoSpeedRow.speedStops;
                            const idx = Math.max(0, Math.min(stops.length - 1, Math.round(v * (stops.length - 1))));
                            root.mediaViewer.videoRate = stops[idx];
                        }
                    }
                }

                StyledText {
                    Layout.preferredWidth: Tokens.dp(36)
                    Layout.alignment: Qt.AlignVCenter
                    horizontalAlignment: Text.AlignRight
                    text: root.formatRateLabel(root.mediaViewer ? root.mediaViewer.videoRate : 1.0)
                    font: Tokens.font.label.small
                    color: Colours.palette.m3onSurfaceVariant
                }
            }
        }
    }

    component DockRevealSlot: Item {
        id: revealSlot

        property bool shown: false
        property bool frozen: false
        property bool _effectiveShown: shown
        property real gapBefore: 0
        property real gapAfter: 0
        property bool alignLeft: false
        property real progress: _effectiveShown ? 1.0 : 0.0
        property real _cachedW: 0
        default property alias innerData: innerWrap.data

        readonly property real _naturalW: innerWrap.childrenRect.width
        readonly property real _naturalH: innerWrap.childrenRect.height

        onShownChanged: {
            if (!frozen) {
                _effectiveShown = shown;
                if (shown && _naturalW > 0)
                    _cachedW = _naturalW;
            }
        }
        onFrozenChanged: {
            if (!frozen) {
                _effectiveShown = shown;
                if (shown && _naturalW > 0)
                    _cachedW = _naturalW;
            }
        }
        on_NaturalWChanged: {
            if (_effectiveShown || _cachedW <= 0)
                _cachedW = _naturalW;
        }
        Component.onCompleted: _cachedW = _naturalW

        clip: false
        visible: progress > 0.001
        enabled: shown && !frozen
        Layout.minimumWidth: 0
        Layout.preferredWidth: (_cachedW + gapBefore + gapAfter) * progress
        implicitWidth: Layout.preferredWidth
        implicitHeight: _naturalH

        Behavior on progress {
            enabled: Tokens.animationsEnabled
            NumberAnimation {
                duration: Math.round(220 * Tokens.anim.durations.scale)
                easing.type: Easing.OutCubic
            }
        }

        Item {
            id: innerWrap

            anchors.verticalCenter: parent.verticalCenter
            x: revealSlot.alignLeft ? revealSlot.gapBefore : (revealSlot.width - revealSlot.gapAfter - width)
            width: revealSlot._naturalW
            height: revealSlot._naturalH
            implicitWidth: revealSlot._naturalW
            implicitHeight: revealSlot._naturalH
            opacity: Math.max(0, Math.min(1, (revealSlot.progress - 0.12) / 0.88))

            transform: Scale {
                xScale: 0.86 + 0.14 * revealSlot.progress
                yScale: 0.86 + 0.14 * revealSlot.progress
                origin.x: innerWrap.width * 0.5
                origin.y: innerWrap.height * 0.5
            }
        }
    }
}
