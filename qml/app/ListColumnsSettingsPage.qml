pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nest.Core
import Nest.Components

Item {
    id: root

    property real topRightReserve: 0
    property bool showBackButton: true

    signal backRequested()

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Tokens.padding.medium
        spacing: Tokens.spacing.medium

        RowLayout {
            Layout.fillWidth: true
            Layout.rightMargin: Math.max(0, root.topRightReserve - Tokens.padding.medium)
            spacing: Tokens.spacing.small

            IconButton {
                visible: root.showBackButton
                implicitWidth: Tokens.dp(36)
                implicitHeight: Tokens.dp(36)
                padding: 0
                font: Tokens.font.icon.size(20 * Tokens.uiScale).build()
                icon: "arrow_back"
                type: IconButton.Text
                isRound: true
                onClicked: root.backRequested()
            }

            StyledText {
                Layout.fillWidth: true
                text: Tr.empty + Tr.tr("settings_list_columns")
                font: Tokens.font.headline.small
                color: Colours.palette.m3onSurface
                elide: Text.ElideRight
            }
        }

        VerticalFadeFlickable {
            id: flick

            Layout.fillWidth: true
            Layout.fillHeight: true
            bottomMargin: Tokens.padding.extraLarge
            contentWidth: width
            contentHeight: col.implicitHeight

            SmoothWheelHandler {
                flickable: flick
                stepPx: 145
            }

            StyledScrollBar.vertical: StyledScrollBar {
                flickable: flick
            }

            ColumnLayout {
                id: col

                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(flick.width - Tokens.padding.large * 2, Tokens.dp(660))
                spacing: Tokens.spacing.extraSmall / 2

                StyledText {
                    Layout.fillWidth: true
                    Layout.topMargin: Tokens.padding.small
                    Layout.bottomMargin: Tokens.padding.small
                    Layout.leftMargin: Tokens.padding.large
                    Layout.rightMargin: Tokens.padding.large
                    wrapMode: Text.WordWrap
                    font: Tokens.font.body.small
                    color: Colours.palette.m3onSurfaceVariant
                    text: Tr.empty + Tr.tr("settings_list_columns_hint")
                }

                ToggleRow {
                    id: showHeaderToggle

                    first: true
                    last: true
                    Layout.bottomMargin: Tokens.spacing.medium
                    text: Tr.empty + Tr.tr("settings_show_list_header")
                    onToggled: AppController.showListColumnHeader = checked

                    Binding {
                        target: showHeaderToggle
                        property: "checked"
                        value: AppController.showListColumnHeader
                    }
                }

                ListEditor {
                    id: editor

                    first: true
                    last: true
                    showRemoveButton: false
                    Layout.fillWidth: true
                    values: AppController.listColumnsConfig
                    onItemMoved: (from, to) => AppController.moveListColumn(from, to)
                    onItemToggled: (index, checked) => AppController.setListColumnEnabled(index, checked)
                }
            }
        }
    }
}
