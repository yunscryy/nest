import QtQuick
import QtQuick.Shapes
import Nest.Core

Item {
    id: root

    property string text: ""
    property string _lastText: ""
    property string _shownText: text
    property string _outText: ""
    property bool _swapping: false
    property var shouldAnimateSwap: null
    property color fillColour: Colours.tPalette.m3surfaceContainerLow
    readonly property real rounding: Tokens.rounding.medium
    property real outerCornerRadius: Tokens.rounding.large
    property bool alignLeft: false
    property real maxWidth: 0

    onTextChanged: {
        if (text.length > 0) {
            const prev = _shownText;
            const hasPrev = prev.length > 0 && prev !== text;
            const allowAnim = Tokens.animationsEnabled && hasPrev
                && (typeof shouldAnimateSwap === "function" ? Boolean(shouldAnimateSwap()) : true);
            _lastText = text;
            if (allowAnim) {
                const startOutOpacity = textSwapAnim.running ? Math.max(content.opacity, 0.25) : 1.0;
                root._swapping = true;
                _outText = prev;
                _shownText = text;
                outFade.from = startOutOpacity;
                outgoingContent.opacity = startOutOpacity;
                content.opacity = 0;
                textSwapAnim.restart();
            } else {
                textSwapAnim.stop();
                root._swapping = false;
                _outText = "";
                _shownText = text;
                outgoingContent.opacity = 0;
                content.opacity = 1;
            }
        } else {
            if (typeof shouldAnimateSwap === "function")
                shouldAnimateSwap();
            textSwapAnim.stop();
            root._swapping = false;
            _outText = "";
            outgoingContent.opacity = 0;
            content.opacity = 0;
        }
    }

    ParallelAnimation {
        id: textSwapAnim

        NumberAnimation {
            id: outFade
            target: outgoingContent
            property: "opacity"
            from: 1
            to: 0
            duration: Math.round(90 * Tokens.anim.durations.scale)
            easing.type: Easing.OutQuad
        }
        SequentialAnimation {
            PauseAnimation {
                duration: Math.round(40 * Tokens.anim.durations.scale)
            }
            NumberAnimation {
                target: content
                property: "opacity"
                from: 0
                to: 1
                duration: Math.round(150 * Tokens.anim.durations.scale)
                easing.type: Easing.OutCubic
            }
        }

        onFinished: {
            root._outText = "";
            root._swapping = false;
        }
    }

    implicitWidth: text.length > 0 ? Math.min(maxWidth > 0 ? maxWidth : 1e9, content.implicitWidth + Tokens.padding.medium * 2) : 0
    implicitHeight: text.length > 0 ? (content.implicitHeight + Tokens.padding.small * 2) : 0
    visible: implicitHeight > 1

    Shape {
        preferredRendererType: Shape.CurveRenderer
        transform: Scale {
            xScale: root.alignLeft ? -1 : 1
            origin.x: root.implicitWidth / 2
        }

        ShapePath {
            id: path

            readonly property real w: root.implicitWidth
            readonly property real h: root.implicitHeight
            readonly property real r: Math.min(root.rounding, Math.max(0, w * 0.45))
            readonly property bool flatten: h < r * 2
            readonly property real ry: flatten ? h / 2 : r
            readonly property real c: Math.min(root.outerCornerRadius, Math.max(0, w - r), Math.max(0, h))

            strokeWidth: -1
            fillColor: root.fillColour

            startX: Math.max(0, w - c)
            startY: h

            PathLine {
                x: -path.r
                y: path.h
            }
            PathArc {
                x: 0
                y: Math.max(0, path.h - path.ry)
                radiusX: path.r
                radiusY: Math.min(path.r, path.h)
                direction: PathArc.Counterclockwise
            }
            PathLine {
                x: 0
                y: path.ry
            }
            PathArc {
                x: path.r
                y: 0
                radiusX: path.r
                radiusY: Math.min(path.r, path.h)
                direction: PathArc.Clockwise
            }
            PathLine {
                x: Math.max(path.r, path.w - path.r)
                y: 0
            }
            PathArc {
                x: path.w
                y: -path.r
                radiusX: path.r
                radiusY: path.r
                direction: PathArc.Counterclockwise
            }
            PathLine {
                x: path.w
                y: Math.max(-path.r, path.h - path.c)
            }
            PathArc {
                x: Math.max(0, path.w - path.c)
                y: path.h
                radiusX: path.c
                radiusY: path.c
                direction: PathArc.Clockwise
            }

            Behavior on fillColor {
                CAnim {}
            }
        }
    }

    Item {
        anchors.fill: parent
        clip: true

        StyledText {
            id: outgoingContent

            anchors.left: root.alignLeft ? parent.left : undefined
            anchors.right: root.alignLeft ? undefined : parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: Tokens.padding.medium
            anchors.rightMargin: Tokens.padding.medium
            anchors.bottomMargin: Tokens.padding.small
            width: root.maxWidth > 0 ? Math.min(implicitWidth, Math.max(0, root.maxWidth - Tokens.padding.medium * 2)) : implicitWidth
            text: root._outText
            opacity: 0
            visible: opacity > 0.01
            font: Tokens.font.label.medium
            color: Colours.palette.m3onSurface
            elide: root.maxWidth > 0 ? Text.ElideMiddle : Text.ElideNone
        }

        StyledText {
            id: content

            anchors.left: root.alignLeft ? parent.left : undefined
            anchors.right: root.alignLeft ? undefined : parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: Tokens.padding.medium
            anchors.rightMargin: Tokens.padding.medium
            anchors.bottomMargin: Tokens.padding.small
            width: root.maxWidth > 0 ? Math.min(implicitWidth, Math.max(0, root.maxWidth - Tokens.padding.medium * 2)) : implicitWidth
            text: root._shownText.length > 0 ? root._shownText : root._lastText
            opacity: root.text.length > 0 ? 1 : 0
            font: Tokens.font.label.medium
            color: Colours.palette.m3onSurface
            elide: root.maxWidth > 0 ? Text.ElideMiddle : Text.ElideNone

            Behavior on opacity {
                enabled: Tokens.animationsEnabled && !root._swapping
                NumberAnimation { duration: Math.round(140 * Tokens.anim.durations.scale); easing.type: Easing.OutCubic }
            }
        }
    }

    Behavior on implicitWidth {
        enabled: Tokens.animationsEnabled
        NumberAnimation { duration: Math.round(190 * Tokens.anim.durations.scale); easing.type: Easing.OutCubic }
    }

    Behavior on implicitHeight {
        enabled: Tokens.animationsEnabled
        NumberAnimation { duration: Math.round(170 * Tokens.anim.durations.scale); easing.type: Easing.OutCubic }
    }
}
