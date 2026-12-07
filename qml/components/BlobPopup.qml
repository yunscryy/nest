import QtQuick
import Nest.Blobs
import Nest.Core

Item {
    id: root

    property alias icon: icon.text
    property alias color: blobGroup.color
    readonly property alias hovered: btn.containsMouse
    readonly property alias buttonArea: btn
    property bool open
    property int padding: Tokens.padding.medium
    property int topMovement: Tokens.padding.large
    property bool expandDown: true
    property bool pressOverride
    property bool hoverOverride
    property real animDriver: 0
    default required property Item content

    implicitWidth: btn.implicitWidth
    implicitHeight: btn.implicitHeight

    Binding {
        target: root.content
        property: "opacity"
        value: root.animDriver
    }

    BlobGroup {
        id: blobGroup

        color: Colours.palette.m3surfaceContainerHigh
        smoothing: Tokens.rounding.medium
        cornerFill: false

        Behavior on color {
            CAnim {}
        }
    }

    BlobRect {
        id: btnRect

        anchors.fill: parent
        anchors.margins: (!(btn.pressed || root.pressOverride) && (btn.containsMouse || root.hoverOverride) ? -Tokens.padding.extraSmall / 2 : 0) + (root.open ? -Tokens.padding.extraSmall / 2 : 0)
        group: blobGroup
        radius: root.open ? Tokens.rounding.large : Tokens.rounding.full

        Behavior on anchors.margins {
            Anim {}
        }

        Behavior on radius {
            Anim {
                type: Anim.DefaultEffects
            }
        }
    }

    BlobRect {
        id: rect

        anchors.right: parent.right
        anchors.top: parent.top

        implicitWidth: parent.width
        implicitHeight: parent.height

        group: blobGroup
        radius: Tokens.rounding.large
        deformScale: 0.00001

        states: State {
            name: "open"
            when: root.open

            PropertyChanges {
                rect.anchors.rightMargin: 0
                rect.anchors.topMargin: root.expandDown ? (root.height + Tokens.spacing.small) : -root.topMovement
                rect.implicitWidth: root.content.implicitWidth + root.padding * 2
                rect.implicitHeight: root.content.implicitHeight + root.padding * 2
                root.animDriver: 1
            }
        }

        transitions: Transition {
            Anim {
                properties: "rightMargin,implicitWidth"
            }
            Anim {
                properties: "topMargin,implicitHeight"
                easing: Tokens.anim.expressiveFastSpatial
            }
            Anim {
                property: "animDriver"
                type: Anim.DefaultEffects
            }
        }

        MouseArea {
            anchors.fill: parent
            anchors.margins: root.padding
            enabled: root.open
            visible: root.animDriver > 0.02
            clip: true
            children: [root.content]
            onWheel: e => e.accepted = true
        }
    }

    MouseArea {
        id: btn

        anchors.centerIn: parent
        implicitWidth: implicitHeight
        implicitHeight: Math.max(30, icon.implicitHeight + Tokens.padding.small * 2)
        cursorShape: Qt.PointingHandCursor
        hoverEnabled: true
        onClicked: root.open = !root.open

        MaterialIcon {
            id: icon

            anchors.centerIn: parent
            text: "downloading"
            color: root.open ? Colours.palette.m3primary : Colours.palette.m3onSurfaceVariant
            fontStyle: Tokens.font.icon.medium
        }
    }
}
