import QtQuick
import QtQuick.Shapes
import QtQuick.Templates
import Nest.Core

CheckBox {
    id: root

    property bool disabled: false

    enabled: !disabled
    font: Tokens.font.body.small
    padding: 0
    topPadding: 0
    bottomPadding: 0
    leftPadding: 0
    rightPadding: 0

    implicitWidth: 32 + (root.text.length > 0 ? contentItem.implicitWidth + Tokens.spacing.small : 0)
    implicitHeight: Math.max(32, contentItem.implicitHeight)

    indicator: Item {
        id: hitTarget

        width: 32
        height: 32
        anchors.verticalCenter: parent.verticalCenter

        StateLayer {
            radius: Tokens.rounding.full
            color: (root.checked || root.checkState === Qt.PartiallyChecked) ? Colours.palette.m3primary : Colours.palette.m3onSurface
            disabled: root.disabled
            onClicked: {
                root.toggle();
                root.clicked();
            }
        }

        StyledRect {
            id: box

            readonly property bool filled: root.checked || root.checkState === Qt.PartiallyChecked

            anchors.centerIn: parent
            width: 18
            height: 18
            radius: Tokens.rounding.extraSmall
            color: {
                if (root.disabled)
                    return filled ? Qt.alpha(Colours.palette.m3onSurface, 0.38) : "transparent";
                return filled ? Colours.palette.m3primary : "transparent";
            }
            border.width: filled ? 0 : 2
            border.color: root.disabled ? Qt.alpha(Colours.palette.m3onSurface, 0.38) : Colours.palette.m3onSurfaceVariant

            Behavior on border.color {
                CAnim {}
            }

            Shape {
                id: mark

                anchors.centerIn: parent
                width: 14
                height: 14
                preferredRendererType: Shape.CurveRenderer
                asynchronous: true
                opacity: box.filled ? 1 : 0
                scale: box.filled ? 1 : 0.6

                Behavior on opacity {
                    Anim {
                        type: Anim.FastEffects
                    }
                }
                Behavior on scale {
                    Anim {
                        type: Anim.FastSpatial
                    }
                }

                ShapePath {
                    fillColor: "transparent"
                    strokeColor: root.disabled ? Colours.palette.m3surface : Colours.palette.m3onPrimary
                    strokeWidth: 2
                    capStyle: ShapePath.RoundCap
                    joinStyle: ShapePath.RoundJoin

                    startX: root.checkState === Qt.PartiallyChecked ? 3 : 2.5
                    startY: root.checkState === Qt.PartiallyChecked ? 7 : 7.2

                    PathLine {
                        x: root.checkState === Qt.PartiallyChecked ? 7 : 5.6
                        y: root.checkState === Qt.PartiallyChecked ? 7 : 10.4
                    }
                    PathLine {
                        x: root.checkState === Qt.PartiallyChecked ? 11 : 11.5
                        y: root.checkState === Qt.PartiallyChecked ? 7 : 3.6
                    }
                }
            }
        }
    }

    contentItem: StyledText {
        visible: root.text.length > 0
        text: root.text
        font: root.font
        verticalAlignment: Text.AlignVCenter
        color: root.disabled ? Qt.alpha(Colours.palette.m3onSurface, 0.38) : Colours.palette.m3onSurface
        anchors.verticalCenter: parent.verticalCenter
        anchors.left: hitTarget.right
        anchors.right: parent.right
        anchors.leftMargin: Tokens.spacing.small
        elide: Text.ElideRight
    }
}
