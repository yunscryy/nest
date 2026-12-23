pragma ComponentBehavior: Bound

import QtQuick
import QtMultimedia
import Nest.Components

Item {
    id: stageRoot

    anchors.fill: parent

    property url source: ""
    property real playbackRate: 1.0
    property real volume: 1.0
    property bool pendingAutoPlay: true
    property int pendingSeekMs: -1
    property string pendingHandoffFrom: ""
    property bool open: false
    property bool panningNow: false
    property real panX: 0
    property real panY: 0
    property real videoWidth: 0
    property real videoHeight: 0

    property bool frameReady: false
    readonly property bool isPlaying: player.playbackState === MediaPlayer.PlayingState
    readonly property bool isStopped: player.playbackState === MediaPlayer.StoppedState
    readonly property bool isEndOfMedia: player.mediaStatus === MediaPlayer.EndOfMedia
    readonly property int duration: player.duration
    readonly property int position: player.position
    readonly property bool seekable: player.seekable
    readonly property real sourceWidth: videoOut.sourceRect.width
    readonly property real sourceHeight: videoOut.sourceRect.height

    signal pendingSeekConsumed()
    signal handoffCompleted(string fromId)
    signal loadedOrBuffered()
    signal mprisUpdateRequested()
    signal positionUpdated(int posMs)
    signal mediaLoadError()

    function play(): void {
        player.play();
    }

    function pause(): void {
        player.pause();
    }

    function stop(): void {
        player.stop();
    }

    function seekTo(ms: int): void {
        player.position = ms;
    }

    function clearSurface(): void {
        if (typeof videoOut.clearOutput === "function")
            videoOut.clearOutput();
        stageRoot.frameReady = false;
    }

    function applyPendingVideoRestore(): void {
        if (stageRoot.pendingSeekMs > 0 && player.seekable) {
            player.position = Math.min(Math.max(0, player.duration), stageRoot.pendingSeekMs);
            stageRoot.pendingSeekMs = -1;
            stageRoot.pendingSeekConsumed();
            if (!stageRoot.pendingAutoPlay)
                player.pause();
        } else if (!stageRoot.pendingAutoPlay && player.playbackState === MediaPlayer.PlayingState) {
            player.pause();
        } else if (stageRoot.pendingAutoPlay && player.playbackState === MediaPlayer.StoppedState
                   && (player.mediaStatus === MediaPlayer.LoadedMedia || player.mediaStatus === MediaPlayer.BufferedMedia)) {
            player.play();
        }
        if (stageRoot.pendingHandoffFrom.length > 0 && (stageRoot.pendingSeekMs <= 0 || !player.seekable)) {
            const fromId = stageRoot.pendingHandoffFrom;
            stageRoot.pendingHandoffFrom = "";
            stageRoot.handoffCompleted(fromId);
        }
    }

    MediaPlayer {
        id: player

        source: stageRoot.source
        playbackRate: stageRoot.playbackRate
        audioOutput: AudioOutput {
            volume: stageRoot.volume
        }
        videoOutput: videoOut

        Component.onCompleted: {
            if (stageRoot.pendingAutoPlay && stageRoot.open && String(source).length > 0)
                play();
        }

        Component.onDestruction: {
            stop();
            source = "";
        }

        onMediaStatusChanged: {
            if (mediaStatus === MediaPlayer.LoadedMedia || mediaStatus === MediaPlayer.BufferedMedia
                    || mediaStatus === MediaPlayer.EndOfMedia) {
                if (mediaStatus === MediaPlayer.LoadedMedia || mediaStatus === MediaPlayer.BufferedMedia) {
                    stageRoot.loadedOrBuffered();
                    if (mediaStatus === MediaPlayer.BufferedMedia && stageRoot.open && String(stageRoot.source).length > 0)
                        stageRoot.frameReady = true;
                }
                stageRoot.applyPendingVideoRestore();
                stageRoot.mprisUpdateRequested();
            }
        }

        onSeekableChanged: {
            if (seekable && (mediaStatus === MediaPlayer.LoadedMedia || mediaStatus === MediaPlayer.BufferedMedia))
                stageRoot.applyPendingVideoRestore();
        }

        onPositionChanged: pos => {
            if (stageRoot.open)
                stageRoot.positionUpdated(Math.max(0, pos));
        }

        onErrorOccurred: (error, errorString) => {
            if (error !== MediaPlayer.NoError)
                stageRoot.mediaLoadError();
        }
    }

    VideoOutput {
        id: videoOut

        anchors.centerIn: parent
        anchors.horizontalCenterOffset: stageRoot.panX
        anchors.verticalCenterOffset: stageRoot.panY
        width: stageRoot.videoWidth
        height: stageRoot.videoHeight
        visible: stageRoot.frameReady
        fillMode: VideoOutput.PreserveAspectFit
        endOfStreamPolicy: VideoOutput.KeepLastFrame

        Connections {
            target: videoOut.videoSink

            function onVideoFrameChanged(): void {
                if (stageRoot.open && String(stageRoot.source).length > 0
                        && videoOut.sourceRect.width > 0 && videoOut.sourceRect.height > 0) {
                    stageRoot.frameReady = true;
                }
            }
        }

        Behavior on anchors.horizontalCenterOffset {
            enabled: !stageRoot.panningNow
            Anim { type: Anim.FastEffects }
        }
        Behavior on anchors.verticalCenterOffset {
            enabled: !stageRoot.panningNow
            Anim { type: Anim.FastEffects }
        }
    }
}
