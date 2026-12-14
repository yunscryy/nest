pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import Nest.Core
import Nest.Components

ColumnLayout {
    id: root

    required property Window win
    required property TabModel tabModel
    required property PlacesModel placesModel
    required property FileOpsManager fileOps
    property var dragController: null
    property bool compact: false
    property bool settingsActive: false
    property bool showSettings: true
    property bool hideTrash: false
    property int placeDragFrom: -1
    property int placeDragTo: -1
    property real placeDragOffsetY: 0
    property bool placeDragging: false
    property int bmDragFrom: -1
    property int bmDragTo: -1
    property real bmDragOffsetY: 0
    property bool bmDragging: false
    property bool _readyForAnim: false

    readonly property var visiblePlaces: {
        const list = root.placesModel ? (root.placesModel.places || []) : [];
        if (!root.hideTrash)
            return list;
        return list.filter(it => it && it.id !== "trash" && it.path !== "trash:///");
    }

    onVisiblePlacesChanged: syncPlacesModel()
    Component.onCompleted: {
        syncPlacesModel();
        syncBookmarksModel();
        syncDrivesModel();
        Qt.callLater(() => root._readyForAnim = true);
    }

    Connections {
        target: root.placesModel
        function onBookmarksChanged(): void { root.syncBookmarksModel(); }
        function onDrivesChanged(): void { root.syncDrivesModel(); }
        function onPlacesChanged(): void { root.syncPlacesModel(); }
    }

    ListModel { id: placesListModel }
    ListModel { id: bookmarksListModel }
    ListModel { id: drivesListModel }

    function syncListModel(lm: ListModel, srcArr: var, mapFn: var): void {
        const items = [];
        const seen = {};
        const arr = srcArr || [];
        for (let idx = 0; idx < arr.length; ++idx) {
            if (!arr[idx])
                continue;
            const mapped = mapFn(arr[idx], idx);
            let k = String(mapped.itemKey || "");
            if (seen[k])
                k = k + "#" + idx;
            seen[k] = true;
            mapped.itemKey = k;
            items.push(mapped);
        }
        const wantKeys = {};
        for (let i = 0; i < items.length; ++i)
            wantKeys[items[i].itemKey] = true;
        for (let i = lm.count - 1; i >= 0; --i) {
            if (!wantKeys[lm.get(i).itemKey])
                lm.remove(i, 1);
        }
        for (let i = 0; i < items.length; ++i) {
            const row = items[i];
            const k = row.itemKey;
            let curIdx = -1;
            for (let j = i; j < lm.count; ++j) {
                if (lm.get(j).itemKey === k) {
                    curIdx = j;
                    break;
                }
            }
            if (curIdx < 0) {
                lm.insert(i, row);
            } else {
                if (curIdx !== i)
                    lm.move(curIdx, i, 1);
                lm.set(i, row);
            }
        }
    }

    function syncPlacesModel(): void {
        syncListModel(placesListModel, root.visiblePlaces, (it, idx) => ({
            itemKey: String(it.id || it.path || idx),
            placeId: String(it.id || ""),
            label: String(it.label || ""),
            path: String(it.path || ""),
            icon: String(it.icon || "folder"),
            badgeCount: Number(it.badgeCount || 0)
        }));
    }

    function syncBookmarksModel(): void {
        const arr = root.placesModel ? (root.placesModel.bookmarks || []) : [];
        syncListModel(bookmarksListModel, arr, (it, idx) => ({
            itemKey: String(it.path || idx),
            label: String(it.label || ""),
            path: String(it.path || "")
        }));
    }

    function syncDrivesModel(): void {
        const arr = root.placesModel ? (root.placesModel.drives || []) : [];
        syncListModel(drivesListModel, arr, (it, idx) => ({
            itemKey: String(it.dbusObjectPath || it.devicePath || it.mountPoint || it.name || idx),
            name: String(it.name || ""),
            mountPoint: String(it.mountPoint || ""),
            devicePath: String(it.devicePath || ""),
            dbusObjectPath: String(it.dbusObjectPath || ""),
            driveObjectPath: String(it.driveObjectPath || ""),
            cryptoBackingPath: String(it.cryptoBackingPath || ""),
            isMounted: Boolean(it.isMounted),
            isRemovable: Boolean(it.isRemovable),
            isPhone: Boolean(it.isPhone),
            isUsbOrCard: Boolean(it.isUsbOrCard),
            isLoop: Boolean(it.isLoop),
            isReadOnly: Boolean(it.isReadOnly),
            ejectable: Boolean(it.ejectable),
            canPowerOff: Boolean(it.canPowerOff),
            encrypted: Boolean(it.encrypted),
            locked: Boolean(it.locked),
            bytesTotal: Number(it.bytesTotal || 0),
            bytesUsed: Number(it.bytesUsed || 0),
            usageRatio: Number(it.usageRatio || 0),
            formattedUsage: String(it.formattedUsage || ""),
            icon: String(it.icon || "hard_drive")
        }));
    }

    signal placeContextRequested(real winX, real winY, var placeData)
    signal bookmarkContextRequested(real winX, real winY, string path, string label)
    signal driveContextRequested(real winX, real winY, var driveData)
    signal emptyContextRequested(real winX, real winY)
    signal unlockDriveRequested(var driveData)
    signal ejectDriveRequested(var driveData)
    signal unmountDriveRequested(var driveData)
    signal navigateRequested(string path)
    signal addTabRequested(string path)
    signal settingsClicked()

    function hitTestListView(lv: ListView, modelArr: var, wx: real, wy: real, pathKey: string, labelKey: string, mountedOnly: bool): var {
        for (let i = 0; i < lv.count; ++i) {
            const item = lv.itemAtIndex(i);
            const entry = modelArr && i < modelArr.length ? modelArr[i] : null;
            if (!item || !item.visible || !entry)
                continue;
            if (mountedOnly && !entry.isMounted)
                continue;
            const pt = item.mapFromItem(null, wx, wy);
            if (pt.x >= 0 && pt.y >= 0 && pt.x <= item.width && pt.y <= item.height) {
                const p = entry[pathKey] || "";
                if (p.length > 0 && p !== "recent:///")
                    return { path: p, label: entry[labelKey] || p };
            }
        }
        return null;
    }

    function hitTestDropTarget(wx: real, wy: real): var {
        const spt = scrollArea.mapFromItem(null, wx, wy);
        if (spt.x < 0 || spt.y < 0 || spt.x > scrollArea.width || spt.y > scrollArea.height)
            return null;
        return hitTestListView(placesList, root.visiblePlaces, wx, wy, "path", "label", false)
            || hitTestListView(bmList, root.placesModel.bookmarks, wx, wy, "path", "label", false)
            || hitTestListView(drvList, root.placesModel.drives, wx, wy, "mountPoint", "name", true);
    }

    function dropToTarget(drop: var, targetPath: string): void {
        if (!drop.hasUrls || !targetPath)
            return;
        const paths = AppController.urlsToLocalPaths(drop.urls);
        if (paths.length === 0)
            return;
        if (targetPath === "trash:///") {
            root.fileOps.trashFiles(paths);
        } else {
            const copyMode = drop.proposedAction === Qt.CopyAction;
            AppController.transferOrExtractPaths(paths, targetPath, root.fileOps, copyMode);
        }
    }

    spacing: Tokens.spacing.small

    component SettingsBtnCard: StyledRect {
        Layout.fillWidth: true
        implicitHeight: Tokens.dp(48)

        color: root.settingsActive ? Colours.palette.m3secondaryContainer : Colours.layer(Colours.palette.m3surfaceContainerHigh, 2)
        radius: settingsState.pressed ? Tokens.rounding.medium : (root.compact ? Math.round(height * 0.5) : Tokens.rounding.extraLarge)

        Behavior on radius {
            Anim {
                type: Anim.FastSpatial
            }
        }
        Behavior on color {
            CAnim {}
        }

        StateLayer {
            id: settingsState

            anchors.fill: parent
            radius: parent.radius
            color: root.settingsActive ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface
            onClicked: root.settingsClicked()
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: root.compact ? 0 : Tokens.padding.small
            anchors.rightMargin: root.compact ? 0 : Tokens.padding.medium
            spacing: root.compact ? 0 : Tokens.spacing.medium

            Item { Layout.fillWidth: true; visible: root.compact }

            StyledRect {
                Layout.alignment: Qt.AlignVCenter
                implicitWidth: Tokens.dp(32)
                implicitHeight: Tokens.dp(32)
                radius: Tokens.rounding.full
                color: root.settingsActive ? Colours.palette.m3primary : Colours.palette.m3secondaryContainer

                MaterialIcon {
                    anchors.centerIn: parent
                    text: "settings"
                    color: root.settingsActive ? Colours.palette.m3onPrimary : Colours.palette.m3onSecondaryContainer
                    fontStyle: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                    grade: 25
                    fill: 1
                }
            }

            Item { Layout.fillWidth: true; visible: root.compact }

            TextMetrics {
                id: settingsTxtMetrics
                font: Tokens.font.body.medium
                text: Tr.empty + Tr.tr("settings")
            }

            StyledText {
                visible: !root.compact
                Layout.fillWidth: true
                text: settingsTxtMetrics.text
                font: Tokens.font.body.medium
                color: root.settingsActive ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface
                elide: Text.ElideRight
            }

            MaterialIcon {
                visible: !root.compact && root.width >= (settingsTxtMetrics.width + Tokens.dp(106))
                text: "chevron_right"
                fontStyle: Tokens.font.icon.small
                color: root.settingsActive ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurfaceVariant
            }
        }
    }

    Item {
        id: sidebarBody

        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.topMargin: -Tokens.padding.small
        Layout.bottomMargin: -Tokens.padding.small

        MouseArea {
            id: emptySidebarMouse

            anchors.fill: parent
            z: -1
            acceptedButtons: Qt.RightButton
            onClicked: mouse => {
                if (mouse.button === Qt.RightButton) {
                    const pt = emptySidebarMouse.mapToItem(null, mouse.x, mouse.y);
                    root.emptyContextRequested(pt.x, pt.y);
                }
            }
        }

        VerticalFadeFlickable {
            id: scrollArea

            anchors.fill: parent
            topMargin: Tokens.padding.small
            bottomMargin: Tokens.padding.small
            contentHeight: navContent.implicitHeight

            SmoothWheelHandler {
                flickable: scrollArea
                stepPx: 120
            }

            TapHandler {
                onTapped: scrollArea.focus = true
            }

        ColumnLayout {
            id: navContent

            anchors.left: parent.left
            anchors.right: parent.right
            spacing: Tokens.spacing.extraSmall

            SettingsBtnCard {
                id: settingsCardTop

                visible: root.showSettings && AppController.sidebarSettingsPosition === "top"
            }

            SectionHeader {
                visible: root.showSettings && AppController.sidebarSettingsPosition === "top" && placesList.count > 0 && !root.compact
                text: Tr.empty + Tr.tr("section_main_places")
            }

            Rectangle {
                visible: root.showSettings && AppController.sidebarSettingsPosition === "top" && placesList.count > 0 && root.compact
                Layout.fillWidth: true
                Layout.leftMargin: Tokens.dp(10)
                Layout.rightMargin: Tokens.dp(10)
                Layout.topMargin: Tokens.dp(2)
                Layout.bottomMargin: Tokens.dp(2)
                implicitHeight: 1
                color: Qt.alpha(Colours.palette.m3outlineVariant, 0.35)
            }

            // Places (Tall M3E connected stack with concentric 8px icon insets)
            ListView {
                id: placesList

                Layout.fillWidth: true
                Layout.preferredHeight: Math.max(0, contentHeight)
                implicitHeight: Math.max(0, contentHeight)
                interactive: false
                clip: true
                spacing: Tokens.spacing.extraSmall
                model: placesListModel

                Behavior on Layout.preferredHeight {
                    enabled: Tokens.animationsEnabled && root._readyForAnim
                    NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
                }

                add: Transition {
                    enabled: Tokens.animationsEnabled && root._readyForAnim
                    ParallelAnimation {
                        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 220; easing.type: Easing.OutCubic }
                        NumberAnimation { property: "scale"; from: 0.94; to: 1.0; duration: 220; easing.type: Easing.OutCubic }
                    }
                }
                remove: Transition {
                    enabled: Tokens.animationsEnabled && root._readyForAnim
                    ParallelAnimation {
                        NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 170; easing.type: Easing.InCubic }
                        NumberAnimation { property: "scale"; from: 1.0; to: 0.94; duration: 170; easing.type: Easing.InCubic }
                    }
                }
                displaced: Transition {
                    enabled: Tokens.animationsEnabled && root._readyForAnim
                    NumberAnimation { properties: "x,y"; duration: 220; easing.type: Easing.OutCubic }
                }

                delegate: StyledRect {
                    id: placeCard

                    required property int index
                    required property string placeId
                    required property string label
                    required property string path
                    required property string icon
                    required property int badgeCount

                    readonly property bool selected: !root.settingsActive && root.tabModel.activePath === path
                    readonly property bool isFirst: index === 0
                    readonly property bool isLast: index === placesList.count - 1
                    readonly property bool isBeingDragged: root.placeDragging && root.placeDragFrom === index
                    readonly property bool isDropTarget: path !== "recent:///"
                        && root.dragController !== null
                        && root.dragController.anyActive
                        && root.dragController.hoveredTargetZone === "sidebar"
                        && root.dragController.hoveredTargetPath === path
                    readonly property real stepY: Tokens.dp(48) + placesList.spacing

                    width: placesList.width
                    height: Tokens.dp(48)
                    implicitHeight: Tokens.dp(48)
                    z: isBeingDragged ? 20 : 0
                    scale: isBeingDragged ? 1.02 : 1.0

                    Behavior on scale {
                        Anim {
                            type: Anim.FastSpatial
                        }
                    }

                    transform: Translate {
                        y: {
                            if (placeCard.isBeingDragged)
                                return root.placeDragOffsetY;
                            if (!root.placeDragging || root.placeDragFrom < 0 || root.placeDragTo < 0)
                                return 0;
                            if (placeCard.index > root.placeDragFrom && placeCard.index <= root.placeDragTo)
                                return -placeCard.stepY;
                            if (placeCard.index < root.placeDragFrom && placeCard.index >= root.placeDragTo)
                                return placeCard.stepY;
                            return 0;
                        }

                        Behavior on y {
                            enabled: !placeCard.isBeingDragged && root.placeDragging
                            Anim {
                                type: Anim.FastSpatial
                            }
                        }
                    }

                    color: {
                        if (isBeingDragged)
                            return Colours.palette.m3primaryContainer;
                        if (isDropTarget)
                            return Colours.palette.m3primaryContainer;
                        return selected ? Colours.palette.m3secondaryContainer : Colours.layer(Colours.palette.m3surfaceContainerHigh, 2);
                    }
                    border.width: isDropTarget ? 1.5 : 0
                    border.color: Colours.palette.m3primary
                    readonly property real outerR: root.compact ? Math.round(height * 0.5) : Tokens.rounding.extraLarge

                    topLeftRadius: placeState.pressed ? Tokens.rounding.medium : (selected || isBeingDragged) ? outerR : isFirst ? outerR : Tokens.rounding.extraSmall
                    topRightRadius: placeState.pressed ? Tokens.rounding.medium : (selected || isBeingDragged) ? outerR : isFirst ? outerR : Tokens.rounding.extraSmall
                    bottomLeftRadius: placeState.pressed ? Tokens.rounding.medium : (selected || isBeingDragged) ? outerR : isLast ? outerR : Tokens.rounding.extraSmall
                    bottomRightRadius: placeState.pressed ? Tokens.rounding.medium : (selected || isBeingDragged) ? outerR : isLast ? outerR : Tokens.rounding.extraSmall

                    RadiusBehavior on topLeftRadius {}
                    RadiusBehavior on topRightRadius {}
                    RadiusBehavior on bottomLeftRadius {}
                    RadiusBehavior on bottomRightRadius {}

                    StateLayer {
                        id: placeState

                        anchors.fill: parent
                        topLeftRadius: parent.topLeftRadius
                        topRightRadius: parent.topRightRadius
                        bottomLeftRadius: parent.bottomLeftRadius
                        bottomRightRadius: parent.bottomRightRadius

                        acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                        preventStealing: true
                        color: placeCard.isBeingDragged
                            ? Colours.palette.m3onPrimaryContainer
                            : (placeCard.selected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface)

                        property real startWinY: 0
                        property bool dragStarted: false
                        property bool suppressClick: false

                        function finishPlaceDrag(commit: bool): void {
                            if (!dragStarted)
                                return;
                            dragStarted = false;
                            const fromIdx = root.placeDragFrom;
                            const toIdx = root.placeDragTo;
                            root.placeDragging = false;
                            root.placeDragFrom = -1;
                            root.placeDragTo = -1;
                            root.placeDragOffsetY = 0;
                            if (commit && fromIdx >= 0 && toIdx >= 0 && fromIdx !== toIdx) {
                                const list = root.visiblePlaces;
                                const fromId = (list && fromIdx < list.length && list[fromIdx]) ? String(list[fromIdx].id || "") : "";
                                const toId = (list && toIdx < list.length && list[toIdx]) ? String(list[toIdx].id || "") : "";
                                if (fromId.length > 0 && toId.length > 0)
                                    root.placesModel.movePlace(fromId, toId);
                            }
                        }

                        onPressed: mouse => {
                            if (mouse.button === Qt.LeftButton) {
                                startWinY = placeState.mapToItem(root, mouse.x, mouse.y).y;
                                dragStarted = false;
                                suppressClick = false;
                            }
                        }

                        onPositionChanged: mouse => {
                            if ((mouse.buttons & Qt.LeftButton) && placesList.count > 1 && !(root.dragController && root.dragController.anyActive)) {
                                const dy = placeState.mapToItem(root, mouse.x, mouse.y).y - startWinY;
                                if (!dragStarted && Math.abs(dy) > 6) {
                                    dragStarted = true;
                                    suppressClick = true;
                                    root.placeDragFrom = placeCard.index;
                                    root.placeDragTo = placeCard.index;
                                    root.placeDragOffsetY = 0;
                                    root.placeDragging = true;
                                }
                                if (dragStarted) {
                                    const minDy = -placeCard.index * placeCard.stepY;
                                    const maxDy = (placesList.count - 1 - placeCard.index) * placeCard.stepY;
                                    const clamped = Math.max(minDy, Math.min(maxDy, dy));
                                    root.placeDragOffsetY = clamped;
                                    root.placeDragTo = Math.max(0, Math.min(placesList.count - 1, Math.round(placeCard.index + clamped / placeCard.stepY)));
                                }
                            }
                        }

                        onReleased: finishPlaceDrag(true)
                        onCanceled: finishPlaceDrag(false)

                        onClicked: mouse => {
                            if (suppressClick) {
                                suppressClick = false;
                                return;
                            }
                            if (mouse.button === Qt.RightButton) {
                                const pt = placeState.mapToItem(null, mouse.x, mouse.y);
                                root.placeContextRequested(pt.x, pt.y, {
                                    id: placeCard.placeId,
                                    label: placeCard.label,
                                    path: placeCard.path,
                                    icon: placeCard.icon,
                                    badgeCount: placeCard.badgeCount
                                });
                            } else if (mouse.button === Qt.MiddleButton) {
                                root.addTabRequested(placeCard.path);
                            } else {
                                root.navigateRequested(placeCard.path);
                            }
                        }
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: root.compact ? 0 : Tokens.padding.small
                        anchors.rightMargin: root.compact ? 0 : Tokens.padding.medium
                        spacing: root.compact ? 0 : Tokens.spacing.medium

                        Item { Layout.fillWidth: true; visible: root.compact }

                        StyledRect {
                            Layout.alignment: Qt.AlignVCenter
                            implicitWidth: Tokens.dp(32)
                            implicitHeight: Tokens.dp(32)
                            radius: Tokens.rounding.full
                            color: placeCard.isBeingDragged
                                ? Qt.alpha(Colours.palette.m3onPrimaryContainer, 0.14)
                                : (placeCard.selected ? Colours.palette.m3primary : Colours.palette.m3secondaryContainer)

                            MaterialIcon {
                                anchors.centerIn: parent
                                text: placeCard.icon
                                color: placeCard.isBeingDragged
                                    ? Colours.palette.m3onPrimaryContainer
                                    : (placeCard.selected ? Colours.palette.m3onPrimary : Colours.palette.m3onSecondaryContainer)
                                fontStyle: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                                grade: 25
                                fill: 1
                            }
                        }

                        Item { Layout.fillWidth: true; visible: root.compact }

                        TextMetrics {
                            id: placeTxtMetrics
                            font: Tokens.font.body.medium
                            text: placeCard.label
                        }

                        StyledText {
                            visible: !root.compact
                            Layout.fillWidth: true
                            text: placeCard.label
                            font: Tokens.font.body.medium
                            color: placeCard.isBeingDragged
                                ? Colours.palette.m3onPrimaryContainer
                                : (placeCard.selected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface)
                            elide: Text.ElideRight
                        }

                        StyledRect {
                            visible: !root.compact && placeCard.badgeCount > 0 && root.width >= (placeTxtMetrics.width + Math.max(Tokens.dp(24), badgeLbl.implicitWidth + Tokens.dp(12)) + Tokens.dp(92))
                            implicitHeight: Tokens.dp(24)
                            implicitWidth: Math.max(Tokens.dp(24), badgeLbl.implicitWidth + Tokens.dp(12))
                            radius: Tokens.rounding.full
                            color: placeCard.isBeingDragged
                                ? Colours.palette.m3onPrimaryContainer
                                : (placeCard.selected ? Colours.palette.m3primary : Colours.palette.m3primaryContainer)

                            StyledText {
                                id: badgeLbl

                                anchors.centerIn: parent
                                text: placeCard.badgeCount
                                font: Tokens.font.label.small
                                color: placeCard.isBeingDragged
                                    ? Colours.palette.m3primaryContainer
                                    : (placeCard.selected ? Colours.palette.m3onPrimary : Colours.palette.m3onPrimaryContainer)
                            }
                        }
                    }
                }
            }

            // Bookmarks
            SectionHeader {
                visible: bmList.count > 0 && !root.compact
                text: Tr.empty + Tr.tr("section_bookmarks")
            }

            Rectangle {
                visible: bmList.count > 0 && root.compact
                Layout.fillWidth: true
                Layout.leftMargin: Tokens.dp(10)
                Layout.rightMargin: Tokens.dp(10)
                Layout.topMargin: Tokens.dp(2)
                Layout.bottomMargin: Tokens.dp(2)
                implicitHeight: 1
                color: Qt.alpha(Colours.palette.m3outlineVariant, 0.35)
            }

            ListView {
                id: bmList

                Layout.fillWidth: true
                Layout.preferredHeight: Math.max(0, contentHeight)
                implicitHeight: Math.max(0, contentHeight)
                interactive: false
                clip: true
                spacing: Tokens.spacing.extraSmall
                model: bookmarksListModel

                Behavior on Layout.preferredHeight {
                    enabled: Tokens.animationsEnabled && root._readyForAnim
                    NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
                }

                add: Transition {
                    enabled: Tokens.animationsEnabled && root._readyForAnim
                    ParallelAnimation {
                        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 220; easing.type: Easing.OutCubic }
                        NumberAnimation { property: "scale"; from: 0.94; to: 1.0; duration: 220; easing.type: Easing.OutCubic }
                    }
                }
                remove: Transition {
                    enabled: Tokens.animationsEnabled && root._readyForAnim
                    ParallelAnimation {
                        NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 170; easing.type: Easing.InCubic }
                        NumberAnimation { property: "scale"; from: 1.0; to: 0.94; duration: 170; easing.type: Easing.InCubic }
                    }
                }
                displaced: Transition {
                    enabled: Tokens.animationsEnabled && root._readyForAnim
                    NumberAnimation { properties: "x,y"; duration: 220; easing.type: Easing.OutCubic }
                }

                delegate: StyledRect {
                    id: bmCard

                    required property int index
                    required property string label
                    required property string path

                    readonly property bool selected: !root.settingsActive && root.tabModel.activePath === path
                    readonly property bool isFirst: index === 0
                    readonly property bool isLast: index === bmList.count - 1
                    readonly property bool isBeingDragged: root.bmDragging && root.bmDragFrom === index
                    readonly property bool isDropTarget: root.dragController !== null
                        && root.dragController.anyActive
                        && root.dragController.hoveredTargetZone === "sidebar"
                        && root.dragController.hoveredTargetPath === path
                    readonly property real stepY: Tokens.dp(48) + bmList.spacing

                    width: bmList.width
                    height: Tokens.dp(48)
                    implicitHeight: Tokens.dp(48)
                    z: isBeingDragged ? 20 : 0
                    scale: isBeingDragged ? 1.02 : 1.0

                    Behavior on scale {
                        Anim {
                            type: Anim.FastSpatial
                        }
                    }

                    transform: Translate {
                        id: bmTrans

                        y: {
                            if (bmCard.isBeingDragged)
                                return root.bmDragOffsetY;
                            if (!root.bmDragging || root.bmDragFrom < 0 || root.bmDragTo < 0)
                                return 0;
                            if (bmCard.index > root.bmDragFrom && bmCard.index <= root.bmDragTo)
                                return -bmCard.stepY;
                            if (bmCard.index < root.bmDragFrom && bmCard.index >= root.bmDragTo)
                                return bmCard.stepY;
                            return 0;
                        }

                        Behavior on y {
                            enabled: !bmCard.isBeingDragged && root.bmDragging
                            Anim {
                                type: Anim.FastSpatial
                            }
                        }
                    }

                    color: {
                        if (isBeingDragged)
                            return Colours.palette.m3primaryContainer;
                        if (isDropTarget)
                            return Colours.palette.m3primaryContainer;
                        return selected ? Colours.palette.m3secondaryContainer : Colours.layer(Colours.palette.m3surfaceContainerHigh, 2);
                    }
                    border.width: isDropTarget ? 1.5 : 0
                    border.color: Colours.palette.m3primary
                    readonly property real outerR: root.compact ? Math.round(height * 0.5) : Tokens.rounding.extraLarge

                    topLeftRadius: bmState.pressed ? Tokens.rounding.medium : (selected || isBeingDragged) ? outerR : isFirst ? outerR : Tokens.rounding.extraSmall
                    topRightRadius: bmState.pressed ? Tokens.rounding.medium : (selected || isBeingDragged) ? outerR : isFirst ? outerR : Tokens.rounding.extraSmall
                    bottomLeftRadius: bmState.pressed ? Tokens.rounding.medium : (selected || isBeingDragged) ? outerR : isLast ? outerR : Tokens.rounding.extraSmall
                    bottomRightRadius: bmState.pressed ? Tokens.rounding.medium : (selected || isBeingDragged) ? outerR : isLast ? outerR : Tokens.rounding.extraSmall

                    RadiusBehavior on topLeftRadius {}
                    RadiusBehavior on topRightRadius {}
                    RadiusBehavior on bottomLeftRadius {}
                    RadiusBehavior on bottomRightRadius {}

                    StateLayer {
                        id: bmState

                        anchors.fill: parent
                        topLeftRadius: parent.topLeftRadius
                        topRightRadius: parent.topRightRadius
                        bottomLeftRadius: parent.bottomLeftRadius
                        bottomRightRadius: parent.bottomRightRadius

                        acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                        preventStealing: true
                        color: bmCard.isBeingDragged
                            ? Colours.palette.m3onPrimaryContainer
                            : (bmCard.selected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface)

                        property real startWinY: 0
                        property bool dragStarted: false
                        property bool suppressClick: false

                        function finishBmDrag(commit: bool): void {
                            if (!dragStarted)
                                return;
                            dragStarted = false;
                            const fromIdx = root.bmDragFrom;
                            const toIdx = root.bmDragTo;
                            root.bmDragging = false;
                            root.bmDragFrom = -1;
                            root.bmDragTo = -1;
                            root.bmDragOffsetY = 0;
                            if (commit && fromIdx >= 0 && toIdx >= 0 && fromIdx !== toIdx)
                                root.placesModel.moveBookmark(fromIdx, toIdx);
                        }

                        onPressed: mouse => {
                            if (mouse.button === Qt.LeftButton) {
                                startWinY = bmState.mapToItem(root, mouse.x, mouse.y).y;
                                dragStarted = false;
                                suppressClick = false;
                            }
                        }

                        onPositionChanged: mouse => {
                            if ((mouse.buttons & Qt.LeftButton) && bmList.count > 1 && !(root.dragController && root.dragController.anyActive)) {
                                const dy = bmState.mapToItem(root, mouse.x, mouse.y).y - startWinY;
                                if (!dragStarted && Math.abs(dy) > 6) {
                                    dragStarted = true;
                                    suppressClick = true;
                                    root.bmDragFrom = bmCard.index;
                                    root.bmDragTo = bmCard.index;
                                    root.bmDragOffsetY = 0;
                                    root.bmDragging = true;
                                }
                                if (dragStarted) {
                                    const minDy = -bmCard.index * bmCard.stepY;
                                    const maxDy = (bmList.count - 1 - bmCard.index) * bmCard.stepY;
                                    const clamped = Math.max(minDy, Math.min(maxDy, dy));
                                    root.bmDragOffsetY = clamped;
                                    root.bmDragTo = Math.max(0, Math.min(bmList.count - 1, Math.round(bmCard.index + clamped / bmCard.stepY)));
                                }
                            }
                        }

                        onReleased: finishBmDrag(true)
                        onCanceled: finishBmDrag(false)

                        onClicked: mouse => {
                            if (suppressClick) {
                                suppressClick = false;
                                return;
                            }
                            if (mouse.button === Qt.RightButton) {
                                const pt = bmState.mapToItem(null, mouse.x, mouse.y);
                                root.bookmarkContextRequested(pt.x, pt.y, bmCard.path, bmCard.label);
                            } else if (mouse.button === Qt.MiddleButton) {
                                root.addTabRequested(bmCard.path);
                            } else {
                                root.navigateRequested(bmCard.path);
                            }
                        }
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: root.compact ? 0 : Tokens.padding.small
                        anchors.rightMargin: root.compact ? 0 : Tokens.padding.medium
                        spacing: root.compact ? 0 : Tokens.spacing.medium

                        Item { Layout.fillWidth: true; visible: root.compact }

                        StyledRect {
                            Layout.alignment: Qt.AlignVCenter
                            implicitWidth: Tokens.dp(32)
                            implicitHeight: Tokens.dp(32)
                            radius: Tokens.rounding.full
                            color: bmCard.isBeingDragged
                                ? Qt.alpha(Colours.palette.m3onPrimaryContainer, 0.14)
                                : (bmCard.selected ? Colours.palette.m3primary : Colours.palette.m3secondaryContainer)

                            MaterialIcon {
                                anchors.centerIn: parent
                                visible: !root.compact
                                text: "bookmark"
                                color: bmCard.isBeingDragged
                                    ? Colours.palette.m3onPrimaryContainer
                                    : (bmCard.selected ? Colours.palette.m3onPrimary : Colours.palette.m3onSecondaryContainer)
                                fontStyle: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                                grade: 25
                                fill: 1
                            }

                            StyledText {
                                anchors.centerIn: parent
                                visible: root.compact
                                text: {
                                    const s = String(bmCard.label || "").trim();
                                    return s.length > 0 ? s.charAt(0).toUpperCase() : "•";
                                }
                                font.family: "Nunito ExtraBold"
                                font.weight: Font.Normal
                                font.pixelSize: Math.round(16 * Tokens.uiScale)
                                color: bmCard.isBeingDragged
                                    ? Colours.palette.m3onPrimaryContainer
                                    : (bmCard.selected ? Colours.palette.m3onPrimary : Colours.palette.m3onSecondaryContainer)
                            }
                        }

                        Item { Layout.fillWidth: true; visible: root.compact }

                        StyledText {
                            visible: !root.compact
                            Layout.fillWidth: true
                            text: bmCard.label
                            font: Tokens.font.body.medium
                            color: bmCard.isBeingDragged
                                ? Colours.palette.m3onPrimaryContainer
                                : (bmCard.selected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface)
                            elide: Text.ElideRight
                        }
                    }
                }
            }

            // Deduplicated Drives with Caelestia Performance-style straight StyledProgressBar / compact CircularProgress
            SectionHeader {
                visible: drvList.count > 0 && !root.compact
                text: Tr.empty + Tr.tr("section_drives")
            }

            Rectangle {
                visible: drvList.count > 0 && root.compact
                Layout.fillWidth: true
                Layout.leftMargin: Tokens.dp(10)
                Layout.rightMargin: Tokens.dp(10)
                Layout.topMargin: Tokens.dp(2)
                Layout.bottomMargin: Tokens.dp(2)
                implicitHeight: 1
                color: Qt.alpha(Colours.palette.m3outlineVariant, 0.35)
            }

            ListView {
                id: drvList

                Layout.fillWidth: true
                Layout.preferredHeight: Math.max(0, contentHeight)
                implicitHeight: Math.max(0, contentHeight)
                interactive: false
                clip: true
                spacing: Tokens.spacing.extraSmall
                model: drivesListModel

                Behavior on Layout.preferredHeight {
                    enabled: Tokens.animationsEnabled && root._readyForAnim
                    NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
                }

                add: Transition {
                    enabled: Tokens.animationsEnabled && root._readyForAnim
                    ParallelAnimation {
                        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 220; easing.type: Easing.OutCubic }
                        NumberAnimation { property: "scale"; from: 0.94; to: 1.0; duration: 220; easing.type: Easing.OutCubic }
                    }
                }
                remove: Transition {
                    enabled: Tokens.animationsEnabled && root._readyForAnim
                    ParallelAnimation {
                        NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 170; easing.type: Easing.InCubic }
                        NumberAnimation { property: "scale"; from: 1.0; to: 0.94; duration: 170; easing.type: Easing.InCubic }
                    }
                }
                displaced: Transition {
                    enabled: Tokens.animationsEnabled && root._readyForAnim
                    NumberAnimation { properties: "x,y"; duration: 220; easing.type: Easing.OutCubic }
                }

                delegate: StyledRect {
                    id: drvCard

                    required property int index
                    required property string name
                    required property string mountPoint
                    required property string devicePath
                    required property string dbusObjectPath
                    required property string driveObjectPath
                    required property string cryptoBackingPath
                    required property bool isMounted
                    required property bool isRemovable
                    required property bool isPhone
                    required property bool isUsbOrCard
                    required property bool isLoop
                    required property bool isReadOnly
                    required property bool ejectable
                    required property bool canPowerOff
                    required property bool encrypted
                    required property bool locked
                    required property real bytesTotal
                    required property real bytesUsed
                    required property real usageRatio
                    required property string formattedUsage
                    required property string icon

                    function toDriveObject(): var {
                        return {
                            name: drvCard.name,
                            mountPoint: drvCard.mountPoint,
                            devicePath: drvCard.devicePath,
                            dbusObjectPath: drvCard.dbusObjectPath,
                            driveObjectPath: drvCard.driveObjectPath,
                            cryptoBackingPath: drvCard.cryptoBackingPath,
                            isMounted: drvCard.isMounted,
                            isRemovable: drvCard.isRemovable,
                            isPhone: drvCard.isPhone,
                            isUsbOrCard: drvCard.isUsbOrCard,
                            isLoop: drvCard.isLoop,
                            isReadOnly: drvCard.isReadOnly,
                            ejectable: drvCard.ejectable,
                            canPowerOff: drvCard.canPowerOff,
                            encrypted: drvCard.encrypted,
                            locked: drvCard.locked,
                            bytesTotal: drvCard.bytesTotal,
                            bytesUsed: drvCard.bytesUsed,
                            usageRatio: drvCard.usageRatio,
                            formattedUsage: drvCard.formattedUsage,
                            icon: drvCard.icon
                        };
                    }

                    readonly property bool selected: !root.settingsActive && isMounted && root.tabModel.activePath === mountPoint
                    readonly property bool isFirst: index === 0
                    readonly property bool isLast: index === drvList.count - 1
                    readonly property real ratio: Math.max(0, Math.min(1, usageRatio))
                    readonly property bool isDropTarget: isMounted
                        && root.dragController !== null
                        && root.dragController.anyActive
                        && root.dragController.hoveredTargetZone === "sidebar"
                        && root.dragController.hoveredTargetPath === mountPoint

                    width: drvList.width
                    height: root.compact ? Tokens.dp(48) : (drvCol.implicitHeight + Tokens.padding.medium * 2)
                    implicitHeight: height

                    color: {
                        if (isDropTarget)
                            return Colours.palette.m3primaryContainer;
                        return selected ? Colours.palette.m3secondaryContainer : Colours.layer(Colours.palette.m3surfaceContainerHigh, 2);
                    }
                    border.width: isDropTarget ? 1.5 : 0
                    border.color: Colours.palette.m3primary
                    readonly property real outerR: root.compact ? Math.round(height * 0.5) : Tokens.rounding.extraLarge

                    topLeftRadius: drvState.pressed ? Tokens.rounding.medium : selected ? outerR : isFirst ? outerR : Tokens.rounding.extraSmall
                    topRightRadius: drvState.pressed ? Tokens.rounding.medium : selected ? outerR : isFirst ? outerR : Tokens.rounding.extraSmall
                    bottomLeftRadius: drvState.pressed ? Tokens.rounding.medium : selected ? outerR : isLast ? outerR : Tokens.rounding.extraSmall
                    bottomRightRadius: drvState.pressed ? Tokens.rounding.medium : selected ? outerR : isLast ? outerR : Tokens.rounding.extraSmall

                    RadiusBehavior on topLeftRadius {}
                    RadiusBehavior on topRightRadius {}
                    RadiusBehavior on bottomLeftRadius {}
                    RadiusBehavior on bottomRightRadius {}

                    StateLayer {
                        id: drvState

                        anchors.fill: parent
                        topLeftRadius: parent.topLeftRadius
                        topRightRadius: parent.topRightRadius
                        bottomLeftRadius: parent.bottomLeftRadius
                        bottomRightRadius: parent.bottomRightRadius

                        acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                        color: drvCard.selected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface
                        onClicked: mouse => {
                            if (mouse.button === Qt.RightButton) {
                                const pt = mapToItem(null, mouse.x, mouse.y);
                                root.driveContextRequested(pt.x, pt.y, drvCard.toDriveObject());
                                return;
                            }
                            if (drvCard.locked) {
                                root.unlockDriveRequested(drvCard.toDriveObject());
                                return;
                            }
                            if (drvCard.isMounted) {
                                if (mouse.button === Qt.MiddleButton)
                                    root.addTabRequested(drvCard.mountPoint);
                                else
                                    root.navigateRequested(drvCard.mountPoint);
                            } else if (drvCard.dbusObjectPath.length > 0) {
                                root.placesModel.mountDrive(drvCard.dbusObjectPath);
                            }
                        }
                    }

                    ColumnLayout {
                        id: drvCol

                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.leftMargin: root.compact ? 0 : Tokens.padding.medium
                        anchors.rightMargin: root.compact ? 0 : Tokens.padding.medium
                        spacing: root.compact ? 0 : Tokens.spacing.small

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: root.compact ? 0 : Tokens.spacing.medium

                            Item { Layout.fillWidth: true; visible: root.compact }

                            Item {
                                readonly property bool showRing: root.compact
                                    && drvCard.isMounted
                                    && drvCard.bytesTotal > 0
                                    && !drvCard.isLoop
                                    && !drvCard.isReadOnly

                                Layout.alignment: Qt.AlignVCenter
                                implicitWidth: root.compact ? Tokens.dp(38) : Tokens.dp(32)
                                implicitHeight: implicitWidth

                                CircularProgress {
                                    anchors.fill: parent
                                    visible: parent.showRing
                                    implicitSize: Tokens.dp(38)
                                    strokeWidth: Tokens.dp(3)
                                    padding: 0
                                    spacing: Tokens.dp(2)
                                    startAngle: -225
                                    sweepAngle: 270
                                    wavy: false
                                    value: parent.showRing ? drvCard.ratio : 0
                                    fgColour: drvCard.ratio > 0.9 ? Colours.palette.m3error : Colours.palette.m3primary
                                    bgColour: drvCard.selected
                                        ? Qt.alpha(Colours.palette.m3onSecondaryContainer, 0.22)
                                        : Colours.palette.m3secondaryContainer
                                }

                                StyledRect {
                                    anchors.centerIn: parent
                                    width: parent.showRing ? Tokens.dp(24) : Tokens.dp(32)
                                    height: width
                                    radius: Tokens.rounding.full
                                    color: drvCard.selected
                                        ? Colours.palette.m3primary
                                        : (drvCard.locked ? Colours.palette.m3tertiaryContainer : Colours.palette.m3secondaryContainer)

                                    MaterialIcon {
                                        anchors.centerIn: parent
                                        text: drvCard.icon
                                        color: drvCard.selected
                                            ? Colours.palette.m3onPrimary
                                            : (drvCard.locked ? Colours.palette.m3onTertiaryContainer : Colours.palette.m3onSecondaryContainer)
                                        fontStyle: parent.parent.showRing
                                            ? Tokens.font.icon.size(14 * Tokens.uiScale).build()
                                            : Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                                        grade: 25
                                        fill: 1
                                    }
                                }
                            }

                            Item { Layout.fillWidth: true; visible: root.compact }

                            ColumnLayout {
                                visible: !root.compact
                                Layout.fillWidth: true
                                spacing: 0

                                TextMetrics {
                                    id: drvNameMetrics
                                    font: Tokens.font.body.medium
                                    text: drvCard.name
                                }

                                TextMetrics {
                                    id: drvUsageMetrics
                                    font: Tokens.font.label.small
                                    text: drvCard.formattedUsage
                                }

                                StyledText {
                                    Layout.fillWidth: true
                                    text: drvCard.name
                                    font: Tokens.font.body.medium
                                    color: drvCard.selected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface
                                    elide: Text.ElideRight
                                }

                                StyledText {
                                    Layout.fillWidth: true
                                    text: drvCard.formattedUsage
                                    font: Tokens.font.label.small
                                    color: drvCard.selected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurfaceVariant
                                    elide: Text.ElideRight
                                }
                            }

                            IconButton {
                                readonly property bool isUsbOrCard: drvCard.isUsbOrCard
                                readonly property bool canUnmount: Boolean(drvCard.isMounted && drvCard.mountPoint !== "/")
                                visible: !root.compact
                                    && drvCard.isMounted
                                    && !drvCard.locked
                                    && (isUsbOrCard || canUnmount)
                                    && drvCard.dbusObjectPath.length > 0
                                    && root.width >= (Math.max(drvNameMetrics.width, drvUsageMetrics.width) + Tokens.dp(116))
                                icon: isUsbOrCard ? "eject" : "link_off"
                                type: IconButton.Text
                                isRound: true
                                padding: Tokens.dp(4)
                                font: Tokens.font.icon.size(14 * Tokens.uiScale).build()
                                onClicked: {
                                    if (isUsbOrCard)
                                        root.ejectDriveRequested(drvCard.toDriveObject());
                                    else
                                        root.unmountDriveRequested(drvCard.toDriveObject());
                                }
                            }
                        }

                        StyledProgressBar {
                            visible: !root.compact
                                && drvCard.isMounted
                                && drvCard.bytesTotal > 0
                                && !drvCard.isLoop
                                && !drvCard.isReadOnly
                            Layout.fillWidth: true
                            implicitHeight: 6
                            wavy: false
                            animated: false
                            value: drvCard.ratio
                            fgColour: drvCard.ratio > 0.9 ? Colours.palette.m3error : Colours.palette.m3primary
                            bgColour: drvCard.selected
                                ? Qt.alpha(Colours.palette.m3onSecondaryContainer, 0.22)
                                : Colours.palette.m3secondaryContainer
                        }
                    }
                }
            }
        }
        }

        StyledScrollBar {
            flickable: scrollArea
            standalone: true
            orientation: Qt.Vertical
            anchors.left: scrollArea.right
            anchors.leftMargin: 2
            anchors.top: scrollArea.top
            anchors.topMargin: scrollArea.topMargin
            anchors.bottom: scrollArea.bottom
            anchors.bottomMargin: scrollArea.bottomMargin
        }
    }

    // Pinned M3E Settings button at bottom of Sidebar
    SettingsBtnCard {
        id: settingsCard

        visible: root.showSettings && AppController.sidebarSettingsPosition !== "top"
    }

    component RadiusBehavior: Behavior {
        Anim {
            type: Anim.DefaultEffects
        }
    }
}
