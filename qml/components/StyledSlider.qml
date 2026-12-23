pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates
import Nest.Core

Slider {
    id: root

    property bool wavy: false
    property bool animateWave: false
    property real waveFrequency: 6
    property real waveLength: 36 * Tokens.uiScale
    property int waveDuration: 1800
    property int radius: Tokens.rounding.medium
    property bool interactionOnMove: true
    readonly property bool dragging: mouse.pressed && mouse.didDrag

    property color fgColour: enabled ? Colours.palette.m3primary : Qt.alpha(Colours.palette.m3onSurface, 0.38)
    property color bgColour: enabled ? Colours.palette.m3secondaryContainer : Qt.alpha(Colours.palette.m3onSurface, 0.14)

    property int tickCount: 0
    property bool smoothSeek: false
    property bool internalSeekAnim: true
    property bool releasedFromDrag: false
    property real pos: visualPosition
    readonly property real maxTrackW: Math.max(0, width - sliderHandle.implicitWidth - sliderHandle.anchors.leftMargin)
    property real filledWidth: Math.max(0, Math.min(maxTrackW, maxTrackW * Colours.clamp(pos, 0, 1)))

    signal interaction(real v)

    function snapNorm(raw: real): real {
        const clamped = Colours.clamp(raw, 0, 1);
        if (tickCount >= 2)
            return Math.round(clamped * (tickCount - 1)) / (tickCount - 1);
        return clamped;
    }

    function posFromMouseX(mx: real): real {
        const handleCenterStart = sliderHandle.anchors.leftMargin + sliderHandle.implicitWidth * 0.5;
        return snapNorm((mx - handleCenterStart) / Math.max(1, root.maxTrackW));
    }

    implicitWidth: 200
    implicitHeight: 12

    Timer {
        id: smoothSeekReset

        interval: 260
        repeat: false
        onTriggered: root.smoothSeek = false
    }

    contentItem: Item {
        anchors.fill: parent

        StyledRect {
            id: remaining

            anchors.left: sliderHandle.right
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: Tokens.spacing.extraSmall

            implicitHeight: parent.height * (parent.height <= 12 ? opacity : Math.min(opacity * 2, 1))
            opacity: Math.max(0, Math.min(width, 12) / 12)

            radius: root.radius
            topLeftRadius: Tokens.rounding.extraSmall / 2
            bottomLeftRadius: Tokens.rounding.extraSmall / 2
            color: root.bgColour
        }

        StyledRect {
            visible: root.tickCount < 2
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.rightMargin: 4 * remaining.opacity

            implicitWidth: implicitHeight
            implicitHeight: 4 * remaining.opacity
            opacity: remaining.opacity

            radius: Tokens.rounding.full
            color: root.fgColour
        }

        StyledRect {
            id: sliderHandle

            anchors.left: filled.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: Tokens.spacing.extraSmall

            implicitWidth: 4
            implicitHeight: {
                const t = Colours.clamp((parent.height - 12) / 16, 0, 1);
                const lerp = (a, b) => a + (b - a) * t;
                return Math.round(parent.height * (mouse.pressed ? lerp(3.2, 1.5) : lerp(2.75, 1.2)));
            }

            radius: Tokens.rounding.full
            color: root.fgColour

            Behavior on implicitHeight {
                Anim {
                    type: Anim.FastSpatial
                }
            }
        }

        Loader {
            id: filled

            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter

            sourceComponent: root.wavy ? waveComp : lineComp
        }

        Component {
            id: lineComp

            StyledRect {
                implicitWidth: Math.max(0, root.filledWidth)
                implicitHeight: root.height

                radius: root.radius
                topRightRadius: Tokens.rounding.extraSmall / 2
                bottomRightRadius: Tokens.rounding.extraSmall / 2
                color: root.fgColour
            }
        }

        Component {
            id: waveComp

            Item {
                implicitWidth: Math.max(0, root.filledWidth)
                implicitHeight: wavyLine.implicitHeight

                WavyLine {
                    id: wavyLine

                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    visible: root.filledWidth > 1
                    lineWidth: Math.max(3, Math.round(root.height * 0.65))
                    amplitudeMultiplier: 0.52
                    frequency: Math.max(1, Math.round(root.waveFrequency))
                    waveLength: root.waveLength
                    startX: x
                    fullLength: Math.max(1, root.maxTrackW)
                    color: root.fgColour
                    value: Math.max(0, Math.min(1, root.filledWidth / Math.max(1, root.maxTrackW)))

                    width: Math.max(1, root.maxTrackW)
                    height: Math.ceil(lineWidth * amplitudeMultiplier * 2 + lineWidth + 4)
                    implicitHeight: height

                    Anim on waveProgress {
                        running: root.wavy && root.visible
                        paused: running && !root.animateWave
                        from: 0
                        to: 1
                        duration: root.waveDuration
                        easing.type: Easing.Linear
                        loops: Animation.Infinite
                    }

                    Behavior on color {
                        CAnim {}
                    }
                }
            }
        }

        Repeater {
            model: root.tickCount >= 2 ? root.tickCount : 0

            StyledRect {
                required property int index

                readonly property real normT: root.tickCount > 1 ? (index / (root.tickCount - 1)) : 0
                readonly property real centerX: normT * root.maxTrackW + sliderHandle.anchors.leftMargin + sliderHandle.implicitWidth * 0.5
                readonly property bool isFilled: centerX < sliderHandle.x

                x: Colours.clamp(centerX - width * 0.5, 3, Math.max(3, root.width - width - 3))
                anchors.verticalCenter: parent.verticalCenter
                width: 4
                height: 4
                radius: Tokens.rounding.full
                visible: Math.abs(centerX - (sliderHandle.x + sliderHandle.width * 0.5)) > 5
                color: isFilled
                    ? (root.enabled ? Colours.palette.m3onPrimary : Colours.palette.m3surface)
                    : root.fgColour
            }
        }
    }

    Binding {
        id: posBinding

        target: root
        property: "pos"
        value: mouse.dragPos
        when: mouse.pressed && mouse.didDrag
    }

    MouseArea {
        id: mouse

        property real dragPos: 0
        property real pressedX: 0
        property bool didDrag: false
        property bool pointerDown: false

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter

        preventStealing: true
        cursorShape: root.enabled ? Qt.PointingHandCursor : undefined
        implicitHeight: Math.max(24, sliderHandle.implicitHeight)

        onPressed: e => {
            pressedX = e.x;
            didDrag = false;
            pointerDown = true;
            root.smoothSeek = false;
            smoothSeekReset.stop();
            dragPos = root.posFromMouseX(e.x);
            if (root.interactionOnMove)
                root.interaction(dragPos);
        }
        onPositionChanged: e => {
            if (!pressed)
                return;
            if (!didDrag && Math.abs(e.x - pressedX) > 4)
                didDrag = true;
            dragPos = root.posFromMouseX(e.x);
            if (didDrag && root.interactionOnMove)
                root.interaction(dragPos);
        }
        onReleased: e => {
            dragPos = root.posFromMouseX(e.x);
            if (!didDrag) {
                root.smoothSeek = true;
                smoothSeekReset.restart();
            }
            pointerDown = false;
            root.releasedFromDrag = didDrag;
            root.interaction(dragPos);
            didDrag = false;
        }
        onCanceled: {
            pointerDown = false;
            didDrag = false;
            root.smoothSeek = false;
            smoothSeekReset.stop();
        }
    }

    Behavior on filledWidth {
        id: widthBehavior

        enabled: root.internalSeekAnim && root.smoothSeek && !mouse.pointerDown

        Anim {
            type: Anim.FastEffects
        }
    }
}
