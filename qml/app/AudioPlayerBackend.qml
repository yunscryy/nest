pragma ComponentBehavior: Bound

import QtQuick
import QtMultimedia

Item {
    id: backend

    visible: false
    width: 0
    height: 0

    property url source: ""
    property real playbackRate: 1.0
    property real volume: 1.0
    property var audioBufferOutput: null
    property var spectrumObj: null
    property bool pendingAutoPlay: true
    property int pendingSeekMs: -1
    property string pendingHandoffFrom: ""
    property bool activeTrackOpen: false

    readonly property bool isPlaying: player.playbackState === MediaPlayer.PlayingState
    readonly property bool isStopped: player.playbackState === MediaPlayer.StoppedState
    readonly property bool isEndOfMedia: player.mediaStatus === MediaPlayer.EndOfMedia
    readonly property bool isLoadedOrBuffered: player.mediaStatus === MediaPlayer.LoadedMedia || player.mediaStatus === MediaPlayer.BufferedMedia
    readonly property int duration: player.duration
    readonly property int position: player.position
    readonly property bool seekable: player.seekable

    signal seekApplied(int targetMs)
    signal handoffCompleted(string fromId)
    signal loadedReady()
    signal trackEnded()
    signal playbackStateUpdated(bool playing, int posMs)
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

    function detachAudioOutput(): void {
        if (backend.spectrumObj)
            backend.spectrumObj.releaseOutput();
    }

    function seekTo(ms: int): void {
        player.position = ms;
    }

    function applyPendingAudioRestore(): void {
        if (backend.pendingSeekMs > 0 && player.seekable) {
            const target = player.duration > 0
                ? Math.min(player.duration, backend.pendingSeekMs)
                : backend.pendingSeekMs;
            player.position = target;
            backend.pendingSeekMs = -1;
            backend.seekApplied(target);
        } else if (backend.pendingSeekMs === 0) {
            backend.pendingSeekMs = -1;
        }
        if (!backend.pendingAutoPlay && player.playbackState === MediaPlayer.PlayingState) {
            player.pause();
            backend.pendingAutoPlay = true;
        } else if (backend.pendingAutoPlay && player.playbackState === MediaPlayer.StoppedState
                   && (player.mediaStatus === MediaPlayer.LoadedMedia || player.mediaStatus === MediaPlayer.BufferedMedia)) {
            player.play();
        }
        if (backend.pendingHandoffFrom.length > 0 && (backend.pendingSeekMs < 0 || !player.seekable)) {
            const fromId = backend.pendingHandoffFrom;
            backend.pendingHandoffFrom = "";
            backend.handoffCompleted(fromId);
        }
    }

    MediaPlayer {
        id: player

        source: backend.source
        playbackRate: backend.playbackRate
        audioBufferOutput: backend.audioBufferOutput
        audioOutput: AudioOutput {
            volume: backend.volume
        }

        Component.onCompleted: {
            if (backend.pendingAutoPlay && backend.activeTrackOpen && String(source).length > 0)
                play();
        }

        Component.onDestruction: {
            stop();
            source = "";
            if (backend.spectrumObj)
                backend.spectrumObj.releaseOutput();
        }

        onMediaStatusChanged: {
            if (mediaStatus === MediaPlayer.LoadedMedia || mediaStatus === MediaPlayer.BufferedMedia) {
                backend.applyPendingAudioRestore();
                backend.loadedReady();
            } else if (mediaStatus === MediaPlayer.EndOfMedia && backend.activeTrackOpen) {
                backend.trackEnded();
            }
        }

        onSeekableChanged: {
            if (seekable && (mediaStatus === MediaPlayer.LoadedMedia || mediaStatus === MediaPlayer.BufferedMedia))
                backend.applyPendingAudioRestore();
        }

        onPlaybackStateChanged: {
            backend.playbackStateUpdated(playbackState === MediaPlayer.PlayingState, Math.max(0, position));
        }

        onPositionChanged: pos => {
            backend.positionUpdated(pos);
        }

        onErrorOccurred: (error, errorString) => {
            if (error !== MediaPlayer.NoError && backend.activeTrackOpen)
                backend.mediaLoadError();
        }
    }
}
