pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nest.Core
import Nest.Components

Item {
    id: root

    property bool open: false
    property var driveData: null
    property string selectedFs: "vfat"
    property bool fullErase: false

    signal formatRequested(string dbusObjectPath, string driveName, string fsType, string label, bool fullErase)

    function openForDrive(drv: var): void {
        if (!drv || !drv.dbusObjectPath)
            return;
        driveData = drv;
        selectedFs = "vfat";
        fullErase = false;
        labelField.text = String(drv.name || "");
        for (let i = 0; i < fsMenuItems.length; ++i) {
            if (fsMenuItems[i])
                fsMenuItems[i].icon = (String(fsMenuItems[i].value) === selectedFs) ? "check" : "";
        }
        open = true;
        Qt.callLater(() => {
            labelField.forceActiveFocus();
            labelField.selectAll();
        });
    }

    function submit(): void {
        if (!driveData || !driveData.dbusObjectPath)
            return;
        const obj = String(driveData.dbusObjectPath);
        const dname = String(driveData.name || "");
        const fs = selectedFs;
        const lbl = labelField.text.trim();
        const erase = fullErase;
        open = false;
        formatRequested(obj, dname, fs, lbl, erase);
    }

    readonly property var fsMenuItems: [
        fsFatItem,
        fsExfatItem,
        fsExt4Item,
        fsNtfsItem
    ]

    MenuItem { id: fsFatItem; value: "vfat"; text: "FAT32"; activeIcon: "storage"; icon: "check" }
    MenuItem { id: fsExfatItem; value: "exfat"; text: "exFAT"; activeIcon: "storage"; icon: "" }
    MenuItem { id: fsExt4Item; value: "ext4"; text: "ext4 (Linux)"; activeIcon: "storage"; icon: "" }
    MenuItem { id: fsNtfsItem; value: "ntfs"; text: "NTFS"; activeIcon: "storage"; icon: "" }

    anchors.fill: parent
    z: 910
    visible: opacity > 0.01
    opacity: open ? 1 : 0

    Behavior on opacity {
        Anim {
            type: Anim.DefaultEffects
        }
    }

    Rectangle {
        anchors.fill: parent
        color: Qt.alpha(Colours.palette.m3scrim, 0.45)

        MouseArea {
            anchors.fill: parent
            onClicked: root.open = false
        }
    }

    Elevation {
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

                StyledText {
                    Layout.fillWidth: true
                    text: Tr.empty + Tr.tr("dlg_format_title")
                    font: Tokens.font.title.medium
                }

                StyledText {
                    Layout.fillWidth: true
                    text: root.driveData
                        ? (String(root.driveData.name || "") + " (" + String(root.driveData.devicePath || "") + ")")
                        : ""
                    font: Tokens.font.body.small
                    color: Colours.palette.m3onSurfaceVariant
                    elide: Text.ElideMiddle
                }

                StyledTextField {
                    id: labelField

                    Layout.fillWidth: true
                    Layout.topMargin: Tokens.dp(4)
                    implicitHeight: Tokens.dp(46)
                    placeholderText: Tr.empty + Tr.tr("dlg_format_label")
                    onAccepted: root.submit()
                    Keys.onEscapePressed: root.open = false
                }

                SelectRow {
                    id: fsSelect

                    flat: true
                    menuOnTop: false
                    label: Tr.empty + Tr.tr("dlg_format_fs")
                    fallbackIcon: "storage"
                    fallbackText: root.selectedFs === "vfat" ? "FAT32" : root.selectedFs
                    menuItems: root.fsMenuItems
                    onSelected: item => {
                        if (item && item.value !== undefined) {
                            root.selectedFs = String(item.value);
                            for (let i = 0; i < root.fsMenuItems.length; ++i) {
                                const mi = root.fsMenuItems[i];
                                if (mi)
                                    mi.icon = (String(mi.value) === root.selectedFs) ? "check" : "";
                            }
                        }
                    }

                    Binding {
                        target: fsSelect
                        property: "active"
                        value: {
                            switch (root.selectedFs) {
                            case "exfat": return fsExfatItem;
                            case "ext4": return fsExt4Item;
                            case "ntfs": return fsNtfsItem;
                            default: return fsFatItem;
                            }
                        }
                    }
                }

                ToggleRow {
                    id: eraseToggle

                    flat: true
                    text: Tr.empty + Tr.tr("dlg_format_erase")
                    subtext: Tr.empty + Tr.tr("dlg_format_erase_sub")
                    onToggled: root.fullErase = checked

                    Binding {
                        target: eraseToggle
                        property: "checked"
                        value: root.fullErase
                    }
                }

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
                        text: Tr.empty + Tr.tr("btn_format")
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
