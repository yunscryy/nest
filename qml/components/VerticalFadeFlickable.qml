pragma ComponentBehavior: Bound

import QtQuick

StyledFlickable {
    id: root

    property real fadeAmount: 0.14
    property real bottomFadeAmount: fadeAmount
    readonly property real minY: originY - topMargin
    readonly property real maxY: Math.max(minY, originY + contentHeight + bottomMargin - height)
    readonly property real topFadeOpacity: maxY > minY + 1
        ? (1.0 - Math.min(1.0, Math.max(0.0, (contentY - minY) / 22.0)))
        : 1.0
    readonly property real bottomFadeOpacity: maxY > minY + 1
        ? (1.0 - Math.min(1.0, Math.max(0.0, (maxY - contentY) / 22.0)))
        : 1.0

    flickableDirection: Flickable.VerticalFlick
    clip: true

    layer.enabled: topFadeOpacity < 0.999 || bottomFadeOpacity < 0.999
    layer.effect: Mask {
        maskSource: mask

        Rectangle {
            id: mask

            anchors.fill: parent
            visible: false
            layer.enabled: root.layer.enabled

            gradient: Gradient {
                orientation: Gradient.Vertical

                GradientStop {
                    position: 0
                    color: Qt.rgba(0, 0, 0, root.topFadeOpacity)
                }
                GradientStop {
                    position: root.fadeAmount
                    color: Qt.rgba(0, 0, 0, 1)
                }
                GradientStop {
                    position: 1 - root.bottomFadeAmount
                    color: Qt.rgba(0, 0, 0, 1)
                }
                GradientStop {
                    position: 1
                    color: Qt.rgba(0, 0, 0, root.bottomFadeOpacity)
                }
            }
        }
    }
}
