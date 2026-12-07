pragma ComponentBehavior: Bound

import QtQuick
import Nest.Core

StyledFlickable {
    id: root

    property real fadePixels: 24
    readonly property real fadeAmount: width > 0 ? Math.min(0.22, fadePixels / width) : 0.1

    readonly property real minX: originX - leftMargin
    readonly property real maxX: Math.max(minX, originX + contentWidth + rightMargin - width)
    readonly property real leftFadeOpacity: maxX > minX + 1
        ? (1.0 - Math.min(1.0, Math.max(0.0, (contentX - minX) / fadePixels)))
        : 1.0
    readonly property real rightFadeOpacity: maxX > minX + 1
        ? (1.0 - Math.min(1.0, Math.max(0.0, (maxX - contentX) / fadePixels)))
        : 1.0

    property real wheelStepPx: 140
    property real wheelTargetX: 0
    property bool wheelSmoothing: false
    property bool _writingContentX: false

    function clampX(xVal: real): real {
        return Math.max(minX, Math.min(maxX, xVal));
    }

    flickableDirection: Flickable.HorizontalFlick
    clip: true

    onDraggingChanged: {
        if (dragging)
            wheelSmoothing = false;
    }
    onContentXChanged: {
        if (wheelSmoothing && !_writingContentX)
            wheelSmoothing = false;
    }
    onContentWidthChanged: {
        if (wheelSmoothing)
            wheelTargetX = clampX(wheelTargetX);
    }

    FrameAnimation {
        running: root.wheelSmoothing
        onTriggered: {
            const targetClamped = root.clampX(root.wheelTargetX);
            const diff = targetClamped - root.contentX;
            root._writingContentX = true;
            try {
                if (Math.abs(diff) < 0.75) {
                    root.contentX = targetClamped;
                    root.wheelSmoothing = false;
                } else {
                    const dt = Math.min(0.05, Math.max(0.001, frameTime));
                    const alpha = 1.0 - Math.exp(-15.0 * dt);
                    root.contentX = root.clampX(root.contentX + diff * alpha);
                }
            } finally {
                root._writingContentX = false;
            }
        }
    }

    WheelHandler {
        target: null
        acceptedDevices: PointerDevice.AllDevices
        onWheel: event => {
            if (root.maxX <= root.minX + 1) {
                event.accepted = false;
                return;
            }
            let delta = 0;
            const mult = AppController.scrollSpeed;
            if (event.angleDelta.x !== 0)
                delta = (event.angleDelta.x / 120.0) * root.wheelStepPx * mult;
            else if (event.angleDelta.y !== 0)
                delta = (event.angleDelta.y / 120.0) * root.wheelStepPx * mult;
            else if (Math.abs(event.pixelDelta.x) > 0)
                delta = event.pixelDelta.x * 1.5 * mult;
            else if (Math.abs(event.pixelDelta.y) > 0)
                delta = event.pixelDelta.y * 1.5 * mult;

            if (delta === 0) {
                event.accepted = false;
                return;
            }
            const base = root.wheelSmoothing ? root.wheelTargetX : root.contentX;
            root.wheelTargetX = root.clampX(base - delta);
            root.wheelSmoothing = true;
            event.accepted = true;
        }
    }

    layer.enabled: root.leftFadeOpacity < 0.999 || root.rightFadeOpacity < 0.999
    layer.effect: Mask {
        maskSource: mask

        Rectangle {
            id: mask

            anchors.fill: parent
            visible: false
            layer.enabled: root.layer.enabled

            gradient: Gradient {
                orientation: Gradient.Horizontal

                GradientStop {
                    position: 0
                    color: Qt.rgba(0, 0, 0, root.leftFadeOpacity)
                }
                GradientStop {
                    position: root.fadeAmount
                    color: Qt.rgba(0, 0, 0, 1)
                }
                GradientStop {
                    position: 1 - root.fadeAmount
                    color: Qt.rgba(0, 0, 0, 1)
                }
                GradientStop {
                    position: 1
                    color: Qt.rgba(0, 0, 0, root.rightFadeOpacity)
                }
            }
        }
    }
}
