pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Effects
import QtQuick.Window
import M3Shapes
import Nest.Core
import Nest.Components

Item {
    id: root

    required property var dock
    property real topLeftReserve: 0
    property real topRightReserve: 0
    property real topHeaderTopMargin: Tokens.padding.medium
    property bool showBackButton: false
    property bool closeTabMode: false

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
    readonly property real headerLeftMargin: root.topLeftReserve > 0
        ? Math.max(Tokens.padding.medium, root.topLeftReserve - Tokens.padding.medium + Tokens.padding.small)
        : Tokens.padding.medium
    readonly property real headerRightMargin: root.topRightReserve > 0
        ? Math.max(Tokens.padding.medium, root.topRightReserve - Tokens.padding.medium + Tokens.padding.small)
        : Tokens.padding.medium
    readonly property real counterBarHeight: Tokens.dp(36)

    onTrackPathChanged: {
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
            inactiveColour: Colours.ui.mediaCounterBg
            inactiveOnColour: Colours.ui.mediaCounterFg
            isRound: true
            font: Tokens.font.label.medium
            horizontalPadding: Tokens.padding.medium
            verticalPadding: Tokens.padding.extraSmall
            stateLayer.enabled: true
            text: root.dock ? ((root.dock.currentIndex + 1) + " / " + root.dock.tracks.length) : ""
            onClicked: audioJumpPopover.expanded = !audioJumpPopover.expanded

            MouseArea {
                id: audioJumpPopover

                property bool expanded: false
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
                    target: root.dock

                    function onTracksChanged(): void {
                        audioJumpPopover.titleCache = ({});
                    }
                }

                parent: counterPill.Window.window ? counterPill.Window.window.contentItem : root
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
                            if (root.dock && root.dock.currentIndex >= 0 && root.dock.currentIndex < audioJumpList.count)
                                audioJumpList.positionViewAtIndex(root.dock.currentIndex, ListView.Center);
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
                        const _t = audioJumpPopover.anchorTick;
                        if (!audioJumpPopover.parent)
                            return 0;
                        const raw = counterPill.mapToItem(audioJumpPopover.parent, counterPill.width - width, 0).x;
                        return Math.round(Math.max(Tokens.padding.small, Math.min(raw, audioJumpPopover.parent.width - width - Tokens.padding.small)));
                    }
                    y: {
                        const _t = audioJumpPopover.anchorTick;
                        if (!audioJumpPopover.parent)
                            return 0;
                        const raw = counterPill.mapToItem(audioJumpPopover.parent, 0, counterPill.height).y + Tokens.spacing.small;
                        return Math.round(Math.max(Tokens.padding.small, Math.min(raw, audioJumpPopover.parent.height - height - Tokens.padding.small)));
                    }
                    radius: Tokens.rounding.large
                    level: 3
                    implicitWidth: Math.round(Tokens.dp(276))
                    implicitHeight: Math.round(Math.min(Tokens.dp(320), audioJumpList.contentHeight) + Tokens.padding.small * 2)

                    transform: Scale {
                        yScale: audioJumpPopover.expanded ? 1 : 0.85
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
                            id: audioJumpList

                            anchors.fill: parent
                            anchors.margins: Tokens.padding.small
                            spacing: 2
                            clip: true
                            model: root.dock ? root.dock.tracks : []

                            SmoothWheelHandler {
                                flickable: audioJumpList
                            }

                            StyledScrollBar.vertical: StyledScrollBar {
                                flickable: audioJumpList
                            }

                            delegate: StyledRect {
                                id: audioJumpRow

                                required property int index
                                required property var modelData
                                readonly property bool isCurrent: root.dock && index === root.dock.currentIndex
                                readonly property string trackPath: String((modelData && modelData.path) || "")
                                readonly property string cleanLabel: audioJumpPopover.resolveTrackTitle(modelData)

                                width: audioJumpList.width
                                height: Tokens.dp(40)
                                radius: Tokens.rounding.medium
                                color: isCurrent ? Colours.palette.m3secondaryContainer : "transparent"

                                StateLayer {
                                    radius: parent.radius
                                    color: audioJumpRow.isCurrent ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface
                                    onClicked: {
                                        if (root.dock)
                                            root.dock.loadTrackAt(audioJumpRow.index);
                                        audioJumpPopover.expanded = false;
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
                                            visible: audioJumpCover.status !== Image.Ready
                                            text: "music_note"
                                            fontStyle: Tokens.font.icon.small
                                            color: audioJumpRow.isCurrent ? Colours.palette.m3primary : Colours.palette.m3onSurfaceVariant
                                        }

                                        Image {
                                            id: audioJumpCover

                                            anchors.fill: parent
                                            asynchronous: true
                                            cache: false
                                            smooth: true
                                            fillMode: Image.PreserveAspectCrop
                                            sourceSize.width: 64
                                            sourceSize.height: 64
                                            source: audioJumpRow.trackPath.length > 0
                                                ? ("image://nest-thumb/" + encodeURIComponent(audioJumpRow.trackPath))
                                                : ""
                                        }
                                    }

                                    StyledText {
                                        Layout.fillWidth: true
                                        text: audioJumpRow.cleanLabel
                                        font: audioJumpRow.isCurrent ? Tokens.font.label.medium : Tokens.font.body.small
                                        color: audioJumpRow.isCurrent ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface
                                        elide: Text.ElideRight
                                    }

                                    StyledText {
                                        text: (audioJumpRow.index + 1)
                                        font: Tokens.font.mono.small
                                        color: audioJumpRow.isCurrent ? Colours.palette.m3primary : Colours.palette.m3outline
                                    }
                                }
                            }
                        }
                    }
                }
            }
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
            anchors.leftMargin: root.headerLeftMargin
            anchors.rightMargin: root.headerRightMargin + (counterPill.visible ? (counterPill.implicitWidth + Tokens.spacing.small) : 0)
            anchors.topMargin: root.topHeaderTopMargin
            implicitHeight: Math.max(root.counterBarHeight, topHeaderRow.implicitHeight)
            height: implicitHeight

            MouseArea {
                anchors.fill: parent
                z: -1
                visible: root.isStandalone && !AppController.nativeTilingWm
                enabled: root.isStandalone && !AppController.nativeTilingWm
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
                    icon: root.closeTabMode ? "close" : "arrow_back"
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

                RadialEqualizerItem {
                    id: barsEq

                    anchors.fill: parent
                    spectrum: root.dock ? root.dock.audioSpectrum : null
                    shapeSource: cookieShape
                    shapeRotation: root.cookieRot
                    coverSize: root.coverSize
                    barSpacing: Tokens.spacing.medium * root.scaleFactor
                    strokeWidth: Math.max(2.0, (360.0 / root.barCount - Tokens.spacing.small / 4.0) * root.scaleFactor)
                    color: Colours.ui.audioSpectrumColor
                    roundedCaps: Tokens.rounding.scale !== 0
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
                        cache: false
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
