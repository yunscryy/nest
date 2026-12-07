pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nest.Core

ConnectedRect {
    id: root

    property bool flat: false
    property alias label: label.text
    property string subtext
    property alias menuItems: splitButton.menuItems
    property alias active: splitButton.active
    property alias fallbackText: splitButton.fallbackText
    property alias fallbackIcon: splitButton.fallbackIcon
    property alias menuOnTop: splitButton.menuOnTop

    signal selected(MenuItem item)

    Layout.fillWidth: true
    implicitHeight: rowLayout.implicitHeight + rowLayout.anchors.topMargin + rowLayout.anchors.bottomMargin
    color: flat ? "transparent" : Colours.tPalette.m3surfaceContainer
    radius: flat ? 0 : topLeftRadius
    clip: false
    z: splitButton.expanded ? 5 : 0

    RowLayout {
        id: rowLayout

        anchors.fill: parent
        anchors.topMargin: root.flat ? Tokens.padding.extraSmall : Tokens.padding.medium
        anchors.bottomMargin: root.flat ? Tokens.padding.extraSmall : Tokens.padding.medium
        anchors.leftMargin: root.flat ? 0 : Tokens.padding.large
        anchors.rightMargin: root.flat ? 0 : Tokens.padding.large
        spacing: Tokens.spacing.medium

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0

            StyledText {
                id: label

                Layout.fillWidth: true
                font: Tokens.font.body.small
                elide: Text.ElideRight
            }

            StyledText {
                Layout.fillWidth: true
                visible: root.subtext.length > 0
                text: root.subtext
                color: Colours.palette.m3outline
                font: Tokens.font.label.small
                elide: Text.ElideRight
            }
        }

        SplitButton {
            id: splitButton

            type: SplitButton.Tonal
            stateLayer.onClicked: splitButton.expanded = !splitButton.expanded

            Connections {
                target: splitButton.menu
                function onItemSelected(item: MenuItem): void {
                    root.selected(item);
                }
            }
        }
    }
}
