pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Effects
import M3Shapes
import Nest.Core
import Nest.Components

Item {
    id: root

    required property var dock
    property real topRightReserve: 0
    property real topHeaderTopMargin: Tokens.padding.medium
    property bool showBackButton: false

    signal closeRequested()

    property real cookieRot: 0
    property string _lastAnimPath: ""
    readonly property string trackPath: root.dock ? root.dock.currentPath : ""
    readonly property int barCount: 45
    readonly property real visSize: Math.round(Colours.clamp(Math.min(stage.width * 0.84, stage.height * 0.86), Tokens.dp(200), Tokens.dp(520)))
    readonly property real coverSize: Math.round(visSize * 0.62)
    readonly property real scaleFactor: visSize / Tokens.dp(240)
    readonly property bool hasCover: coverImg.status === Image.Ready
    readonly property bool isStandalone: !root.showBackButton
    readonly property real headerRightMargin: isStandalone
        ? Math.max(Tokens.padding.medium, root.topRightReserve - Tokens.padding.medium + Tokens.spacing.small)
        : Tokens.padding.medium
    readonly property real counterBarHeight: Tokens.dp(36)

    onTrackPathChanged: {
        barsCanvas.requestPaint();
        if (!trackPath) {
            _lastAnimPath = "";
            return;
        }
        if (Tokens.animationsEnabled && _lastAnimPath.length > 0 && _lastAnimPath !== trackPath) {
            const dir = root.dock ? root.dock.lastTrackStepDir : 1;
            trackSwitchAnim.stop();
            trackSlide.x = (dir !== 0 ? dir : 1) * Tokens.dp(44);
            trackStageWrap.opacity = 0;
            trackSwitchAnim.start();
        }
        _lastAnimPath = trackPath;
    }

    ParallelAnimation {
        id: trackSwitchAnim

        Anim {
            target: trackSlide
            property: "x"
            to: 0
            type: Anim.FastSpatial
        }

        Anim {
            target: trackStageWrap
            property: "opacity"
            to: 1
            type: Anim.DefaultEffects
        }
    }

    FrameAnimation {
        running: root.visible && root.dock !== null && root.dock.musicPlaying
        onTriggered: {
            root.cookieRot = (root.cookieRot - frameTime * (360.0 / 23.5) + 360.0) % 360.0;
        }
    }

    Connections {
        target: root.dock ? root.dock.audioSpectrum : null
        function onValuesChanged(): void {
            barsCanvas.requestPaint();
        }
    }

    Connections {
        target: Colours.palette
        function onColorsChanged(): void {
            barsCanvas.requestPaint();
        }
    }

    onCookieRotChanged: barsCanvas.requestPaint()
    onVisSizeChanged: barsCanvas.requestPaint()
    onVisibleChanged: if (visible) barsCanvas.requestPaint()

    // Right-click anywhere in standalone audio window opens context menu
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.RightButton
        onClicked: mouse => {
            if (root.dock) {
                const pt = mapToItem(null, mouse.x, mouse.y);
                root.dock.musicContextRequested(pt.x, pt.y);
            }
        }
    }

    // Top-right playlist counter positioned identically to MediaViewer's top header counter
    Item {
        id: counterHost

        anchors.right: parent.right
        anchors.rightMargin: root.headerRightMargin
        anchors.top: parent.top
        anchors.topMargin: root.topHeaderTopMargin
        height: root.counterBarHeight
        width: counterPill.visible ? counterPill.implicitWidth : 0
        z: 5

        TextButton {
            id: counterPill

            anchors.verticalCenter: parent.verticalCenter
            anchors.right: parent.right
            visible: root.dock !== null && root.dock.tracks && root.dock.tracks.length > 1
            type: TextButton.Tonal
            isRound: true
            font: Tokens.font.label.medium
            horizontalPadding: Tokens.padding.medium
            verticalPadding: Tokens.padding.extraSmall
            stateLayer.enabled: false
            text: root.dock ? ((root.dock.currentIndex + 1) + " / " + root.dock.tracks.length) : ""
        }
    }

    Item {
        id: trackStageWrap

        anchors.fill: parent

        transform: Translate {
            id: trackSlide
            x: 0
        }

        // Top-left header matching MediaViewer header hierarchy: back button + Title on top, Artist directly below
        Item {
            id: topHeader

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: Tokens.padding.medium
            anchors.rightMargin: root.headerRightMargin + (counterPill.visible ? (counterPill.implicitWidth + Tokens.spacing.small) : 0)
            anchors.topMargin: root.topHeaderTopMargin
            implicitHeight: Math.max(root.counterBarHeight, topHeaderRow.implicitHeight)
            height: implicitHeight

            RowLayout {
                id: topHeaderRow

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                spacing: Tokens.spacing.small

                IconButton {
                    visible: root.showBackButton
                    Layout.alignment: Qt.AlignTop
                    implicitWidth: Tokens.dp(36)
                    implicitHeight: Tokens.dp(36)
                    padding: 0
                    font: Tokens.font.icon.size(20 * Tokens.uiScale).build()
                    icon: "arrow_back"
                    type: IconButton.Text
                    isRound: true
                    onClicked: root.closeRequested()
                }

                ColumnLayout {
                    id: metaHeaderCol

                    Layout.fillWidth: true
                    Layout.topMargin: Tokens.dp(4)
                    spacing: 2

                    StyledText {
                        Layout.fillWidth: true
                        text: root.dock ? root.dock.trackTitle : ""
                        font: Tokens.font.title.medium
                        color: Colours.palette.m3onSurface
                        elide: Text.ElideRight
                    }

                    StyledText {
                        Layout.fillWidth: true
                        text: (root.dock && root.dock.trackArtist.length > 0)
                            ? root.dock.trackArtist
                            : (Tr.empty + Tr.tr("music_unknown_artist"))
                        font: Tokens.font.body.small
                        color: Colours.palette.m3onSurfaceVariant
                        elide: Text.ElideRight
                    }
                }
            }
        }

        // Centered equalizer + Cookie9Sided cover art stage
        Item {
            id: stage

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: topHeader.bottom
            anchors.bottom: parent.bottom
            anchors.topMargin: Tokens.padding.medium
            anchors.leftMargin: Tokens.padding.medium
            anchors.rightMargin: Tokens.padding.medium
            anchors.bottomMargin: Tokens.padding.medium

            Item {
                id: visBox

                anchors.centerIn: parent
                width: root.visSize
                height: root.visSize

                Canvas {
                    id: barsCanvas

                    anchors.fill: parent
                    antialiasing: true

                    onPaint: {
                        const ctx = getContext("2d");
                        ctx.clearRect(0, 0, width, height);

                        const cx = width * 0.5;
                        const cy = height * 0.5;
                        const bars = root.barCount;
                        const vals = (root.dock && root.dock.audioSpectrum) ? root.dock.audioSpectrum.values : [];
                        const barSpacing = Tokens.spacing.medium * root.scaleFactor;
                        const strokeW = Math.max(2.0, (360.0 / bars - Tokens.spacing.small / 4.0) * root.scaleFactor);
                        const maxMag = Math.max(8.0, (width - root.coverSize) * 0.5 - barSpacing);

                        ctx.strokeStyle = String(Colours.palette.m3primary);
                        ctx.lineWidth = strokeW;
                        ctx.lineCap = Tokens.rounding.scale === 0 ? "butt" : "round";

                        for (let i = 0; i < bars; ++i) {
                            const rawV = (vals && i < vals.length) ? Number(vals[i]) : 0.01;
                            const v = Math.max(0.01, Math.min(1.0, rawV));
                            const angle = i * 2.0 * Math.PI / bars;
                            const sDist = cookieShape.distanceAtAngle(i * 360.0 / bars + 90.0);
                            const startR = sDist + barSpacing + strokeW * 0.5;
                            const endR = startR + v * maxMag;
                            const c = Math.cos(angle);
                            const s = Math.sin(angle);

                            ctx.beginPath();
                            ctx.moveTo(cx + startR * c, cy + startR * s);
                            ctx.lineTo(cx + endR * c, cy + endR * s);
                            ctx.stroke();
                        }
                    }
                }

                // CoverArt clipped to M3Shapes.MaterialShape Cookie9Sided
                Item {
                    id: coverHolder

                    anchors.centerIn: parent
                    width: root.coverSize
                    height: root.coverSize

                    layer.enabled: true
                    layer.effect: MultiEffect {
                        shadowEnabled: true
                        blurMax: 1
                        shadowColor: Colours.palette.m3outline
                        shadowOpacity: 0.3
                    }

                    Item {
                        id: shapeWrapper

                        anchors.fill: parent
                        layer.enabled: true

                        MaterialShape {
                            id: cookieShape

                            anchors.centerIn: parent
                            width: root.coverSize
                            height: root.coverSize
                            implicitSize: root.coverSize
                            shape: MaterialShape.Cookie9Sided
                            color: Colours.palette.m3surfaceContainerHighest
                            rotation: root.cookieRot
                        }
                    }

                    MaterialIcon {
                        anchors.centerIn: parent
                        visible: !root.hasCover
                        grade: 200
                        text: "art_track"
                        color: Colours.palette.m3onSurfaceVariant
                        fontStyle: Tokens.font.icon.size(Math.max(16, Math.round(root.coverSize * 0.35))).build()
                    }

                    Image {
                        id: coverImg

                        anchors.fill: parent
                        visible: root.hasCover
                        asynchronous: true
                        cache: true
                        smooth: true
                        fillMode: Image.PreserveAspectCrop
                        sourceSize.width: 512
                        sourceSize.height: 512
                        source: (root.dock && root.dock.musicOpen && root.dock.currentPath.length > 0)
                            ? ("image://nest-thumb/" + encodeURIComponent(root.dock.currentPath)) : ""

                        layer.enabled: true
                        layer.effect: Mask {
                            maskSource: shapeWrapper
                        }
                    }
                }
            }
        }
    }
}
