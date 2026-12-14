pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nest.Core
import Nest.Components

Item {
    id: root

    required property PlacesModel placesModel

    property bool open: false
    property string imagePath: ""
    property var targets: []
    property int selectedTargetIdx: -1

    signal writeRequested(string imagePath, string blockObjPath, string driveName)

    readonly property var selectedTarget: (selectedTargetIdx >= 0 && selectedTargetIdx < targets.length)
        ? targets[selectedTargetIdx] : null

    function refreshTargets(): void {
        if (!placesModel) {
            targets = [];
            selectedTargetIdx = -1;
            return;
        }
        const prevPath = selectedTarget ? String(selectedTarget.blockObjPath || "") : "";
        const list = placesModel.removableWriteTargets() || [];
        targets = list;
        if (list.length === 0) {
            selectedTargetIdx = -1;
            return;
        }
        if (prevPath.length > 0) {
            for (let i = 0; i < list.length; ++i) {
                if (String(list[i].blockObjPath || "") === prevPath) {
                    selectedTargetIdx = i;
                    return;
                }
            }
        }
        selectedTargetIdx = 0;
    }

    function openForImage(path: string): void {
        if (!path)
            return;
        imagePath = path;
        refreshTargets();
        open = true;
    }

    function submit(): void {
        if (!selectedTarget || !imagePath || !placesModel)
            return;
        const obj = String(selectedTarget.blockObjPath || "");
        const dname = String(selectedTarget.name || selectedTarget.devicePath || "");
        const img = imagePath;
        if (!obj)
            return;
        open = false;
        writeRequested(img, obj, dname);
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
        width: Math.min(parent.width - Tokens.padding.extraLarge * 2, Tokens.dp(460))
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
            border.width: 1
            border.color: Qt.alpha(Colours.palette.m3outlineVariant, 0.25)

            ColumnLayout {
                id: col

                anchors.fill: parent
                anchors.margins: Tokens.padding.largeIncreased
                spacing: Tokens.spacing.medium

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Tokens.spacing.medium

                    StyledRect {
                        Layout.preferredWidth: Tokens.dp(42)
                        Layout.preferredHeight: Tokens.dp(42)
                        radius: Tokens.rounding.medium
                        color: Colours.palette.m3primaryContainer

                        MaterialIcon {
                            anchors.centerIn: parent
                            text: "system_update_alt"
                            fill: 1
                            fontStyle: Tokens.font.icon.medium
                            color: Colours.palette.m3onPrimaryContainer
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        StyledText {
                            Layout.fillWidth: true
                            text: Tr.empty + Tr.tr("write_image_title")
                            font: Tokens.font.title.medium
                            elide: Text.ElideRight
                        }

                        StyledText {
                            Layout.fillWidth: true
                            text: root.imagePath ? (root.imagePath.split("/").pop() || root.imagePath) : ""
                            font: Tokens.font.body.small
                            color: Colours.palette.m3onSurfaceVariant
                            elide: Text.ElideMiddle
                        }
                    }

                    IconButton {
                        icon: "refresh"
                        type: IconButton.Text
                        isRound: true
                        onClicked: root.refreshTargets()
                    }
                }

                // Target drives list
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    StyledText {
                        Layout.fillWidth: true
                        Layout.bottomMargin: Tokens.spacing.extraSmall
                        text: Tr.empty + Tr.tr("write_image_target")
                        font: Tokens.font.label.medium
                        color: Colours.palette.m3onSurfaceVariant
                    }

                    StyledRect {
                        visible: root.targets.length === 0
                        Layout.fillWidth: true
                        implicitHeight: Tokens.dp(54)
                        radius: Tokens.rounding.large
                        color: Colours.layer(Colours.palette.m3surfaceContainer, 1)

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Tokens.padding.medium
                            anchors.rightMargin: Tokens.padding.medium
                            spacing: Tokens.spacing.small

                            MaterialIcon {
                                text: "usb_off"
                                fontStyle: Tokens.font.icon.small
                                color: Colours.palette.m3onSurfaceVariant
                            }

                            StyledText {
                                Layout.fillWidth: true
                                text: Tr.empty + Tr.tr("write_image_no_drives")
                                font: Tokens.font.body.small
                                color: Colours.palette.m3onSurfaceVariant
                                elide: Text.ElideRight
                            }
                        }
                    }

                    Repeater {
                        model: root.targets

                        StyledRect {
                            id: drvCard

                            required property var modelData
                            required property int index

                            readonly property bool isSelected: index === root.selectedTargetIdx
                            readonly property bool isFirst: index === 0
                            readonly property bool isLast: index === root.targets.length - 1

                            Layout.fillWidth: true
                            implicitHeight: Tokens.dp(54)
                            color: isSelected
                                ? Colours.palette.m3secondaryContainer
                                : Colours.layer(Colours.palette.m3surfaceContainer, 1)

                            topLeftRadius: isFirst ? Tokens.rounding.large : Tokens.rounding.extraSmall
                            topRightRadius: isFirst ? Tokens.rounding.large : Tokens.rounding.extraSmall
                            bottomLeftRadius: isLast ? Tokens.rounding.large : Tokens.rounding.extraSmall
                            bottomRightRadius: isLast ? Tokens.rounding.large : Tokens.rounding.extraSmall

                            StateLayer {
                                anchors.fill: parent
                                topLeftRadius: parent.topLeftRadius
                                topRightRadius: parent.topRightRadius
                                bottomLeftRadius: parent.bottomLeftRadius
                                bottomRightRadius: parent.bottomRightRadius
                                color: drvCard.isSelected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface
                                onClicked: root.selectedTargetIdx = drvCard.index
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: Tokens.padding.medium
                                anchors.rightMargin: Tokens.padding.medium
                                spacing: Tokens.spacing.medium

                                MaterialIcon {
                                    text: "usb"
                                    fill: drvCard.isSelected ? 1 : 0
                                    fontStyle: Tokens.font.icon.medium
                                    color: drvCard.isSelected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurfaceVariant
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1

                                    StyledText {
                                        Layout.fillWidth: true
                                        text: String(drvCard.modelData.name || drvCard.modelData.devicePath || "")
                                        font: Tokens.font.body.medium
                                        color: drvCard.isSelected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface
                                        elide: Text.ElideRight
                                    }

                                    StyledText {
                                        Layout.fillWidth: true
                                        text: String(drvCard.modelData.devicePath || "") + " • " + String(drvCard.modelData.formattedSize || "")
                                        font: Tokens.font.body.small
                                        color: drvCard.isSelected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurfaceVariant
                                        elide: Text.ElideRight
                                    }
                                }

                                MaterialIcon {
                                    visible: drvCard.isSelected
                                    text: "check_circle"
                                    fill: 1
                                    fontStyle: Tokens.font.icon.small
                                    color: Colours.palette.m3primary
                                }
                            }
                        }
                    }
                }

                // Footer action buttons
                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: Tokens.spacing.extraSmall
                    spacing: Tokens.spacing.small

                    Item {
                        Layout.fillWidth: true
                    }

                    TextButton {
                        text: Tr.empty + Tr.tr("btn_cancel")
                        type: TextButton.Text
                        isRound: true
                        horizontalPadding: Tokens.padding.large
                        verticalPadding: Tokens.padding.small
                        onClicked: root.open = false
                    }

                    TextButton {
                        enabled: root.selectedTarget !== null
                        text: Tr.empty + Tr.tr("write_image_start")
                        type: TextButton.Filled
                        isRound: true
                        horizontalPadding: Tokens.padding.large
                        verticalPadding: Tokens.padding.small
                        onClicked: root.submit()
                    }
                }
            }
        }
    }
}
