import QtQuick
import Nest.Core

TextFieldBase {
    id: root

    readonly property alias bg: bg
    readonly property alias searchIcon: searchIcon
    readonly property alias clearIcon: clearIcon

    property bool autoHeight: false

    implicitHeight: autoHeight ? (contentHeight + topPadding + bottomPadding) : 38
    leftPadding: searchIcon.implicitWidth + searchIcon.anchors.leftMargin + Tokens.spacing.small
    rightPadding: autoHeight ? (clearIcon.width + clearIcon.anchors.rightMargin + Tokens.spacing.medium) : Tokens.padding.medium
    topPadding: 0
    bottomPadding: 0
    verticalAlignment: TextInput.AlignVCenter

    onPressed: {
        if (!stateLayer.disabled)
            stateLayer.press(stateLayer.mouseX, stateLayer.mouseY);
    }

    background: StyledRect {
        id: bg

        anchors.fill: parent
        color: Colours.tPalette.m3surfaceContainer
        radius: Tokens.rounding.full
        border.width: 0

        StateLayer {
            id: stateLayer

            cursorShape: Qt.IBeamCursor
            disabled: root.activeFocus
            manualPressOverride: tapHandler.pressed
            onClicked: root.forceActiveFocus()
        }
    }

    StyledText {
        id: placeholder

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: root.leftPadding
        anchors.rightMargin: root.rightPadding

        text: root.placeholderText
        color: root.placeholderTextColor
        font: root.font
        elide: Text.ElideRight

        opacity: root.text ? 0 : 1

        Behavior on opacity {
            Anim {
                type: Anim.DefaultEffects
            }
        }
    }

    MaterialIcon {
        id: searchIcon

        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: 10

        text: "search"
        color: Colours.palette.m3onSurfaceVariant
        fontStyle: Tokens.font.icon.size(18 * Tokens.uiScale).build()
    }

    IconButton {
        id: clearIcon

        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.rightMargin: Tokens.padding.medium

        icon: "clear"
        type: IconButton.Text
        radius: Tokens.rounding.full
        radiusMorph: false
        enabled: root.text.length > 0
        stateLayer.hoverEnabled: enabled
        onClicked: root.clear()

        opacity: root.text.length > 0 ? 1 : 0

        Behavior on opacity {
            Anim {
                type: Anim.DefaultEffects
            }
        }
    }

    TapHandler {
        id: tapHandler
    }
}
