pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nest.Core
import Nest.Components

Item {
    id: root

    property real topRightReserve: 0
    property bool showBackButton: true
    property PlacesModel placesModel: null

    readonly property var editableDrives: root.placesModel ? (root.placesModel.editableDrives || []) : []
    readonly property var addableDrives: root.placesModel ? (root.placesModel.addableDrives || []) : []

    readonly property var missingPlaces: {
        const all = AppController.availableSidebarPlaces();
        const cur = AppController.sidebarPlacesConfig;
        const present = {};
        for (let i = 0; i < cur.length; ++i)
            present[cur[i].id] = true;
        return all.filter(p => !present[p.id]);
    }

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
                text: Tr.empty + Tr.tr("settings_sidebar_places")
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
                spacing: Tokens.spacing.extraSmall / 2

                SelectRow {
                    id: btnPosRow

                    first: true
                    menuOnTop: false
                    label: Tr.empty + Tr.tr("settings_btn_pos")
                    subtext: ""
                    menuItems: [
                        MenuItem { id: btnPosTopItem; value: "top"; text: Tr.empty + Tr.tr("settings_btn_pos_top"); activeIcon: "vertical_align_top"; icon: AppController.sidebarSettingsPosition === "top" ? "check" : "" },
                        MenuItem { id: btnPosBottomItem; value: "bottom"; text: Tr.empty + Tr.tr("settings_btn_pos_bottom"); activeIcon: "vertical_align_bottom"; icon: AppController.sidebarSettingsPosition !== "top" ? "check" : "" }
                    ]
                    onSelected: item => {
                        if (item && item.value !== undefined)
                            AppController.sidebarSettingsPosition = String(item.value);
                    }

                    Binding {
                        target: btnPosRow
                        property: "active"
                        value: AppController.sidebarSettingsPosition === "top" ? btnPosTopItem : btnPosBottomItem
                    }
                }

                SelectRow {
                    id: sidebarModeRow

                    last: true
                    menuOnTop: false
                    Layout.bottomMargin: Tokens.spacing.medium
                    label: Tr.empty + Tr.tr("settings_sidebar_mode")
                    subtext: Tr.empty + Tr.tr("settings_sidebar_mode_sub")
                    menuItems: [
                        MenuItem { id: sbFixedItem; value: "fixed"; text: Tr.empty + Tr.tr("sidebar_mode_fixed"); activeIcon: "dock_to_left"; icon: AppController.sidebarMode !== "auto_hide" ? "check" : "" },
                        MenuItem { id: sbAutoHideItem; value: "auto_hide"; text: Tr.empty + Tr.tr("sidebar_mode_auto_hide"); activeIcon: "left_panel_close"; icon: AppController.sidebarMode === "auto_hide" ? "check" : "" }
                    ]
                    onSelected: item => {
                        if (item && item.value !== undefined)
                            AppController.sidebarMode = String(item.value);
                    }

                    Binding {
                        target: sidebarModeRow
                        property: "active"
                        value: AppController.sidebarMode === "auto_hide" ? sbAutoHideItem : sbFixedItem
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: Tokens.padding.small
                    Layout.bottomMargin: Tokens.spacing.extraSmall

                    StyledText {
                        text: Tr.empty + Tr.tr("places_visible_header")
                        color: Colours.palette.m3onSurfaceVariant
                        font: Tokens.font.label.medium
                        elide: Text.ElideRight
                    }

                    Item {
                        Layout.fillWidth: true
                    }
                }

                ListEditor {
                    id: placesEditor

                    z: 1
                    first: true
                    last: false
                    values: AppController.sidebarPlacesConfig
                    onItemMoved: (from, to) => AppController.moveSidebarPlace(from, to)
                    onItemRemoved: index => AppController.removeSidebarPlace(index)
                    onItemToggled: (index, checked) => AppController.setSidebarPlaceEnabled(index, checked)
                }

                RowButton {
                    last: true
                    Layout.bottomMargin: Tokens.spacing.medium
                    icon: "add"
                    text: Tr.empty + Tr.tr("places_add_entry")
                    subtext: root.missingPlaces.length === 0 ? (Tr.empty + Tr.tr("places_all_added")) : ""
                    disabled: root.missingPlaces.length === 0
                    onClicked: addDlg.openDialog()
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: Tokens.padding.small
                    Layout.bottomMargin: Tokens.spacing.extraSmall

                    StyledText {
                        text: Tr.empty + Tr.tr("section_drives")
                        color: Colours.palette.m3onSurfaceVariant
                        font: Tokens.font.label.medium
                        elide: Text.ElideRight
                    }

                    Item {
                        Layout.fillWidth: true
                    }
                }

                SelectRow {
                    id: driveSpaceModeRow

                    first: true
                    last: false
                    menuOnTop: false
                    label: Tr.empty + Tr.tr("settings_drive_space_mode")
                    subtext: ""
                    menuItems: [
                        MenuItem { id: dsmUsedItem; value: "used"; text: Tr.empty + Tr.tr("drive_space_used"); activeIcon: "data_usage"; icon: AppController.driveSpaceMode !== "free" ? "check" : "" },
                        MenuItem { id: dsmFreeItem; value: "free"; text: Tr.empty + Tr.tr("drive_space_free"); activeIcon: "storage"; icon: AppController.driveSpaceMode === "free" ? "check" : "" }
                    ]
                    onSelected: item => {
                        if (item && item.value !== undefined)
                            AppController.driveSpaceMode = String(item.value);
                    }

                    Binding {
                        target: driveSpaceModeRow
                        property: "active"
                        value: AppController.driveSpaceMode === "free" ? dsmFreeItem : dsmUsedItem
                    }
                }

                ListEditor {
                    id: drivesEditor

                    z: 1
                    first: false
                    last: false
                    values: root.editableDrives
                    onItemMoved: (from, to) => {
                        if (root.placesModel)
                            root.placesModel.moveEditableDrive(from, to);
                    }
                    onItemRemoved: index => {
                        const arr = root.editableDrives;
                        if (index >= 0 && index < arr.length)
                            AppController.removeSidebarDrive(String(arr[index].id || ""));
                    }
                    onItemToggled: (index, checked) => {
                        const arr = root.editableDrives;
                        if (index >= 0 && index < arr.length)
                            AppController.setDriveEnabled(String(arr[index].id || ""), checked);
                    }
                }

                RowButton {
                    last: true
                    icon: "add"
                    text: Tr.empty + Tr.tr("drives_add_entry")
                    subtext: root.addableDrives.length === 0 ? (Tr.empty + Tr.tr("drives_all_added")) : ""
                    disabled: root.addableDrives.length === 0
                    onClicked: addDriveDlg.openDialog()
                }
            }
        }
    }

    // M3E Add Sidebar Folder Selection Dialog (matching Caelestia DialogSelectButton)
    Item {
        id: addDlg

        property bool open: false
        property string selectedId: ""

        function openDialog(): void {
            const m = root.missingPlaces;
            selectedId = m.length > 0 ? String(m[0].id) : "";
            open = true;
        }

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
                onClicked: addDlg.open = false
            }
        }

        Elevation {
            anchors.centerIn: parent
            width: Math.min(parent.width - Tokens.padding.extraLarge * 2, Tokens.dp(400))
            height: Math.min(parent.height - Tokens.padding.extraLarge * 2, dlgLayout.implicitHeight + Tokens.padding.largeIncreased * 2)
            radius: Tokens.rounding.extraLarge
            level: 4
            scale: addDlg.open ? 1 : 0.94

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
                    id: dlgLayout

                    anchors.fill: parent
                    anchors.margins: Tokens.padding.largeIncreased
                    spacing: Tokens.spacing.medium

                    StyledText {
                        Layout.fillWidth: true
                        text: Tr.empty + Tr.tr("places_add_title")
                        font: Tokens.font.title.medium
                        elide: Text.ElideRight
                    }

                    VerticalFadeListView {
                        id: pickList

                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(Tokens.dp(320), contentHeight + Tokens.padding.small * 2)
                        topMargin: Tokens.padding.small
                        bottomMargin: Tokens.padding.small
                        spacing: 2
                        clip: true
                        model: root.missingPlaces

                        SmoothWheelHandler {
                            flickable: pickList
                            stepPx: 120
                        }

                        delegate: StyledRect {
                            id: pickRow

                            required property var modelData
                            readonly property bool selected: addDlg.selectedId === String(modelData.id)

                            anchors.left: ListView.view.contentItem.left
                            anchors.right: ListView.view.contentItem.right
                            anchors.margins: 1
                            implicitHeight: Tokens.dp(48)
                            radius: stateLayer.pressed ? Tokens.rounding.extraSmall : selected ? Tokens.rounding.largeIncreased : Tokens.rounding.medium
                            color: Qt.alpha(Colours.palette.m3tertiaryContainer, selected ? 1 : 0)

                            Behavior on radius {
                                Anim {
                                    type: Anim.SlowEffects
                                }
                            }

                            StateLayer {
                                id: stateLayer

                                onClicked: addDlg.selectedId = String(pickRow.modelData.id)
                                onDoubleClicked: {
                                    addDlg.selectedId = String(pickRow.modelData.id);
                                    AppController.addSidebarPlace(addDlg.selectedId);
                                    addDlg.open = false;
                                }
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: Tokens.padding.large
                                anchors.rightMargin: Tokens.padding.large
                                spacing: Tokens.spacing.medium

                                MaterialIcon {
                                    text: String(pickRow.modelData.icon || "folder")
                                    fill: 1
                                    fontStyle: Tokens.font.icon.medium
                                    color: pickRow.selected ? Colours.palette.m3onTertiaryContainer : Colours.palette.m3primary
                                }

                                StyledText {
                                    Layout.fillWidth: true
                                    text: String(pickRow.modelData.label || "")
                                    color: pickRow.selected ? Colours.palette.m3onTertiaryContainer : Colours.palette.m3onSurface
                                    elide: Text.ElideRight
                                }

                                MaterialIcon {
                                    text: "check"
                                    fontStyle: Tokens.font.icon.medium
                                    color: Colours.palette.m3onTertiaryContainer
                                    opacity: pickRow.selected ? 1 : 0

                                    Behavior on opacity {
                                        Anim {
                                            type: Anim.SlowEffects
                                        }
                                    }
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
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
                            onClicked: addDlg.open = false
                        }

                        TextButton {
                            text: Tr.empty + Tr.tr("places_add_btn")
                            type: TextButton.Filled
                            isRound: true
                            horizontalPadding: Tokens.padding.large
                            verticalPadding: Tokens.padding.small
                            disabled: addDlg.selectedId.length === 0
                            onClicked: {
                                if (addDlg.selectedId.length > 0)
                                    AppController.addSidebarPlace(addDlg.selectedId);
                                addDlg.open = false;
                            }
                        }
                    }
                }
            }
        }
    }

    // M3E Add Sidebar Device / Hidden Partition Dialog
    Item {
        id: addDriveDlg

        property bool open: false
        property string selectedId: ""
        property bool selectedIsAutoHidden: false

        function openDialog(): void {
            const m = root.addableDrives;
            selectedId = m.length > 0 ? String(m[0].id) : "";
            selectedIsAutoHidden = m.length > 0 ? Boolean(m[0].isAutoHidden) : false;
            open = true;
        }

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
                onClicked: addDriveDlg.open = false
            }
        }

        Elevation {
            anchors.centerIn: parent
            width: Math.min(parent.width - Tokens.padding.extraLarge * 2, Tokens.dp(420))
            height: Math.min(parent.height - Tokens.padding.extraLarge * 2, drvDlgLayout.implicitHeight + Tokens.padding.largeIncreased * 2)
            radius: Tokens.rounding.extraLarge
            level: 4
            scale: addDriveDlg.open ? 1 : 0.94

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
                    id: drvDlgLayout

                    anchors.fill: parent
                    anchors.margins: Tokens.padding.largeIncreased
                    spacing: Tokens.spacing.medium

                    StyledText {
                        Layout.fillWidth: true
                        text: Tr.empty + Tr.tr("drives_add_title")
                        font: Tokens.font.title.medium
                        elide: Text.ElideRight
                    }

                    VerticalFadeListView {
                        id: drvPickList

                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(Tokens.dp(320), contentHeight + Tokens.padding.small * 2)
                        topMargin: Tokens.padding.small
                        bottomMargin: Tokens.padding.small
                        spacing: 2
                        clip: true
                        model: root.addableDrives

                        SmoothWheelHandler {
                            flickable: drvPickList
                            stepPx: 120
                        }

                        delegate: StyledRect {
                            id: drvPickRow

                            required property var modelData
                            readonly property bool selected: addDriveDlg.selectedId === String(modelData.id)

                            anchors.left: ListView.view.contentItem.left
                            anchors.right: ListView.view.contentItem.right
                            anchors.margins: 1
                            implicitHeight: Tokens.dp(52)
                            radius: drvPickState.pressed ? Tokens.rounding.extraSmall : selected ? Tokens.rounding.largeIncreased : Tokens.rounding.medium
                            color: Qt.alpha(Colours.palette.m3tertiaryContainer, selected ? 1 : 0)

                            Behavior on radius {
                                Anim {
                                    type: Anim.SlowEffects
                                }
                            }

                            StateLayer {
                                id: drvPickState

                                onClicked: {
                                    addDriveDlg.selectedId = String(drvPickRow.modelData.id);
                                    addDriveDlg.selectedIsAutoHidden = Boolean(drvPickRow.modelData.isAutoHidden);
                                }
                                onDoubleClicked: {
                                    addDriveDlg.selectedId = String(drvPickRow.modelData.id);
                                    addDriveDlg.selectedIsAutoHidden = Boolean(drvPickRow.modelData.isAutoHidden);
                                    AppController.addSidebarDrive(addDriveDlg.selectedId, addDriveDlg.selectedIsAutoHidden);
                                    addDriveDlg.open = false;
                                }
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: Tokens.padding.large
                                anchors.rightMargin: Tokens.padding.large
                                spacing: Tokens.spacing.medium

                                MaterialIcon {
                                    text: String(drvPickRow.modelData.icon || "hard_drive")
                                    fill: 1
                                    fontStyle: Tokens.font.icon.medium
                                    color: drvPickRow.selected ? Colours.palette.m3onTertiaryContainer : Colours.palette.m3primary
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 0

                                    StyledText {
                                        Layout.fillWidth: true
                                        text: String(drvPickRow.modelData.label || "")
                                        color: drvPickRow.selected ? Colours.palette.m3onTertiaryContainer : Colours.palette.m3onSurface
                                        elide: Text.ElideRight
                                    }

                                    StyledText {
                                        Layout.fillWidth: true
                                        visible: text.length > 0
                                        text: {
                                            const sub = String(drvPickRow.modelData.subtitle || "");
                                            const badge = Boolean(drvPickRow.modelData.isAutoHidden) ? (Tr.empty + Tr.tr("drives_hidden_badge")) : "";
                                            if (sub && badge)
                                                return sub + " · " + badge;
                                            return sub || badge;
                                        }
                                        font: Tokens.font.label.small
                                        color: drvPickRow.selected ? Colours.palette.m3onTertiaryContainer : Colours.palette.m3onSurfaceVariant
                                        elide: Text.ElideRight
                                    }
                                }

                                MaterialIcon {
                                    text: "check"
                                    fontStyle: Tokens.font.icon.medium
                                    color: Colours.palette.m3onTertiaryContainer
                                    opacity: drvPickRow.selected ? 1 : 0

                                    Behavior on opacity {
                                        Anim {
                                            type: Anim.SlowEffects
                                        }
                                    }
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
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
                            onClicked: addDriveDlg.open = false
                        }

                        TextButton {
                            text: Tr.empty + Tr.tr("places_add_btn")
                            type: TextButton.Filled
                            isRound: true
                            horizontalPadding: Tokens.padding.large
                            verticalPadding: Tokens.padding.small
                            disabled: addDriveDlg.selectedId.length === 0
                            onClicked: {
                                if (addDriveDlg.selectedId.length > 0)
                                    AppController.addSidebarDrive(addDriveDlg.selectedId, addDriveDlg.selectedIsAutoHidden);
                                addDriveDlg.open = false;
                            }
                        }
                    }
                }
            }
        }
    }
}
