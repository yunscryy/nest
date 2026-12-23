import QtQuick
import QtQuick.Layouts
import Nest.Core

StyledSwitch {
    id: root

    property bool flat: false
    property string subtext
    property alias first: bg.first
    property alias last: bg.last
    readonly property alias bg: bg

    Layout.fillWidth: true

    horizontalPadding: flat ? 0 : Tokens.padding.large
    verticalPadding: flat ? Tokens.padding.extraSmall : Tokens.padding.medium
    font: Tokens.font.body.small

    implicitWidth: implicitContentWidth + implicitIndicatorWidth + horizontalPadding * 2
    implicitHeight: Math.max(implicitContentHeight, implicitIndicatorHeight, minTwoLineHeight) + verticalPadding * 2
    cLayer: 2

    readonly property real minTwoLineHeight: _titleMetrics.height + _subMetrics.height

    FontMetrics { id: _titleMetrics; font: root.font }
    FontMetrics { id: _subMetrics; font: Tokens.font.label.small }

    indicator.anchors.verticalCenter: verticalCenter
    indicator.anchors.right: right
    indicator.anchors.rightMargin: root.horizontalPadding

    onPressed: stateLayer.press(stateLayer.mouseX, stateLayer.mouseY)

    background: ConnectedRect {
        id: bg

        color: root.flat ? "transparent" : Colours.ui.contentCardBg
        topLeftRadius: root.flat ? Tokens.rounding.medium : (first ? Tokens.rounding.extraLarge : Tokens.rounding.extraSmall)
        topRightRadius: root.flat ? Tokens.rounding.medium : (first ? Tokens.rounding.extraLarge : Tokens.rounding.extraSmall)
        bottomLeftRadius: root.flat ? Tokens.rounding.medium : (last ? Tokens.rounding.extraLarge : Tokens.rounding.extraSmall)
        bottomRightRadius: root.flat ? Tokens.rounding.medium : (last ? Tokens.rounding.extraLarge : Tokens.rounding.extraSmall)

        StateLayer {
            id: stateLayer

            disabled: root.disabled
            manualPressOverride: root.pressed
        }
    }

    contentItem: Item {
        anchors.left: parent.left
        anchors.right: root.indicator.left
        anchors.leftMargin: root.horizontalPadding
        anchors.rightMargin: Tokens.spacing.medium

        implicitWidth: column.implicitWidth
        implicitHeight: column.implicitHeight

        Column {
            id: column

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: 0

            StyledText {
                id: label

                anchors.left: parent.left
                anchors.right: parent.right

                text: root.text
                font: root.font
                elide: Text.ElideRight
            }

            StyledText {
                anchors.left: parent.left
                anchors.right: parent.right

                visible: root.subtext.length > 0
                text: root.subtext
                color: Colours.palette.m3outline
                font: Tokens.font.label.small
                elide: Text.ElideRight
            }
        }
    }
}
