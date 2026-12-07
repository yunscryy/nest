import QtQuick
import QtQuick.Templates
import Nest.Core

ScrollBar {
    id: root

    required property Flickable flickable
    property bool standalone: false
    property bool shouldBeActive
    property real nonAnimPosition
    property bool animating
    property bool _updatingFromFlickable: false
    property bool _updatingFromUser: false
    property bool _initialized: false

    onHoveredChanged: {
        if (hovered)
            shouldBeActive = true;
        else
            shouldBeActive = flickable.moving;
    }

    onPositionChanged: {
        if (root.standalone)
            return;
        if (_updatingFromUser) {
            _updatingFromUser = false;
            return;
        }
        if (position === nonAnimPosition) {
            animating = false;
            return;
        }
        if (!animating && !_updatingFromFlickable && !fullMouse.pressed) {
            nonAnimPosition = position;
        }
    }

    Component.onCompleted: {
        if (flickable) {
            const minY = flickable.originY - flickable.topMargin;
            const span = flickable.contentHeight + flickable.topMargin + flickable.bottomMargin - flickable.height;
            if (span > 0) {
                nonAnimPosition = Math.max(0, Math.min(1, (flickable.contentY - minY) / span));
            }
        }
        Qt.callLater(() => root._initialized = true);
    }
    implicitWidth: Tokens.padding.extraSmall + 2

    contentItem: StyledRect {
        anchors.left: parent.left
        anchors.right: parent.right
        opacity: {
            if (root.size >= 1)
                return 0;
            if (fullMouse.pressed)
                return 1;
            if (mouse.containsMouse)
                return 0.8;
            if (root.policy === ScrollBar.AlwaysOn || root.shouldBeActive)
                return 0.6;
            return 0;
        }
        radius: Tokens.rounding.full
        color: Colours.palette.m3secondary

        MouseArea {
            id: mouse

            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            hoverEnabled: true
            acceptedButtons: Qt.NoButton
        }

        Behavior on opacity {
            Anim {
                type: Anim.DefaultEffects
            }
        }
    }

    Connections {
        function onContentYChanged() {
            if (!root.standalone && !root.animating && !fullMouse.pressed && root.flickable) {
                root._updatingFromFlickable = true;
                const minY = root.flickable.originY - root.flickable.topMargin;
                const span = root.flickable.contentHeight + root.flickable.topMargin + root.flickable.bottomMargin - root.flickable.height;
                if (span > 0) {
                    const frac = Math.max(0, Math.min(1, (root.flickable.contentY - minY) / span));
                    root.nonAnimPosition = frac * Math.max(0, 1.0 - root.size);
                } else {
                    root.nonAnimPosition = 0;
                }
                root._updatingFromFlickable = false;
            }
            if (root._initialized && root.flickable && root.flickable.visible && root.size < 1) {
                root.shouldBeActive = true;
                hideDelay.restart();
            }
        }

        target: root.flickable
    }

    Connections {
        function onMovingChanged(): void {
            if (root.flickable.moving)
                root.shouldBeActive = true;
            else
                hideDelay.restart();
        }

        target: root.flickable
    }

    Timer {
        id: hideDelay

        interval: 600
        onTriggered: root.shouldBeActive = root.flickable.moving || root.hovered
    }

    CustomMouseArea {
        id: fullMouse

        function applyThumbPos(thumbPos: real): void {
            if (!root.flickable)
                return;
            const minY = root.flickable.originY - root.flickable.topMargin;
            const span = root.flickable.contentHeight + root.flickable.topMargin + root.flickable.bottomMargin - root.flickable.height;
            if (span > 0) {
                const maxPos = Math.max(0, 1.0 - root.size);
                const clampedPos = Math.max(0, Math.min(maxPos, thumbPos));
                const frac = maxPos > 0 ? (clampedPos / maxPos) : 0;
                root.flickable.contentY = Math.max(minY, Math.min(minY + span, minY + frac * span));
            }
        }

        function onWheel(event: WheelEvent): void {
            const maxPos = Math.max(0, 1.0 - root.size);
            if (root.standalone) {
                let nextPos = root.position;
                if (event.angleDelta.y > 0)
                    nextPos = Math.max(0, nextPos - 0.1);
                else if (event.angleDelta.y < 0)
                    nextPos = Math.min(maxPos, nextPos + 0.1);
                applyThumbPos(nextPos);
                return;
            }
            root.animating = true;
            root._updatingFromUser = true;
            let newPos = root.nonAnimPosition;
            if (event.angleDelta.y > 0)
                newPos = Math.max(0, root.nonAnimPosition - 0.1);
            else if (event.angleDelta.y < 0)
                newPos = Math.min(maxPos, root.nonAnimPosition + 0.1);
            root.nonAnimPosition = newPos;
            applyThumbPos(newPos);
        }

        anchors.fill: parent
        preventStealing: true

        onPressed: event => {
            const targetPos = Math.max(0, Math.min(Math.max(0, 1.0 - root.size), event.y / Math.max(1, root.height) - root.size / 2));
            if (root.standalone) {
                applyThumbPos(targetPos);
                return;
            }
            root.animating = true;
            root._updatingFromUser = true;
            root.nonAnimPosition = targetPos;
            applyThumbPos(targetPos);
        }

        onPositionChanged: event => {
            const targetPos = Math.max(0, Math.min(Math.max(0, 1.0 - root.size), event.y / Math.max(1, root.height) - root.size / 2));
            if (root.standalone) {
                applyThumbPos(targetPos);
                return;
            }
            root._updatingFromUser = true;
            root.nonAnimPosition = targetPos;
            applyThumbPos(targetPos);
        }

        onReleased: root.animating = false
        onCanceled: root.animating = false
    }

    Binding {
        when: root.standalone && root.flickable !== null
        target: root
        property: "size"
        value: {
            if (!root.flickable)
                return 1.0;
            const total = root.flickable.contentHeight + root.flickable.topMargin + root.flickable.bottomMargin;
            return total > 0 ? Math.min(1.0, root.flickable.height / total) : 1.0;
        }
    }

    Binding {
        when: root.standalone && root.flickable !== null
        target: root
        property: "position"
        value: {
            if (!root.flickable)
                return 0.0;
            const minY = root.flickable.originY - root.flickable.topMargin;
            const total = root.flickable.contentHeight + root.flickable.topMargin + root.flickable.bottomMargin;
            const span = total - root.flickable.height;
            if (span <= 0)
                return 0.0;
            const frac = Math.max(0.0, Math.min(1.0, (root.flickable.contentY - minY) / span));
            return frac * Math.max(0.0, 1.0 - root.size);
        }
    }

    Behavior on position {
        enabled: !root.standalone && !fullMouse.pressed

        Anim {}
    }
}
