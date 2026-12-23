pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nest.Core
import Nest.Components

Item {
    id: root

    property bool open: false
    property string bookmarkPath: ""
    property string bookmarkLabel: ""
    property string selectedIcon: ""
    property bool _previewShowBookmark: false
    property real _previewAnimOpacity: 1.0
    property real _previewAnimScale: 1.0

    readonly property var iconChoices: [
        // Folders & Personal
        "folder", "folder_special", "folder_zip", "home", "star", "favorite", "work", "school",
        // Media & Content
        "photo_library", "movie", "music_note", "sports_esports", "palette", "description", "article", "inventory_2",
        // Dev & Hardware
        "code", "terminal", "build", "extension", "layers", "science", "devices", "storage",
        // Cloud, Web & Utilities
        "cloud", "download", "archive", "public", "shopping_bag", "savings", "lock", "settings"
    ]

    signal iconSelected(string path, string iconName)

    function openForBookmark(path: string, label: string, currentIcon: string): void {
        bookmarkPath = path || "";
        bookmarkLabel = label || "";
        selectedIcon = currentIcon || "";
        defaultSwapAnim.stop();
        _previewShowBookmark = false;
        _previewAnimOpacity = 1.0;
        _previewAnimScale = 1.0;
        open = true;
    }

    SequentialAnimation {
        id: defaultSwapAnim

        ParallelAnimation {
            NumberAnimation {
                target: root
                property: "_previewAnimOpacity"
                to: 0.0
                duration: 120
                easing.type: Easing.InCubic
            }
            NumberAnimation {
                target: root
                property: "_previewAnimScale"
                to: 0.55
                duration: 120
                easing.type: Easing.InCubic
            }
        }
        ScriptAction {
            script: root._previewShowBookmark = !root._previewShowBookmark
        }
        ParallelAnimation {
            NumberAnimation {
                target: root
                property: "_previewAnimOpacity"
                to: 1.0
                duration: 220
                easing.type: Easing.OutCubic
            }
            NumberAnimation {
                target: root
                property: "_previewAnimScale"
                to: 1.0
                duration: 220
                easing.type: Easing.OutBack
                easing.overshoot: 1.25
            }
        }
    }

    Timer {
        interval: 2000
        running: root.open
        repeat: true
        onTriggered: {
            if (Tokens.animationsEnabled)
                defaultSwapAnim.restart();
            else
                root._previewShowBookmark = !root._previewShowBookmark;
        }
    }

    function submit(): void {
        const targetPath = bookmarkPath;
        const chosen = selectedIcon;
        open = false;
        if (targetPath.length > 0)
            iconSelected(targetPath, chosen);
    }

    anchors.fill: parent
    z: 908
    visible: opacity > 0.01
    opacity: open ? 1 : 0

    Behavior on opacity {
        Anim {
            type: Anim.DefaultEffects
        }
    }

    Rectangle {
        anchors.fill: parent
        color: Qt.alpha(Colours.palette.m3scrim, 0.48)

        MouseArea {
            anchors.fill: parent
            onClicked: root.open = false
        }
    }

    Elevation {
        id: cardRoot

        anchors.centerIn: parent
        width: Math.min(parent.width - Tokens.padding.extraLarge * 2, Tokens.dp(440))
        height: col.implicitHeight + Tokens.padding.largeIncreased * 2
        radius: Tokens.rounding.extraLarge
        level: 4
        scale: root.open ? 1 : 0.94

        Behavior on scale {
            Anim {
                type: Anim.FastSpatial
            }
        }

        Behavior on height {
            Anim {
                type: Anim.FastSpatial
            }
        }

        MouseArea {
            anchors.fill: parent
        }

        StyledRect {
            anchors.fill: parent
            radius: parent.radius
            color: Colours.palette.m3surfaceContainerHigh

            ColumnLayout {
                id: col

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: Tokens.padding.largeIncreased
                spacing: Tokens.spacing.medium

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    StyledText {
                        Layout.fillWidth: true
                        text: Tr.empty + Tr.tr("bookmark_icon_dialog_title")
                        font: Tokens.font.headline.small
                        color: Colours.palette.m3onSurface
                        elide: Text.ElideRight
                    }

                    StyledText {
                        Layout.fillWidth: true
                        text: root.bookmarkLabel
                        font: Tokens.font.body.small
                        color: Colours.palette.m3onSurfaceVariant
                        elide: Text.ElideMiddle
                    }
                }

                // Default letter option
                StyledRect {
                    readonly property bool isSelected: root.selectedIcon.length === 0

                    Layout.fillWidth: true
                    implicitHeight: Tokens.dp(48)
                    radius: Tokens.rounding.large
                    color: isSelected
                        ? Colours.palette.m3primaryContainer
                        : Colours.layer(Colours.palette.m3surfaceContainer, 2)

                    Behavior on color {
                        CAnim {}
                    }

                    StateLayer {
                        radius: parent.radius
                        color: parent.isSelected ? Colours.palette.m3onPrimaryContainer : Colours.palette.m3onSurface
                        onClicked: root.selectedIcon = ""
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Tokens.padding.small
                        anchors.rightMargin: Tokens.padding.medium
                        spacing: Tokens.spacing.medium

                        StyledRect {
                            Layout.alignment: Qt.AlignVCenter
                            implicitWidth: Tokens.dp(32)
                            implicitHeight: Tokens.dp(32)
                            radius: Tokens.rounding.full
                            color: parent.parent.isSelected
                                ? Colours.palette.m3primary
                                : Colours.palette.m3secondaryContainer

                            MaterialIcon {
                                anchors.centerIn: parent
                                visible: root._previewShowBookmark
                                opacity: root._previewAnimOpacity
                                scale: root._previewAnimScale
                                text: "bookmark"
                                fill: 1
                                grade: 25
                                fontStyle: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                                color: parent.parent.parent.isSelected
                                    ? Colours.palette.m3onPrimary
                                    : Colours.palette.m3onSecondaryContainer
                            }

                            FontMetrics {
                                id: previewLetterFm
                                font: previewLetterLbl.font
                            }

                            TextMetrics {
                                id: previewLetterTm
                                font: previewLetterLbl.font
                                text: previewLetterLbl.text
                            }

                            StyledText {
                                id: previewLetterLbl

                                anchors.centerIn: parent
                                anchors.horizontalCenterOffset: (width > 0 && previewLetterTm.tightBoundingRect.width > 0)
                                    ? Math.round(width / 2 - (previewLetterTm.tightBoundingRect.x + previewLetterTm.tightBoundingRect.width / 2)) : 0
                                anchors.verticalCenterOffset: (height > 0 && previewLetterTm.tightBoundingRect.height > 0)
                                    ? Math.round(height / 2 - (previewLetterFm.ascent + previewLetterTm.tightBoundingRect.y + previewLetterTm.tightBoundingRect.height / 2)) : 0
                                visible: !root._previewShowBookmark
                                opacity: root._previewAnimOpacity
                                scale: root._previewAnimScale
                                text: {
                                    const s = String(root.bookmarkLabel || "").trim();
                                    return s.length > 0 ? s.charAt(0).toUpperCase() : "•";
                                }
                                font: Tokens.font.badge(16 * Tokens.uiScale)
                                color: parent.parent.parent.isSelected
                                    ? Colours.palette.m3onPrimary
                                    : Colours.palette.m3onSecondaryContainer
                            }
                        }

                        StyledText {
                            Layout.fillWidth: true
                            text: Tr.empty + Tr.tr("bookmark_icon_letter")
                            font: Tokens.font.body.medium
                            color: parent.parent.isSelected
                                ? Colours.palette.m3onPrimaryContainer
                                : Colours.palette.m3onSurface
                            elide: Text.ElideRight
                        }
                    }
                }

                // Material Symbols grid
                GridLayout {
                    Layout.fillWidth: true
                    columns: 8
                    rowSpacing: Tokens.spacing.extraSmall
                    columnSpacing: Tokens.spacing.extraSmall

                    Repeater {
                        model: root.iconChoices

                        delegate: StyledRect {
                            id: iconTile

                            required property string modelData
                            readonly property bool isSelected: root.selectedIcon === modelData

                            Layout.fillWidth: true
                            implicitHeight: Tokens.dp(42)
                            radius: Tokens.rounding.medium
                            color: isSelected
                                ? Colours.palette.m3primaryContainer
                                : Colours.layer(Colours.palette.m3surfaceContainer, 2)

                            Behavior on color {
                                CAnim {}
                            }

                            StateLayer {
                                radius: parent.radius
                                color: iconTile.isSelected ? Colours.palette.m3onPrimaryContainer : Colours.palette.m3onSurface
                                onClicked: root.selectedIcon = iconTile.modelData
                            }

                            MaterialIcon {
                                anchors.centerIn: parent
                                text: iconTile.modelData
                                fill: 1
                                grade: 25
                                fontStyle: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                                color: iconTile.isSelected
                                    ? Colours.palette.m3onPrimaryContainer
                                    : Colours.palette.m3onSurfaceVariant
                            }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: Tokens.spacing.extraSmall
                    spacing: Tokens.spacing.small

                    Item { Layout.fillWidth: true }

                    TextButton {
                        text: Tr.empty + Tr.tr("btn_cancel")
                        type: TextButton.Text
                        isRound: true
                        onClicked: root.open = false
                    }

                    TextButton {
                        text: Tr.empty + Tr.tr("btn_save")
                        type: TextButton.Filled
                        isRound: true
                        onClicked: root.submit()
                    }
                }
            }
        }
    }
}
