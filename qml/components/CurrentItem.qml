import QtQuick
import QtQuick.Shapes
import Nest.Core

Item {
    id: root

    property string text: ""
    property color fillColour: Colours.tPalette.m3surfaceContainerLow
    readonly property real rounding: Tokens.rounding.medium
    property real outerCornerRadius: Tokens.rounding.large
    property bool alignLeft: false
    property real maxWidth: 0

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
            id: content

            anchors.left: root.alignLeft ? parent.left : undefined
            anchors.right: root.alignLeft ? undefined : parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: Tokens.padding.medium
            anchors.rightMargin: Tokens.padding.medium
            anchors.bottomMargin: Tokens.padding.small
            width: root.maxWidth > 0 ? Math.min(implicitWidth, Math.max(0, root.maxWidth - Tokens.padding.medium * 2)) : implicitWidth
            text: root.text
            font: Tokens.font.label.medium
            color: Colours.palette.m3onSurface
            elide: root.maxWidth > 0 ? Text.ElideMiddle : Text.ElideNone
        }
    }

    Behavior on implicitWidth {
        enabled: root.text.length > 0

        Anim {}
    }

    Behavior on implicitHeight {
        Anim {}
    }
}
