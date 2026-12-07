import QtQuick

StyledRect {
    id: root

    default property alias contentData: contentItem.data

    Item {
        id: contentItem

        anchors.fill: parent
        layer.enabled: root.visible && (root.radius > 0 || root.topLeftRadius > 0 || root.topRightRadius > 0 || root.bottomLeftRadius > 0 || root.bottomRightRadius > 0)
        layer.effect: Mask {
            maskSource: maskRect
        }
    }

    Rectangle {
        id: maskRect

        anchors.fill: parent
        visible: false
        layer.enabled: contentItem.layer.enabled
        radius: root.radius
        topLeftRadius: root.topLeftRadius
        topRightRadius: root.topRightRadius
        bottomLeftRadius: root.bottomLeftRadius
        bottomRightRadius: root.bottomRightRadius
    }
}
