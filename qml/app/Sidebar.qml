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
    property real compactResist: 0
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
    property int drvDragFrom: -1
    property int drvDragTo: -1
    property real drvDragOffsetY: 0
    property real drvDragStepY: Tokens.dp(64)
    property bool drvDragging: false
    property int _floatingDragCount: 0
    readonly property bool anyDragVisual: placeDragging || bmDragging || drvDragging || _floatingDragCount > 0
    property bool _readyForAnim: false

    readonly property var visiblePlaces: {
        const list = root.placesModel ? (root.placesModel.places || []) : [];
        if (!root.hideTrash)
            return list;
        return list.filter(it => it && it.id !== "trash" && it.path !== "trash:///" && it.id !== "recent" && it.path !== "recent:///");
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

    function dampOvershoot(overshoot: real, maxOvershoot: real): real {
        return overshoot / (1 + overshoot / maxOvershoot);
    }

    function syncPlacesModel(): void {
        if (root.placeDragging)
            return;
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
        if (root.bmDragging)
            return;
        const arr = root.placesModel ? (root.placesModel.bookmarks || []) : [];
        syncListModel(bookmarksListModel, arr, (it, idx) => ({
            itemKey: String(it.path || idx),
            label: String(it.label || ""),
            path: String(it.path || ""),
            customIcon: String(it.customIcon || "")
        }));
    }

    function syncDrivesModel(): void {
        if (root.drvDragging)
            return;
        const arr = root.placesModel ? (root.placesModel.drives || []) : [];
        syncListModel(drivesListModel, arr, (it, idx) => ({
            itemKey: String(it.driveId || it.dbusObjectPath || it.devicePath || it.mountPoint || it.name || idx),
            driveId: String(it.driveId || ""),
            ejectState: String(it.ejectState || ""),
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
    signal navigateRequested(string path, int directionHint)
    signal addTabRequested(string path)
    signal settingsClicked()

    function normalizeSidebarPath(p: string): string {
        const s = String(p || "");
        if (s === "/" || s === "trash:///" || s === "recent:///")
            return s;
        return s.replace(/\/+$/, "") || "/";
    }

    function sidebarIndexForPath(path: string): int {
        const norm = normalizeSidebarPath(path);
        if (!norm)
            return -1;
        const pCount = placesListModel.count;
        const bCount = bookmarksListModel.count;
        const dCount = drivesListModel.count;
        // Exact match pass
        for (let i = 0; i < pCount; ++i) {
            if (normalizeSidebarPath(placesListModel.get(i).path) === norm)
                return i;
        }
        for (let i = 0; i < bCount; ++i) {
            if (normalizeSidebarPath(bookmarksListModel.get(i).path) === norm)
                return pCount + i;
        }
        for (let i = 0; i < dCount; ++i) {
            const mp = String(drivesListModel.get(i).mountPoint || "");
            if (mp.length > 0 && normalizeSidebarPath(mp) === norm)
                return pCount + bCount + i;
        }
        // Longest prefix fallback (when inside a subfolder of a sidebar item)
        let bestIdx = -1;
        let bestLen = -1;
        const consider = (idx, raw) => {
            if (!raw || raw.length === 0)
                return;
            const n = normalizeSidebarPath(raw);
            if (n === "trash:///" || n === "recent:///")
                return;
            if (n === "/" && norm.startsWith("/")) {
                if (1 > bestLen) {
                    bestLen = 1;
                    bestIdx = idx;
                }
            } else if (norm.startsWith(n + "/") && n.length > bestLen) {
                bestLen = n.length;
                bestIdx = idx;
            }
        };
        for (let i = 0; i < pCount; ++i)
            consider(i, placesListModel.get(i).path);
        for (let i = 0; i < bCount; ++i)
            consider(pCount + i, bookmarksListModel.get(i).path);
        for (let i = 0; i < dCount; ++i)
            consider(pCount + bCount + i, drivesListModel.get(i).mountPoint);
        return bestIdx;
    }

    function emitSidebarNavigate(targetPath: string, targetOrderIdx: int): void {
        const curIdx = root.sidebarIndexForPath(root.tabModel ? root.tabModel.activePath : "");
        let dirHint = 0;
        if (curIdx >= 0 && targetOrderIdx >= 0 && targetOrderIdx !== curIdx)
            dirHint = targetOrderIdx > curIdx ? 2 : -2;
        root.navigateRequested(targetPath, dirHint);
    }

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

        color: root.settingsActive ? Colours.ui.sidebarCardSelectedBg : Colours.ui.sidebarCardBg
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
            anchors.leftMargin: Tokens.padding.small
            anchors.rightMargin: root.compact ? 0 : Tokens.padding.medium
            spacing: Tokens.spacing.medium
            clip: true

            StyledRect {
                Layout.alignment: Qt.AlignVCenter
                Layout.preferredWidth: Tokens.dp(32)
                Layout.minimumWidth: Tokens.dp(32)
                Layout.preferredHeight: Tokens.dp(32)
                implicitWidth: Tokens.dp(32)
                implicitHeight: Tokens.dp(32)
                radius: Tokens.rounding.full
                color: root.settingsActive ? Colours.ui.sidebarIconSelectedBg : Colours.ui.settingsBtnIconBg

                MaterialIcon {
                    anchors.centerIn: parent
                    text: "settings"
                    color: root.settingsActive ? Colours.ui.sidebarIconSelectedFg : Colours.ui.settingsBtnIconFg
                    fontStyle: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                    grade: 25
                    fill: 1
                }
            }

            TextMetrics {
                id: settingsTxtMetrics
                font: Tokens.font.body.medium
                text: Tr.empty + Tr.tr("settings")
            }

            StyledText {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                opacity: root.compact ? 0 : (1.0 - root.compactResist * 0.45)
                visible: opacity > 0.01
                text: settingsTxtMetrics.text
                font: Tokens.font.body.medium
                color: root.settingsActive ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface
                elide: Text.ElideRight

                Behavior on opacity {
                    Anim {
                        type: Anim.FastEffects
                    }
                }
            }

            MaterialIcon {
                visible: !root.compact && root.width >= (settingsTxtMetrics.width + Tokens.dp(106))
                opacity: 1.0 - root.compactResist * 0.45
                text: "chevron_right"
                fontStyle: Tokens.font.icon.small
                color: root.settingsActive ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurfaceVariant
            }
        }
    }

    Item {
        id: sidebarBody

        z: root.anyDragVisual ? 10 : 0
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.topMargin: -Tokens.padding.small
        Layout.bottomMargin: (root.showSettings && AppController.sidebarSettingsPosition !== "top") ? 0 : -Tokens.padding.small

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

        Timer {
            id: sidebarAutoScrollTimer

            interval: 16
            repeat: true
            running: root.visible && root.dragController !== null && root.dragController.anyActive && root.dragController.hasPointerPos
            onTriggered: {
                if (!root.dragController || !root.dragController.anyActive || !root.dragController.hasPointerPos)
                    return;
                const pt = scrollArea.mapFromItem(null, root.dragController.winX, root.dragController.winY);
                if (pt.x < -Tokens.dp(12) || pt.x > scrollArea.width + Tokens.dp(12))
                    return;
                const edgeZone = Tokens.dp(42);
                const topOut = Tokens.dp(20);
                const botOut = Tokens.dp(24);
                let dy = 0;
                if (pt.y >= -topOut && pt.y < edgeZone) {
                    const t = Math.max(0, Math.min(1, (edgeZone - pt.y) / (edgeZone + topOut * 0.5)));
                    dy = -(2.5 + t * t * 14.0);
                } else if (pt.y > scrollArea.height - edgeZone && pt.y <= scrollArea.height + botOut) {
                    const t = Math.max(0, Math.min(1, (pt.y - (scrollArea.height - edgeZone)) / (edgeZone + botOut * 0.5)));
                    dy = 2.5 + t * t * 14.0;
                }
                if (dy === 0)
                    return;
                const minY = scrollArea.originY - scrollArea.topMargin;
                const maxY = Math.max(minY, scrollArea.originY + scrollArea.contentHeight + scrollArea.bottomMargin - scrollArea.height);
                if (maxY <= minY)
                    return;
                const next = Math.max(minY, Math.min(maxY, scrollArea.contentY + dy));
                if (Math.abs(next - scrollArea.contentY) >= 0.5) {
                    scrollArea.contentY = next;
                    root.dragController.updateHover(root.dragController.winX, root.dragController.winY);
                }
            }
        }

        VerticalFadeFlickable {
            id: scrollArea

            anchors.fill: parent
            topMargin: Tokens.padding.small
            bottomMargin: (root.showSettings && AppController.sidebarSettingsPosition !== "top") ? Tokens.padding.medium : Tokens.padding.small
            bottomFadeAmount: (root.showSettings && AppController.sidebarSettingsPosition !== "top") ? 0.18 : 0.14
            contentHeight: navContent.implicitHeight

            onContentYChanged: {
                if (root.visible && root.dragController && root.dragController.anyActive && root.dragController.hasPointerPos)
                    root.dragController.updateHover(root.dragController.winX, root.dragController.winY);
            }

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
                opacity: 1.0 - root.compactResist * 0.45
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
                clip: false
                z: root.placeDragging ? 5 : 0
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
                move: Transition {
                    enabled: Tokens.animationsEnabled && root._readyForAnim
                    Anim { properties: "opacity"; type: Anim.DefaultEffects; to: 1 }
                    Anim { properties: "y" }
                }
                displaced: Transition {
                    enabled: Tokens.animationsEnabled && root._readyForAnim
                    Anim { properties: "opacity"; type: Anim.DefaultEffects; to: 1 }
                    Anim { properties: "y" }
                }

                delegate: Item {
                    id: placeCard

                    required property int index
                    required property string placeId
                    required property string label
                    required property string path
                    required property string icon
                    required property int badgeCount

                    property bool held: false
                    property point pressPos: Qt.point(0, 0)
                    property real lastMoveY: 0
                    property int pressIndex: -1
                    property string pressPlaceId: ""
                    readonly property bool selected: !root.settingsActive && root.tabModel.activePath === path
                    readonly property bool isFirst: index === 0
                    readonly property bool isLast: index === placesList.count - 1
                    readonly property bool isBeingDragged: held
                    readonly property bool isDropTarget: path !== "recent:///"
                        && root.dragController !== null
                        && root.dragController.anyActive
                        && root.dragController.hoveredTargetZone === "sidebar"
                        && root.dragController.hoveredTargetPath === path
                    readonly property real outerR: root.compact ? Math.round(height * 0.5) : Tokens.rounding.extraLarge

                    width: placesList.width
                    height: Tokens.dp(48)
                    implicitHeight: Tokens.dp(48)
                    z: (held || placeReturnAnim.running) ? 20 : 0

                    StyledRect {
                        id: placePlaceholder

                        anchors.fill: parent
                        color: Colours.palette.m3primary
                        topLeftRadius: placeCard.isFirst ? placeCard.outerR : Tokens.rounding.extraSmall
                        topRightRadius: placeCard.isFirst ? placeCard.outerR : Tokens.rounding.extraSmall
                        bottomLeftRadius: placeCard.isLast ? placeCard.outerR : Tokens.rounding.extraSmall
                        bottomRightRadius: placeCard.isLast ? placeCard.outerR : Tokens.rounding.extraSmall
                        opacity: placeCard.held ? 0.1 : 0

                        Behavior on opacity {
                            Anim {
                                type: Anim.SlowEffects
                            }
                        }
                    }

                    MouseArea {
                        id: placeState

                        anchors.fill: parent
                        acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                        preventStealing: true

                        property bool dragStarted: false
                        property bool suppressClick: false

                        function finishPlaceDrag(commit: bool): void {
                            if (!dragStarted)
                                return;
                            dragStarted = false;
                            placeContent.dragOffX = placeContent.dragOffX;
                            placeContent.dragOffY = placeContent.dragOffY;
                            placeReturnAnim.start();
                            placeCard.held = false;
                            const finalIdx = placeCard.index;
                            const startIdx = placeCard.pressIndex;
                            const fromId = placeCard.pressPlaceId;
                            root.placeDragging = false;
                            root.placeDragFrom = -1;
                            root.placeDragTo = -1;
                            root.placeDragOffsetY = 0;
                            if (commit && startIdx >= 0 && finalIdx >= 0 && startIdx !== finalIdx && fromId.length > 0) {
                                const list = root.visiblePlaces;
                                const toId = (list && finalIdx < list.length && list[finalIdx]) ? String(list[finalIdx].id || "") : "";
                                if (toId.length > 0 && fromId !== toId)
                                    root.placesModel.movePlace(fromId, toId);
                            } else {
                                root.syncPlacesModel();
                            }
                        }

                        onPressed: mouse => {
                            if (mouse.button === Qt.LeftButton) {
                                placeReturnAnim.stop();
                                placeContent.dragOffX = 0;
                                placeContent.dragOffY = 0;
                                placeCard.pressPos = Qt.point(mouse.x, mouse.y);
                                placeCard.lastMoveY = placeCard.y;
                                placeCard.pressIndex = placeCard.index;
                                placeCard.pressPlaceId = placeCard.placeId;
                                dragStarted = false;
                                suppressClick = false;
                            }
                        }

                        onPositionChanged: mouse => {
                            if ((mouse.buttons & Qt.LeftButton) && placesList.count > 1 && !(root.dragController && root.dragController.anyActive)) {
                                const dx = mouse.x - placeCard.pressPos.x;
                                const dy = mouse.y - placeCard.pressPos.y;
                                if (!dragStarted && (Math.abs(dy) > 6 || Math.abs(dx) > 6)) {
                                    dragStarted = true;
                                    suppressClick = true;
                                    placeCard.lastMoveY = placeCard.y;
                                    placeCard.held = true;
                                    root.placeDragging = true;
                                    placeContent.dragOffX = Qt.binding(() => {
                                        const maxOvershoot = Tokens.padding.extraExtraLarge;
                                        const mdx = placeState.mouseX - placeCard.pressPos.x;
                                        return root.dampOvershoot(Math.abs(mdx), maxOvershoot) * Math.sign(mdx);
                                    });
                                    placeContent.dragOffY = Qt.binding(() => {
                                        const maxOvershoot = Tokens.padding.extraLarge;
                                        const yDiff = placeCard.y - placeCard.lastMoveY;
                                        const mdy = placeState.mouseY - placeCard.pressPos.y - yDiff;
                                        const absY = placeCard.mapToItem(placesList.contentItem, 0, mdy).y;
                                        const maxY = Math.max(0, placesList.contentHeight - placeCard.height);
                                        if (absY < 0)
                                            return mdy - absY - root.dampOvershoot(-absY, maxOvershoot);
                                        if (absY > maxY)
                                            return mdy - absY + maxY + root.dampOvershoot(absY - maxY, maxOvershoot);
                                        return mdy;
                                    });
                                }
                                if (dragStarted) {
                                    placeCard.lastMoveY = placeCard.y;
                                    const absY = placeCard.mapToItem(placesList.contentItem, 0, mouse.y).y;
                                    const swap = placesList.itemAt(placesList.width * 0.5, absY);
                                    if (swap && swap !== placeCard) {
                                        const idx = placeCard.index;
                                        const swapIdx = swap.index;
                                        if (idx >= 0 && swapIdx >= 0 && idx !== swapIdx && swapIdx < placesListModel.count)
                                            placesListModel.move(idx, swapIdx, 1);
                                    }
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
                                root.emitSidebarNavigate(placeCard.path, placeCard.index);
                            }
                        }
                    }

                    Anim {
                        id: placeReturnAnim

                        target: placeContent
                        properties: "dragOffX,dragOffY"
                        to: 0
                    }

                    Item {
                        id: placeContent

                        property real dragOffX: 0
                        property real dragOffY: 0
                        readonly property bool floating: placeCard.held || placeReturnAnim.running

                        onFloatingChanged: root._floatingDragCount += floating ? 1 : -1
                        Component.onDestruction: {
                            if (floating)
                                root._floatingDragCount = Math.max(0, root._floatingDragCount - 1);
                        }

                        parent: floating ? dragOverlay : placeCard
                        width: placeCard.width
                        height: placeCard.height
                        x: floating ? (scrollArea.contentItem.x + navContent.x + placesList.x + placeCard.x + dragOffX) : 0
                        y: floating ? (scrollArea.contentItem.y + navContent.y + placesList.y + placeCard.y + dragOffY) : 0

                        Elevation {
                            anchors.fill: parent
                            radius: placeBg.topLeftRadius
                            level: 3
                            opacity: placeCard.held ? 1 : 0

                            Behavior on opacity {
                                Anim {
                                    type: Anim.SlowEffects
                                }
                            }
                        }

                        StyledRect {
                            id: placeBg

                            anchors.fill: parent
                            color: {
                                if (placeCard.isBeingDragged || placeCard.isDropTarget)
                                    return Colours.palette.m3primaryContainer;
                                return placeCard.selected ? Colours.ui.sidebarCardSelectedBg : Colours.ui.sidebarCardBg;
                            }
                            border.width: placeCard.isDropTarget ? 1.5 : 0
                            border.color: Colours.palette.m3primary

                            topLeftRadius: placeState.pressed ? Tokens.rounding.medium : (placeCard.selected || placeCard.isBeingDragged) ? placeCard.outerR : placeCard.isFirst ? placeCard.outerR : Tokens.rounding.extraSmall
                            topRightRadius: placeState.pressed ? Tokens.rounding.medium : (placeCard.selected || placeCard.isBeingDragged) ? placeCard.outerR : placeCard.isFirst ? placeCard.outerR : Tokens.rounding.extraSmall
                            bottomLeftRadius: placeState.pressed ? Tokens.rounding.medium : (placeCard.selected || placeCard.isBeingDragged) ? placeCard.outerR : placeCard.isLast ? placeCard.outerR : Tokens.rounding.extraSmall
                            bottomRightRadius: placeState.pressed ? Tokens.rounding.medium : (placeCard.selected || placeCard.isBeingDragged) ? placeCard.outerR : placeCard.isLast ? placeCard.outerR : Tokens.rounding.extraSmall

                            RadiusBehavior on topLeftRadius {}
                            RadiusBehavior on topRightRadius {}
                            RadiusBehavior on bottomLeftRadius {}
                            RadiusBehavior on bottomRightRadius {}
                        }

                        MouseArea {
                            anchors.fill: parent
                            acceptedButtons: Qt.NoButton
                            hoverEnabled: true
                            cursorShape: placeState.pressed ? Qt.ClosedHandCursor : Qt.PointingHandCursor

                            StyledRect {
                                anchors.fill: parent
                                topLeftRadius: placeBg.topLeftRadius
                                topRightRadius: placeBg.topRightRadius
                                bottomLeftRadius: placeBg.bottomLeftRadius
                                bottomRightRadius: placeBg.bottomRightRadius
                                color: placeCard.isBeingDragged
                                    ? Colours.palette.m3onPrimaryContainer
                                    : (placeCard.selected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface)
                                opacity: parent.containsMouse && !placeCard.held ? 0.08 : 0

                                Behavior on opacity {
                                    Anim {
                                        type: Anim.DefaultEffects
                                    }
                                }
                            }
                        }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Tokens.padding.small
                        anchors.rightMargin: root.compact ? 0 : Tokens.padding.medium
                        spacing: Tokens.spacing.medium
                        clip: true

                        StyledRect {
                            Layout.alignment: Qt.AlignVCenter
                            Layout.preferredWidth: Tokens.dp(32)
                            Layout.minimumWidth: Tokens.dp(32)
                            Layout.preferredHeight: Tokens.dp(32)
                            implicitWidth: Tokens.dp(32)
                            implicitHeight: Tokens.dp(32)
                            radius: Tokens.rounding.full
                            color: placeCard.isBeingDragged
                                ? Qt.alpha(Colours.palette.m3onPrimaryContainer, 0.14)
                                : (placeCard.selected ? Colours.ui.sidebarIconSelectedBg : Colours.ui.sidebarIconBg)

                            MaterialIcon {
                                anchors.centerIn: parent
                                text: placeCard.icon
                                color: placeCard.isBeingDragged
                                    ? Colours.palette.m3onPrimaryContainer
                                    : (placeCard.selected ? Colours.ui.sidebarIconSelectedFg : Colours.ui.sidebarIconFg)
                                fontStyle: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                                grade: 25
                                fill: 1
                            }
                        }

                        TextMetrics {
                            id: placeTxtMetrics
                            font: Tokens.font.body.medium
                            text: placeCard.label
                        }

                        StyledText {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            opacity: root.compact ? 0 : (1.0 - root.compactResist * 0.45)
                            visible: opacity > 0.01
                            text: placeCard.label
                            font: Tokens.font.body.medium
                            color: placeCard.isBeingDragged
                                ? Colours.palette.m3onPrimaryContainer
                                : (placeCard.selected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface)
                            elide: Text.ElideRight

                            Behavior on opacity {
                                Anim {
                                    type: Anim.FastEffects
                                }
                            }
                        }

                        StyledRect {
                            readonly property int badgeH: Tokens.dp(24)
                            readonly property int badgeW: placeCard.badgeCount < 10
                                ? badgeH
                                : Math.max(badgeH, Math.ceil(badgeLbl.implicitWidth) + Tokens.dp(14))

                            Layout.alignment: Qt.AlignVCenter
                            Layout.preferredHeight: badgeH
                            Layout.minimumHeight: badgeH
                            Layout.maximumHeight: badgeH
                            Layout.preferredWidth: badgeW
                            Layout.minimumWidth: badgeW
                            visible: !root.compact && placeCard.badgeCount > 0 && root.width >= (placeTxtMetrics.width + badgeW + Tokens.dp(92))
                            opacity: 1.0 - root.compactResist * 0.45
                            implicitHeight: badgeH
                            implicitWidth: badgeW
                            radius: Math.round(height * 0.5)
                            color: placeCard.isBeingDragged
                                ? Qt.alpha(Colours.palette.m3onPrimaryContainer, 0.14)
                                : (placeCard.selected ? Colours.palette.m3primary : Colours.ui.trashBadgeBg)

                            FontMetrics {
                                id: badgeFm
                                font: badgeLbl.font
                            }

                            TextMetrics {
                                id: badgeTm
                                font: badgeLbl.font
                                text: badgeLbl.text
                            }

                            StyledText {
                                id: badgeLbl

                                anchors.centerIn: parent
                                anchors.horizontalCenterOffset: (width > 0 && badgeTm.tightBoundingRect.width > 0)
                                    ? Math.round(width / 2 - (badgeTm.tightBoundingRect.x + badgeTm.tightBoundingRect.width / 2)) : 0
                                anchors.verticalCenterOffset: (height > 0 && badgeTm.tightBoundingRect.height > 0)
                                    ? Math.round(height / 2 - (badgeFm.ascent + badgeTm.tightBoundingRect.y + badgeTm.tightBoundingRect.height / 2)) : 0
                                text: placeCard.badgeCount
                                font: Tokens.font.badge(12 * Tokens.uiScale, 600)
                                color: placeCard.isBeingDragged
                                    ? Colours.palette.m3onPrimaryContainer
                                    : (placeCard.selected ? Colours.palette.m3onPrimary : Colours.ui.trashBadgeFg)
                            }
                        }
                    }
                    }
                }
            }

            // Bookmarks
            SectionHeader {
                visible: bmList.count > 0 && !root.compact
                opacity: 1.0 - root.compactResist * 0.45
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
                clip: false
                z: root.bmDragging ? 5 : 0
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
                move: Transition {
                    enabled: Tokens.animationsEnabled && root._readyForAnim
                    Anim { properties: "opacity"; type: Anim.DefaultEffects; to: 1 }
                    Anim { properties: "y" }
                }
                displaced: Transition {
                    enabled: Tokens.animationsEnabled && root._readyForAnim
                    Anim { properties: "opacity"; type: Anim.DefaultEffects; to: 1 }
                    Anim { properties: "y" }
                }

                delegate: Item {
                    id: bmCard

                    required property int index
                    required property string label
                    required property string path
                    required property string customIcon

                    property bool held: false
                    property point pressPos: Qt.point(0, 0)
                    property real lastMoveY: 0
                    property int pressIndex: -1
                    readonly property bool hasCustomIcon: bmCard.customIcon.length > 0
                    readonly property bool selected: !root.settingsActive && root.tabModel.activePath === path
                    readonly property bool isFirst: index === 0
                    readonly property bool isLast: index === bmList.count - 1
                    readonly property bool isBeingDragged: held
                    readonly property bool isDropTarget: root.dragController !== null
                        && root.dragController.anyActive
                        && root.dragController.hoveredTargetZone === "sidebar"
                        && root.dragController.hoveredTargetPath === path
                    readonly property real outerR: root.compact ? Math.round(height * 0.5) : Tokens.rounding.extraLarge

                    width: bmList.width
                    height: Tokens.dp(48)
                    implicitHeight: Tokens.dp(48)
                    z: (held || bmReturnAnim.running) ? 20 : 0

                    StyledRect {
                        id: bmPlaceholder

                        anchors.fill: parent
                        color: Colours.palette.m3primary
                        topLeftRadius: bmCard.isFirst ? bmCard.outerR : Tokens.rounding.extraSmall
                        topRightRadius: bmCard.isFirst ? bmCard.outerR : Tokens.rounding.extraSmall
                        bottomLeftRadius: bmCard.isLast ? bmCard.outerR : Tokens.rounding.extraSmall
                        bottomRightRadius: bmCard.isLast ? bmCard.outerR : Tokens.rounding.extraSmall
                        opacity: bmCard.held ? 0.1 : 0

                        Behavior on opacity {
                            Anim {
                                type: Anim.SlowEffects
                            }
                        }
                    }

                    MouseArea {
                        id: bmState

                        anchors.fill: parent
                        acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                        preventStealing: true

                        property bool dragStarted: false
                        property bool suppressClick: false

                        function finishBmDrag(commit: bool): void {
                            if (!dragStarted)
                                return;
                            dragStarted = false;
                            bmContent.dragOffX = bmContent.dragOffX;
                            bmContent.dragOffY = bmContent.dragOffY;
                            bmReturnAnim.start();
                            bmCard.held = false;
                            const startIdx = bmCard.pressIndex;
                            const finalIdx = bmCard.index;
                            root.bmDragging = false;
                            root.bmDragFrom = -1;
                            root.bmDragTo = -1;
                            root.bmDragOffsetY = 0;
                            if (commit && startIdx >= 0 && finalIdx >= 0 && startIdx !== finalIdx)
                                root.placesModel.moveBookmark(startIdx, finalIdx);
                            else
                                root.syncBookmarksModel();
                        }

                        onPressed: mouse => {
                            if (mouse.button === Qt.LeftButton) {
                                bmReturnAnim.stop();
                                bmContent.dragOffX = 0;
                                bmContent.dragOffY = 0;
                                bmCard.pressPos = Qt.point(mouse.x, mouse.y);
                                bmCard.lastMoveY = bmCard.y;
                                bmCard.pressIndex = bmCard.index;
                                dragStarted = false;
                                suppressClick = false;
                            }
                        }

                        onPositionChanged: mouse => {
                            if ((mouse.buttons & Qt.LeftButton) && bmList.count > 1 && !(root.dragController && root.dragController.anyActive)) {
                                const dx = mouse.x - bmCard.pressPos.x;
                                const dy = mouse.y - bmCard.pressPos.y;
                                if (!dragStarted && (Math.abs(dy) > 6 || Math.abs(dx) > 6)) {
                                    dragStarted = true;
                                    suppressClick = true;
                                    bmCard.lastMoveY = bmCard.y;
                                    bmCard.held = true;
                                    root.bmDragging = true;
                                    bmContent.dragOffX = Qt.binding(() => {
                                        const maxOvershoot = Tokens.padding.extraExtraLarge;
                                        const mdx = bmState.mouseX - bmCard.pressPos.x;
                                        return root.dampOvershoot(Math.abs(mdx), maxOvershoot) * Math.sign(mdx);
                                    });
                                    bmContent.dragOffY = Qt.binding(() => {
                                        const maxOvershoot = Tokens.padding.extraLarge;
                                        const yDiff = bmCard.y - bmCard.lastMoveY;
                                        const mdy = bmState.mouseY - bmCard.pressPos.y - yDiff;
                                        const absY = bmCard.mapToItem(bmList.contentItem, 0, mdy).y;
                                        const maxY = Math.max(0, bmList.contentHeight - bmCard.height);
                                        if (absY < 0)
                                            return mdy - absY - root.dampOvershoot(-absY, maxOvershoot);
                                        if (absY > maxY)
                                            return mdy - absY + maxY + root.dampOvershoot(absY - maxY, maxOvershoot);
                                        return mdy;
                                    });
                                }
                                if (dragStarted) {
                                    bmCard.lastMoveY = bmCard.y;
                                    const absY = bmCard.mapToItem(bmList.contentItem, 0, mouse.y).y;
                                    const swap = bmList.itemAt(bmList.width * 0.5, absY);
                                    if (swap && swap !== bmCard) {
                                        const idx = bmCard.index;
                                        const swapIdx = swap.index;
                                        if (idx >= 0 && swapIdx >= 0 && idx !== swapIdx && swapIdx < bookmarksListModel.count)
                                            bookmarksListModel.move(idx, swapIdx, 1);
                                    }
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
                                root.emitSidebarNavigate(bmCard.path, placesListModel.count + bmCard.index);
                            }
                        }
                    }

                    Anim {
                        id: bmReturnAnim

                        target: bmContent
                        properties: "dragOffX,dragOffY"
                        to: 0
                    }

                    Item {
                        id: bmContent

                        property real dragOffX: 0
                        property real dragOffY: 0
                        readonly property bool floating: bmCard.held || bmReturnAnim.running

                        onFloatingChanged: root._floatingDragCount += floating ? 1 : -1
                        Component.onDestruction: {
                            if (floating)
                                root._floatingDragCount = Math.max(0, root._floatingDragCount - 1);
                        }

                        parent: floating ? dragOverlay : bmCard
                        width: bmCard.width
                        height: bmCard.height
                        x: floating ? (scrollArea.contentItem.x + navContent.x + bmList.x + bmCard.x + dragOffX) : 0
                        y: floating ? (scrollArea.contentItem.y + navContent.y + bmList.y + bmCard.y + dragOffY) : 0

                        Elevation {
                            anchors.fill: parent
                            radius: bmBg.topLeftRadius
                            level: 3
                            opacity: bmCard.held ? 1 : 0

                            Behavior on opacity {
                                Anim {
                                    type: Anim.SlowEffects
                                }
                            }
                        }

                        StyledRect {
                            id: bmBg

                            anchors.fill: parent
                            color: {
                                if (bmCard.isBeingDragged || bmCard.isDropTarget)
                                    return Colours.palette.m3primaryContainer;
                                return bmCard.selected ? Colours.ui.sidebarCardSelectedBg : Colours.ui.sidebarCardBg;
                            }
                            border.width: bmCard.isDropTarget ? 1.5 : 0
                            border.color: Colours.palette.m3primary

                            topLeftRadius: bmState.pressed ? Tokens.rounding.medium : (bmCard.selected || bmCard.isBeingDragged) ? bmCard.outerR : bmCard.isFirst ? bmCard.outerR : Tokens.rounding.extraSmall
                            topRightRadius: bmState.pressed ? Tokens.rounding.medium : (bmCard.selected || bmCard.isBeingDragged) ? bmCard.outerR : bmCard.isFirst ? bmCard.outerR : Tokens.rounding.extraSmall
                            bottomLeftRadius: bmState.pressed ? Tokens.rounding.medium : (bmCard.selected || bmCard.isBeingDragged) ? bmCard.outerR : bmCard.isLast ? bmCard.outerR : Tokens.rounding.extraSmall
                            bottomRightRadius: bmState.pressed ? Tokens.rounding.medium : (bmCard.selected || bmCard.isBeingDragged) ? bmCard.outerR : bmCard.isLast ? bmCard.outerR : Tokens.rounding.extraSmall

                            RadiusBehavior on topLeftRadius {}
                            RadiusBehavior on topRightRadius {}
                            RadiusBehavior on bottomLeftRadius {}
                            RadiusBehavior on bottomRightRadius {}
                        }

                        MouseArea {
                            anchors.fill: parent
                            acceptedButtons: Qt.NoButton
                            hoverEnabled: true
                            cursorShape: bmState.pressed ? Qt.ClosedHandCursor : Qt.PointingHandCursor

                            StyledRect {
                                anchors.fill: parent
                                topLeftRadius: bmBg.topLeftRadius
                                topRightRadius: bmBg.topRightRadius
                                bottomLeftRadius: bmBg.bottomLeftRadius
                                bottomRightRadius: bmBg.bottomRightRadius
                                color: bmCard.isBeingDragged
                                    ? Colours.palette.m3onPrimaryContainer
                                    : (bmCard.selected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface)
                                opacity: parent.containsMouse && !bmCard.held ? 0.08 : 0

                                Behavior on opacity {
                                    Anim {
                                        type: Anim.DefaultEffects
                                    }
                                }
                            }
                        }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Tokens.padding.small
                        anchors.rightMargin: root.compact ? 0 : Tokens.padding.medium
                        spacing: Tokens.spacing.medium
                        clip: true

                        StyledRect {
                            Layout.alignment: Qt.AlignVCenter
                            Layout.preferredWidth: Tokens.dp(32)
                            Layout.minimumWidth: Tokens.dp(32)
                            Layout.preferredHeight: Tokens.dp(32)
                            implicitWidth: Tokens.dp(32)
                            implicitHeight: Tokens.dp(32)
                            radius: Tokens.rounding.full
                            color: bmCard.isBeingDragged
                                ? Qt.alpha(Colours.palette.m3onPrimaryContainer, 0.14)
                                : (bmCard.selected ? Colours.ui.sidebarIconSelectedBg : Colours.ui.bookmarkIconBg)

                            MaterialIcon {
                                anchors.centerIn: parent
                                opacity: (bmCard.hasCustomIcon || !root.compact) ? 1 : 0
                                visible: opacity > 0.01
                                text: bmCard.hasCustomIcon ? bmCard.customIcon : "bookmark"
                                color: bmCard.isBeingDragged
                                    ? Colours.palette.m3onPrimaryContainer
                                    : (bmCard.selected ? Colours.ui.sidebarIconSelectedFg : Colours.ui.bookmarkIconFg)
                                fontStyle: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                                grade: 25
                                fill: 1

                                Behavior on opacity {
                                    Anim {
                                        type: Anim.FastEffects
                                    }
                                }
                            }

                            FontMetrics {
                                id: bmInitialFm
                                font: bmInitialLbl.font
                            }

                            TextMetrics {
                                id: bmInitialTm
                                font: bmInitialLbl.font
                                text: bmInitialLbl.text
                            }

                            StyledText {
                                id: bmInitialLbl

                                anchors.centerIn: parent
                                anchors.horizontalCenterOffset: (width > 0 && bmInitialTm.tightBoundingRect.width > 0)
                                    ? Math.round(width / 2 - (bmInitialTm.tightBoundingRect.x + bmInitialTm.tightBoundingRect.width / 2)) : 0
                                anchors.verticalCenterOffset: (height > 0 && bmInitialTm.tightBoundingRect.height > 0)
                                    ? Math.round(height / 2 - (bmInitialFm.ascent + bmInitialTm.tightBoundingRect.y + bmInitialTm.tightBoundingRect.height / 2)) : 0
                                opacity: (!bmCard.hasCustomIcon && root.compact) ? 1 : 0
                                visible: opacity > 0.01
                                text: {
                                    const s = String(bmCard.label || "").trim();
                                    return s.length > 0 ? s.charAt(0).toUpperCase() : "•";
                                }
                                font: Tokens.font.badge(16 * Tokens.uiScale)
                                color: bmCard.isBeingDragged
                                    ? Colours.palette.m3onPrimaryContainer
                                    : (bmCard.selected ? Colours.ui.sidebarIconSelectedFg : Colours.ui.bookmarkIconFg)

                                Behavior on opacity {
                                    Anim {
                                        type: Anim.FastEffects
                                    }
                                }
                            }
                        }

                        StyledText {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            opacity: root.compact ? 0 : (1.0 - root.compactResist * 0.45)
                            visible: opacity > 0.01
                            text: bmCard.label
                            font: Tokens.font.body.medium
                            color: bmCard.isBeingDragged
                                ? Colours.palette.m3onPrimaryContainer
                                : (bmCard.selected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface)
                            elide: Text.ElideRight

                            Behavior on opacity {
                                Anim {
                                    type: Anim.FastEffects
                                }
                            }
                        }
                    }
                    }
                }
            }

            // Deduplicated Drives with Caelestia Performance-style straight StyledProgressBar / compact CircularProgress
            SectionHeader {
                visible: drvList.count > 0 && !root.compact
                opacity: 1.0 - root.compactResist * 0.45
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
                clip: false
                z: root.drvDragging ? 5 : 0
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
                move: Transition {
                    enabled: Tokens.animationsEnabled && root._readyForAnim
                    Anim { properties: "opacity"; type: Anim.DefaultEffects; to: 1 }
                    Anim { properties: "y" }
                }
                displaced: Transition {
                    enabled: Tokens.animationsEnabled && root._readyForAnim
                    Anim { properties: "opacity"; type: Anim.DefaultEffects; to: 1 }
                    Anim { properties: "y" }
                }

                delegate: Item {
                    id: drvCard

                    required property int index
                    required property string driveId
                    required property string ejectState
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
                            driveId: drvCard.driveId,
                            ejectState: drvCard.ejectState,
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

                    property bool held: false
                    property point pressPos: Qt.point(0, 0)
                    property real lastMoveY: 0
                    property int pressIndex: -1
                    property string pressDriveId: ""
                    readonly property bool selected: !root.settingsActive && isMounted && root.tabModel.activePath === mountPoint
                    readonly property bool isFirst: index === 0
                    readonly property bool isLast: index === drvList.count - 1
                    readonly property bool isBeingDragged: held
                    readonly property real ratio: Math.max(0, Math.min(1, usageRatio))
                    readonly property bool isDropTarget: isMounted
                        && root.dragController !== null
                        && root.dragController.anyActive
                        && root.dragController.hoveredTargetZone === "sidebar"
                        && root.dragController.hoveredTargetPath === mountPoint
                    readonly property real outerR: root.compact ? Math.round(height * 0.5) : Tokens.rounding.extraLarge

                    width: drvList.width
                    height: root.compact ? Tokens.dp(48) : (drvCol.implicitHeight + Tokens.padding.medium * 2)
                    implicitHeight: height
                    z: (held || drvReturnAnim.running) ? 20 : 0

                    Behavior on height {
                        enabled: Tokens.animationsEnabled
                        NumberAnimation { duration: Math.round(220 * Tokens.anim.durations.scale); easing.type: Easing.OutCubic }
                    }

                    StyledRect {
                        id: drvPlaceholder

                        anchors.fill: parent
                        color: Colours.palette.m3primary
                        topLeftRadius: drvCard.isFirst ? drvCard.outerR : Tokens.rounding.extraSmall
                        topRightRadius: drvCard.isFirst ? drvCard.outerR : Tokens.rounding.extraSmall
                        bottomLeftRadius: drvCard.isLast ? drvCard.outerR : Tokens.rounding.extraSmall
                        bottomRightRadius: drvCard.isLast ? drvCard.outerR : Tokens.rounding.extraSmall
                        opacity: drvCard.held ? 0.1 : 0

                        Behavior on opacity {
                            Anim {
                                type: Anim.SlowEffects
                            }
                        }
                    }

                    MouseArea {
                        id: drvState

                        anchors.fill: parent
                        acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                        preventStealing: true

                        property bool dragStarted: false
                        property bool suppressClick: false

                        function finishDrvDrag(commit: bool): void {
                            if (!dragStarted)
                                return;
                            dragStarted = false;
                            drvContent.dragOffX = drvContent.dragOffX;
                            drvContent.dragOffY = drvContent.dragOffY;
                            drvReturnAnim.start();
                            drvCard.held = false;
                            const startIdx = drvCard.pressIndex;
                            const finalIdx = drvCard.index;
                            const fromId = drvCard.pressDriveId;
                            root.drvDragging = false;
                            root.drvDragFrom = -1;
                            root.drvDragTo = -1;
                            root.drvDragOffsetY = 0;
                            if (commit && startIdx >= 0 && finalIdx >= 0 && startIdx !== finalIdx && fromId.length > 0) {
                                const list = root.placesModel ? (root.placesModel.drives || []) : [];
                                const toId = (list && finalIdx < list.length && list[finalIdx]) ? String(list[finalIdx].driveId || "") : "";
                                if (toId.length > 0 && fromId !== toId)
                                    root.placesModel.moveDrive(fromId, toId);
                            } else {
                                root.syncDrivesModel();
                            }
                        }

                        onPressed: mouse => {
                            if (mouse.button === Qt.LeftButton && drvCard.ejectState.length === 0) {
                                drvReturnAnim.stop();
                                drvContent.dragOffX = 0;
                                drvContent.dragOffY = 0;
                                drvCard.pressPos = Qt.point(mouse.x, mouse.y);
                                drvCard.lastMoveY = drvCard.y;
                                drvCard.pressIndex = drvCard.index;
                                drvCard.pressDriveId = drvCard.driveId;
                                dragStarted = false;
                                suppressClick = false;
                            }
                        }

                        onPositionChanged: mouse => {
                            if ((mouse.buttons & Qt.LeftButton) && drvList.count > 1 && drvCard.ejectState.length === 0
                                && !(root.dragController && root.dragController.anyActive)) {
                                const dx = mouse.x - drvCard.pressPos.x;
                                const dy = mouse.y - drvCard.pressPos.y;
                                if (!dragStarted && (Math.abs(dy) > 6 || Math.abs(dx) > 6)) {
                                    dragStarted = true;
                                    suppressClick = true;
                                    drvCard.lastMoveY = drvCard.y;
                                    drvCard.held = true;
                                    root.drvDragging = true;
                                    drvContent.dragOffX = Qt.binding(() => {
                                        const maxOvershoot = Tokens.padding.extraExtraLarge;
                                        const mdx = drvState.mouseX - drvCard.pressPos.x;
                                        return root.dampOvershoot(Math.abs(mdx), maxOvershoot) * Math.sign(mdx);
                                    });
                                    drvContent.dragOffY = Qt.binding(() => {
                                        const maxOvershoot = Tokens.padding.extraLarge;
                                        const yDiff = drvCard.y - drvCard.lastMoveY;
                                        const mdy = drvState.mouseY - drvCard.pressPos.y - yDiff;
                                        const absY = drvCard.mapToItem(drvList.contentItem, 0, mdy).y;
                                        const maxY = Math.max(0, drvList.contentHeight - drvCard.height);
                                        if (absY < 0)
                                            return mdy - absY - root.dampOvershoot(-absY, maxOvershoot);
                                        if (absY > maxY)
                                            return mdy - absY + maxY + root.dampOvershoot(absY - maxY, maxOvershoot);
                                        return mdy;
                                    });
                                }
                                if (dragStarted) {
                                    drvCard.lastMoveY = drvCard.y;
                                    const absY = drvCard.mapToItem(drvList.contentItem, 0, mouse.y).y;
                                    const swap = drvList.itemAt(drvList.width * 0.5, absY);
                                    if (swap && swap !== drvCard) {
                                        const idx = drvCard.index;
                                        const swapIdx = swap.index;
                                        const canSwap = swapIdx > idx
                                            ? (absY >= swap.y + Math.max(swap.height * 0.35, swap.height - drvCard.height + 4))
                                            : (absY <= swap.y + Math.min(swap.height * 0.65, drvCard.height - 4));
                                        if (canSwap && idx >= 0 && swapIdx >= 0 && idx !== swapIdx && swapIdx < drivesListModel.count)
                                            drivesListModel.move(idx, swapIdx, 1);
                                    }
                                }
                            }
                        }

                        onReleased: finishDrvDrag(true)
                        onCanceled: finishDrvDrag(false)

                        onClicked: mouse => {
                            if (suppressClick) {
                                suppressClick = false;
                                return;
                            }
                            if (drvCard.ejectState.length > 0)
                                return;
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
                                    root.emitSidebarNavigate(drvCard.mountPoint, placesListModel.count + bookmarksListModel.count + drvCard.index);
                            } else if (drvCard.dbusObjectPath.length > 0) {
                                root.placesModel.mountDrive(drvCard.dbusObjectPath);
                            }
                        }
                    }

                    Anim {
                        id: drvReturnAnim

                        target: drvContent
                        properties: "dragOffX,dragOffY"
                        to: 0
                    }

                    Item {
                        id: drvContent

                        property real dragOffX: 0
                        property real dragOffY: 0
                        readonly property bool floating: drvCard.held || drvReturnAnim.running

                        onFloatingChanged: root._floatingDragCount += floating ? 1 : -1
                        Component.onDestruction: {
                            if (floating)
                                root._floatingDragCount = Math.max(0, root._floatingDragCount - 1);
                        }

                        parent: floating ? dragOverlay : drvCard
                        width: drvCard.width
                        height: drvCard.height
                        x: floating ? (scrollArea.contentItem.x + navContent.x + drvList.x + drvCard.x + dragOffX) : 0
                        y: floating ? (scrollArea.contentItem.y + navContent.y + drvList.y + drvCard.y + dragOffY) : 0

                        Elevation {
                            anchors.fill: parent
                            radius: drvBg.topLeftRadius
                            level: 3
                            opacity: drvCard.held ? 1 : 0

                            Behavior on opacity {
                                Anim {
                                    type: Anim.SlowEffects
                                }
                            }
                        }

                        StyledRect {
                            id: drvBg

                            anchors.fill: parent
                            color: {
                                if (drvCard.isBeingDragged || drvCard.isDropTarget)
                                    return Colours.palette.m3primaryContainer;
                                return drvCard.selected ? Colours.ui.sidebarCardSelectedBg : Colours.ui.sidebarCardBg;
                            }
                            border.width: drvCard.isDropTarget ? 1.5 : 0
                            border.color: Colours.palette.m3primary

                            topLeftRadius: drvState.pressed ? Tokens.rounding.medium : (drvCard.selected || drvCard.isBeingDragged) ? drvCard.outerR : drvCard.isFirst ? drvCard.outerR : Tokens.rounding.extraSmall
                            topRightRadius: drvState.pressed ? Tokens.rounding.medium : (drvCard.selected || drvCard.isBeingDragged) ? drvCard.outerR : drvCard.isFirst ? drvCard.outerR : Tokens.rounding.extraSmall
                            bottomLeftRadius: drvState.pressed ? Tokens.rounding.medium : (drvCard.selected || drvCard.isBeingDragged) ? drvCard.outerR : drvCard.isLast ? drvCard.outerR : Tokens.rounding.extraSmall
                            bottomRightRadius: drvState.pressed ? Tokens.rounding.medium : (drvCard.selected || drvCard.isBeingDragged) ? drvCard.outerR : drvCard.isLast ? drvCard.outerR : Tokens.rounding.extraSmall

                            RadiusBehavior on topLeftRadius {}
                            RadiusBehavior on topRightRadius {}
                            RadiusBehavior on bottomLeftRadius {}
                            RadiusBehavior on bottomRightRadius {}
                        }

                        MouseArea {
                            anchors.fill: parent
                            acceptedButtons: Qt.NoButton
                            hoverEnabled: true
                            cursorShape: drvState.pressed ? Qt.ClosedHandCursor : Qt.PointingHandCursor

                            StyledRect {
                                anchors.fill: parent
                                topLeftRadius: drvBg.topLeftRadius
                                topRightRadius: drvBg.topRightRadius
                                bottomLeftRadius: drvBg.bottomLeftRadius
                                bottomRightRadius: drvBg.bottomRightRadius
                                color: drvCard.isBeingDragged
                                    ? Colours.palette.m3onPrimaryContainer
                                    : (drvCard.selected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface)
                                opacity: parent.containsMouse && !drvCard.held ? 0.08 : 0

                                Behavior on opacity {
                                    Anim {
                                        type: Anim.DefaultEffects
                                    }
                                }
                            }
                        }

                    ColumnLayout {
                        id: drvCol

                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.leftMargin: Tokens.dp(5)
                        anchors.rightMargin: root.compact ? 0 : Tokens.padding.medium
                        spacing: root.compact ? 0 : Tokens.spacing.small
                        clip: true

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Tokens.spacing.medium - Tokens.dp(3)

                            Item {
                                readonly property bool showRing: root.compact
                                    && drvCard.isMounted
                                    && drvCard.bytesTotal > 0
                                    && !drvCard.isLoop
                                    && !drvCard.isReadOnly

                                Layout.alignment: Qt.AlignVCenter
                                Layout.preferredWidth: Tokens.dp(38)
                                Layout.minimumWidth: Tokens.dp(38)
                                Layout.preferredHeight: Tokens.dp(38)
                                implicitWidth: Tokens.dp(38)
                                implicitHeight: Tokens.dp(38)

                                CircularProgress {
                                    anchors.fill: parent
                                    opacity: parent.showRing ? 1 : 0
                                    visible: opacity > 0.01
                                    implicitSize: Tokens.dp(38)
                                    strokeWidth: Tokens.dp(3)
                                    padding: 0
                                    spacing: Tokens.dp(2)
                                    startAngle: -225
                                    sweepAngle: 270
                                    wavy: false
                                    value: parent.showRing ? drvCard.ratio : 0
                                    fgColour: drvCard.isBeingDragged
                                        ? Colours.palette.m3onPrimaryContainer
                                        : (drvCard.ratio > 0.9 ? Colours.palette.m3error : Colours.ui.storageBarFill)
                                    bgColour: drvCard.isBeingDragged
                                        ? Qt.alpha(Colours.palette.m3onPrimaryContainer, 0.22)
                                        : (drvCard.selected
                                            ? Qt.alpha(Colours.palette.m3onSecondaryContainer, 0.22)
                                            : Colours.palette.m3secondaryContainer)

                                    Behavior on opacity {
                                        Anim {
                                            type: Anim.FastEffects
                                        }
                                    }
                                }

                                StyledRect {
                                    anchors.centerIn: parent
                                    width: parent.showRing ? Tokens.dp(24) : Tokens.dp(32)
                                    height: width
                                    radius: Tokens.rounding.full
                                    color: drvCard.isBeingDragged
                                        ? Qt.alpha(Colours.palette.m3onPrimaryContainer, 0.14)
                                        : (drvCard.selected
                                            ? Colours.ui.sidebarIconSelectedBg
                                            : (drvCard.locked ? Colours.ui.driveEncryptedIconBg : Colours.ui.driveNormalIconBg))

                                    Behavior on width {
                                        Anim {
                                            type: Anim.FastSpatial
                                        }
                                    }

                                    MaterialIcon {
                                        anchors.centerIn: parent
                                        opacity: drvCard.ejectState.length === 0 ? 1 : 0
                                        visible: opacity > 0.01
                                        text: drvCard.icon
                                        color: drvCard.isBeingDragged
                                            ? Colours.palette.m3onPrimaryContainer
                                            : (drvCard.selected
                                                ? Colours.ui.sidebarIconSelectedFg
                                                : (drvCard.locked ? Colours.ui.driveEncryptedIconFg : Colours.ui.driveNormalIconFg))
                                        fontStyle: parent.parent.showRing
                                            ? Tokens.font.icon.size(14 * Tokens.uiScale).build()
                                            : Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                                        grade: 25
                                        fill: 1

                                        Behavior on opacity {
                                            Anim {
                                                type: Anim.FastEffects
                                            }
                                        }
                                    }

                                    LoadingIndicator {
                                        anchors.centerIn: parent
                                        visible: drvCard.ejectState === "ejecting"
                                        animated: visible
                                        color: drvCard.selected ? Colours.palette.m3onPrimary : Colours.palette.m3primary
                                        implicitSize: parent.parent.showRing ? Tokens.dp(18) : Tokens.dp(22)
                                    }

                                    MaterialIcon {
                                        anchors.centerIn: parent
                                        opacity: drvCard.ejectState === "ejected" ? 1 : 0
                                        visible: opacity > 0.01
                                        scale: drvCard.ejectState === "ejected" ? 1 : 0.7
                                        text: "task_alt"
                                        color: drvCard.selected
                                            ? Colours.palette.m3onPrimary
                                            : Colours.palette.m3onSecondaryContainer
                                        fontStyle: parent.parent.showRing
                                            ? Tokens.font.icon.size(14 * Tokens.uiScale).build()
                                            : Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                                        grade: 25
                                        fill: 1

                                        Behavior on opacity {
                                            Anim {
                                                type: Anim.FastEffects
                                            }
                                        }
                                        Behavior on scale {
                                            Anim {
                                                type: Anim.FastSpatial
                                            }
                                        }
                                    }
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                opacity: root.compact ? 0 : (1.0 - root.compactResist * 0.45)
                                visible: opacity > 0.01
                                spacing: 0

                                Behavior on opacity {
                                    Anim {
                                        type: Anim.FastEffects
                                    }
                                }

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
                                    color: drvCard.isBeingDragged
                                        ? Colours.palette.m3onPrimaryContainer
                                        : (drvCard.selected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface)
                                    elide: Text.ElideRight
                                }

                                StyledText {
                                    Layout.fillWidth: true
                                    text: drvCard.formattedUsage
                                    font: Tokens.font.label.small
                                    color: drvCard.isBeingDragged
                                        ? Qt.alpha(Colours.palette.m3onPrimaryContainer, 0.8)
                                        : (drvCard.selected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurfaceVariant)
                                    elide: Text.ElideRight
                                }
                            }

                            IconButton {
                                readonly property bool isUsbOrCard: drvCard.isUsbOrCard
                                readonly property bool canUnmount: Boolean(drvCard.isMounted && drvCard.mountPoint !== "/")
                                visible: !root.compact
                                    && drvCard.ejectState.length === 0
                                    && drvCard.isMounted
                                    && !drvCard.locked
                                    && (isUsbOrCard || canUnmount)
                                    && drvCard.dbusObjectPath.length > 0
                                    && root.width >= (Math.max(drvNameMetrics.width, drvUsageMetrics.width) + Tokens.dp(116))
                                opacity: 1.0 - root.compactResist * 0.45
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
                            opacity: 1.0 - root.compactResist * 0.45
                            Layout.fillWidth: true
                            Layout.leftMargin: Tokens.padding.medium - Tokens.dp(5)
                            implicitHeight: 6
                            wavy: false
                            animated: false
                            value: drvCard.ratio
                            fgColour: drvCard.isBeingDragged
                                ? Colours.palette.m3onPrimaryContainer
                                : (drvCard.ratio > 0.9 ? Colours.palette.m3error : Colours.ui.storageBarFill)
                            bgColour: drvCard.isBeingDragged
                                ? Qt.alpha(Colours.palette.m3onPrimaryContainer, 0.22)
                                : (drvCard.selected
                                    ? Qt.alpha(Colours.palette.m3onSecondaryContainer, 0.22)
                                    : Colours.palette.m3secondaryContainer)
                        }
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

        Item {
            id: dragOverlay

            anchors.fill: parent
            z: 50
            clip: false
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
