import QtQuick
import Nest.Core

WheelHandler {
    id: root

    required property Flickable flickable
    property real stepPx: 185
    property real dampSpeed: 15.0
    property real pixelMultiplier: 1.8
    property real targetY: 0
    property bool smoothing: false
    property bool _writingContentY: false

    signal controlWheel(real angleY, real pixelY)

    function minContentY(): real {
        return flickable ? (flickable.originY - flickable.topMargin) : 0;
    }

    function maxContentY(): real {
        if (!flickable)
            return 0;
        return Math.max(minContentY(), flickable.originY + flickable.contentHeight + flickable.bottomMargin - flickable.height);
    }

    function clampY(y: real): real {
        return Math.max(minContentY(), Math.min(maxContentY(), y));
    }

    target: null
    orientation: Qt.Vertical
    acceptedDevices: PointerDevice.AllDevices

    property FrameAnimation damper: FrameAnimation {
        running: root.smoothing && root.flickable !== null

        onTriggered: {
            if (!root.flickable) {
                root.smoothing = false;
                return;
            }
            const targetClamped = root.clampY(root.targetY);
            const cur = root.flickable.contentY;
            const diff = targetClamped - cur;
            root._writingContentY = true;
            try {
                if (Math.abs(diff) < 0.75) {
                    root.flickable.contentY = targetClamped;
                    root.smoothing = false;
                } else {
                    const dt = Math.min(0.05, Math.max(0.001, frameTime));
                    const alpha = 1.0 - Math.exp(-root.dampSpeed * dt);
                    root.flickable.contentY = root.clampY(cur + diff * alpha);
                }
            } finally {
                root._writingContentY = false;
            }
        }
    }

    property Connections flickConn: Connections {
        target: root.flickable

        function onDraggingChanged(): void {
            if (root.flickable && root.flickable.dragging)
                root.smoothing = false;
        }

        function onContentYChanged(): void {
            if (root.smoothing && !root._writingContentY)
                root.smoothing = false;
        }

        function onContentHeightChanged(): void {
            if (root.smoothing)
                root.targetY = root.clampY(root.targetY);
        }
    }

    onWheel: event => {
        if ((event.modifiers & Qt.ControlModifier) !== 0) {
            root.controlWheel(event.angleDelta.y, event.pixelDelta.y);
            event.accepted = true;
            return;
        }
        if (!root.flickable) {
            event.accepted = false;
            return;
        }
        const minY = root.minContentY();
        const maxY = root.maxContentY();
        if (maxY <= minY) {
            event.accepted = false;
            return;
        }

        let delta = 0;
        const mult = AppController.scrollSpeed;
        if (event.angleDelta.y !== 0)
            delta = (event.angleDelta.y / 120.0) * root.stepPx * mult;
        else if (Math.abs(event.pixelDelta.y) > 0)
            delta = event.pixelDelta.y * root.pixelMultiplier * mult;

        if (delta === 0) {
            event.accepted = false;
            return;
        }

        const baseTarget = root.smoothing ? root.targetY : root.flickable.contentY;
        root.targetY = root.clampY(baseTarget - delta);
        root.smoothing = true;
        event.accepted = true;
    }
}
