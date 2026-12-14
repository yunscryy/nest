pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nest.Core
import Nest.Components

Item {
    id: root

    property real topRightReserve: 0
    property bool showBackButton: true
    property bool previewDark: !Colours.light

    signal backRequested()

    readonly property string accentParam: "?nest=1&v=" + AppController.iconThemeRevision
        + "&a=" + encodeURIComponent(Colours.palette.m3primary.toString())

    readonly property var previewIcons: [
        "folder",
        "folder-open",
        "folder-downloads",
        "folder-documents",
        "folder-music",
        "folder-pictures",
        "folder-videos",
        "folder-code",
        "folder-git",
        "folder-tar",
        "folder-locked",
        "folder-symlink",
        "application-vnd.openxmlformats-officedocument.wordprocessingml.document",
        "application-vnd.openxmlformats-officedocument.spreadsheetml.sheet",
        "application-vnd.openxmlformats-officedocument.presentationml.presentation",
        "application-pdf",
        "text-markdown",
        "text-html",
        "text-css",
        "application-javascript",
        "text-x-python",
        "text-x-c++src",
        "application-x-shellscript",
        "application-json",
        "application-xml",
        "application-x-archive",
        "application-x-7z-compressed",
        "image-x-generic",
        "audio-x-generic",
        "video-x-generic",
        "text-x-generic",
        "application-x-executable",
        "application-x-generic",
        "drive-harddisk-solidstate",
        "drive-removable-media-usb",
        "media-flash-sd-mmc",
        "drive-harddisk-encrypted",
        "smartphone",
        "user-trash-full"
    ]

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
                text: Tr.empty + Tr.tr("settings_nest_icons")
                font: Tokens.font.headline.small
                color: Colours.palette.m3onSurface
                elide: Text.ElideRight
            }
        }

        VerticalFadeFlickable {
            id: scrollArea

            Layout.fillWidth: true
            Layout.fillHeight: true
            topMargin: Tokens.padding.extraSmall
            bottomMargin: Tokens.padding.extraLarge
            contentWidth: width
            contentHeight: contentCol.implicitHeight

            SmoothWheelHandler {
                flickable: scrollArea
                stepPx: 145
            }

            StyledScrollBar.vertical: StyledScrollBar {
                flickable: scrollArea
            }

            ColumnLayout {
                id: contentCol

                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(scrollArea.width - Tokens.padding.large * 2, Tokens.dp(660))
                spacing: Tokens.spacing.medium

                // Preview Canvas Card
                StyledRect {
                    Layout.fillWidth: true
                    implicitHeight: previewCol.implicitHeight + Tokens.padding.large * 2
                    radius: Tokens.rounding.large
                    color: root.previewDark
                        ? (Colours.light ? "#1d1b20" : Colours.layer(Colours.palette.m3surfaceContainerHigh, 1))
                        : (Colours.light ? Colours.layer(Colours.palette.m3surfaceContainerHigh, 1) : "#f4f1f8")

                    ColumnLayout {
                        id: previewCol

                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: Tokens.padding.large
                        spacing: Tokens.spacing.medium

                        RowLayout {
                            Layout.fillWidth: true

                            StyledText {
                                Layout.fillWidth: true
                                text: Tr.empty + Tr.tr("icons_preview_title")
                                font: Tokens.font.title.small
                                color: root.previewDark ? "#eae6ef" : "#1d1b20"
                            }

                            TextButton {
                                type: TextButton.Tonal
                                isRound: true
                                horizontalPadding: Tokens.padding.medium
                                verticalPadding: Tokens.dp(5)
                                text: root.previewDark ? (Tr.empty + Tr.tr("settings_theme_dark")) : (Tr.empty + Tr.tr("settings_theme_light"))
                                onClicked: root.previewDark = !root.previewDark
                            }
                        }

                        Grid {
                            id: iconGrid

                            readonly property real minCellPx: Tokens.dp(46)
                            readonly property int cols: Math.max(1, Math.floor((width + spacing) / (minCellPx + spacing)))
                            readonly property real cellWidth: cols > 0 ? ((width - spacing * (cols - 1)) / cols) : minCellPx

                            Layout.fillWidth: true
                            columns: cols
                            spacing: Tokens.spacing.extraSmall

                            Repeater {
                                model: root.previewIcons

                                Item {
                                    required property string modelData
                                    width: iconGrid.cellWidth
                                    height: Tokens.dp(46)

                                    Image {
                                        anchors.centerIn: parent
                                        width: Tokens.dp(38)
                                        height: Tokens.dp(38)
                                        asynchronous: true
                                        smooth: true
                                        fillMode: Image.PreserveAspectFit
                                        sourceSize.width: 64
                                        sourceSize.height: 64
                                        source: "image://nest-icon/" + encodeURIComponent(parent.modelData) + root.accentParam
                                    }
                                }
                            }
                        }
                    }
                }

                // Scope Selection List
                SectionHeader {
                    text: Tr.empty + Tr.tr("icons_scope_header")
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Tokens.spacing.extraSmall / 2

                    Repeater {
                        model: [
                            { scope: "none", icon: "restart_alt", titleKey: "icons_scope_none", subKey: "icons_scope_none_sub" },
                            { scope: "nest", icon: "folder_special", titleKey: "icons_scope_nest", subKey: "icons_scope_nest_sub" },
                            { scope: "system", icon: "desktop_windows", titleKey: "icons_scope_system", subKey: "icons_scope_system_sub" }
                        ]

                        ConnectedRect {
                            id: scopeCard

                            required property int index
                            required property var modelData
                            readonly property bool selected: AppController.iconThemeScope === modelData.scope

                            first: index === 0
                            last: index === 2
                            Layout.fillWidth: true
                            implicitHeight: scopeRow.implicitHeight + Tokens.padding.small * 2
                            color: selected ? Colours.palette.m3secondaryContainer : Colours.tPalette.m3surfaceContainer

                            StateLayer {
                                onClicked: AppController.applyNestIconThemeScope(scopeCard.modelData.scope)
                            }

                            RowLayout {
                                id: scopeRow

                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.margins: Tokens.padding.large
                                spacing: Tokens.spacing.medium

                                MaterialIcon {
                                    text: scopeCard.modelData.icon
                                    fill: scopeCard.selected ? 1 : 0
                                    fontStyle: Tokens.font.icon.medium
                                    color: scopeCard.selected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurfaceVariant
                                }

                                Column {
                                    Layout.fillWidth: true
                                    spacing: 1

                                    StyledText {
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        text: Tr.empty + Tr.tr(scopeCard.modelData.titleKey)
                                        font: Tokens.font.body.small
                                        color: scopeCard.selected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface
                                        elide: Text.ElideRight
                                    }

                                    StyledText {
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        text: Tr.empty + Tr.tr(scopeCard.modelData.subKey)
                                        font: Tokens.font.label.small
                                        color: scopeCard.selected
                                            ? Qt.alpha(Colours.palette.m3onSecondaryContainer, 0.78)
                                            : Colours.palette.m3outline
                                        wrapMode: Text.WordWrap
                                    }
                                }

                                MaterialIcon {
                                    visible: scopeCard.selected
                                    text: "check"
                                    fontStyle: Tokens.font.icon.medium
                                    color: Colours.palette.m3onSecondaryContainer
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
