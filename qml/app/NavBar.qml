pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import Nest.Core
import Nest.Components

RowLayout {
    id: root

    required property TabModel tabModel
    property var placesModel: null
    property var dragController: null
    property bool isPickerMode: false

    readonly property var displayCrumbs: {
        const raw = root.tabModel ? root.tabModel.breadcrumbs : [];
        if (!raw || raw.length === 0 || !root.placesModel || !root.placesModel.drives)
            return raw;

        const active = String(root.tabModel.activePath || "");
        let localTarget = active;
        if (AppController.isArchiveUri(active)) {
            const parsed = AppController.parseArchiveUri(active);
            if (parsed && parsed.valid && parsed.archivePath)
                localTarget = String(parsed.archivePath);
            else
                return raw;
        } else if (active.startsWith("trash:") || active.startsWith("recent:") || active.startsWith("plugin:")) {
            return raw;
        }

        let bestDrive = null;
        let bestLen = -1;
        const drives = root.placesModel.drives;
        for (let i = 0; i < drives.length; ++i) {
            const d = drives[i];
            if (!d || !d.isMounted)
                continue;
            const mp = String(d.mountPoint || "").replace(/\/+$/, "");
            if (!mp || mp === "/")
                continue;
            if ((localTarget === mp || localTarget.startsWith(mp + "/")) && mp.length > bestLen) {
                bestLen = mp.length;
                bestDrive = d;
            }
        }
        if (!bestDrive)
            return raw;

        const mpClean = String(bestDrive.mountPoint || "").replace(/\/+$/, "");
        let matchIdx = -1;
        for (let i = 0; i < raw.length; ++i) {
            const c = raw[i];
            if (c && String(c.path || "").replace(/\/+$/, "") === mpClean) {
                matchIdx = i;
                break;
            }
        }
        if (matchIdx < 0)
            return raw;

        const out = [{
            label: String(bestDrive.name || raw[matchIdx].label || mpClean),
            path: mpClean,
            isHome: false,
            isTrash: false,
            isRecent: false,
            isArchive: false,
            isRoot: false,
            icon: String(bestDrive.icon || "hard_drive"),
            isSpecial: false
        }];
        for (let i = matchIdx + 1; i < raw.length; ++i)
            out.push(raw[i]);
        return out;
    }

    readonly property FileModel activeModel: tabModel.activeModel
    readonly property bool hasPluginMenu: !root.isPickerMode && PluginManager.toolbarMenuItems.length > 0
    property bool editingPath: false
    property bool searchOpen: false
    readonly property alias searchFocused: searchInput.activeFocus
    property var completions: []
    property int completionIdx: -1
    property int completionAnchorTick: 0

    signal crumbContextRequested(real winX, real winY, string path, string label)
    signal overflowMenuRequested(real winX, real winY)
    signal scaleNoticeRequested(string text)
    signal toggleSidebarRequested()
    signal newTabRequested()

    property bool showCompactTabControls: false
    property bool showSidebarToggle: false
    property bool sidebarHidden: false

    function currentScalePercent(): int {
        return (root.tabModel && root.tabModel.activeViewMode === "list")
            ? AppController.listScale
            : AppController.gridScale;
    }

    function stepScale(delta: int): void {
        const isList = root.tabModel && root.tabModel.activeViewMode === "list";
        const cur = isList ? AppController.listScale : AppController.gridScale;
        const next = Math.max(70, Math.min(160, Math.round((cur + delta) / 10) * 10));
        if (isList)
            AppController.listScale = next;
        else
            AppController.gridScale = next;
        root.scaleNoticeRequested(next + "%");
    }

    function resetScale(): void {
        const isList = root.tabModel && root.tabModel.activeViewMode === "list";
        if (isList)
            AppController.listScale = 100;
        else
            AppController.gridScale = 100;
        root.scaleNoticeRequested("100%");
    }

    function hitTestDropTarget(wx: real, wy: real): var {
        if (root.editingPath || root.searchOpen)
            return null;
        const fpt = crumbFlick.mapFromItem(null, wx, wy);
        if (fpt.x < 0 || fpt.y < 0 || fpt.x > crumbFlick.width || fpt.y > crumbFlick.height)
            return null;
        const crumbs = root.displayCrumbs;
        for (let i = 0; i < crumbRep.count; ++i) {
            const item = crumbRep.itemAt(i);
            const data = crumbs && i < crumbs.length ? crumbs[i] : null;
            if (!item || !data || data.isTrash || data.isRecent || data.isArchive || AppController.isArchiveUri(data.path || "") || !data.path)
                continue;
            const pt = item.mapFromItem(null, wx, wy);
            if (pt.x >= 0 && pt.y >= 0 && pt.x <= item.width && pt.y <= item.height)
                return { path: data.path, label: data.label || data.path };
        }
        return null;
    }

    function containsPathEditorPoint(wx: real, wy: real): bool {
        const aPt = addressBox.mapFromItem(null, wx, wy);
        if (aPt.x >= 0 && aPt.y >= 0 && aPt.x <= addressBox.width && aPt.y <= addressBox.height)
            return true;
        if (completionPopup.visible) {
            const pPt = completionPopup.mapFromItem(null, wx, wy);
            if (pPt.x >= 0 && pPt.y >= 0 && pPt.x <= completionPopup.width && pPt.y <= completionPopup.height)
                return true;
        }
        return false;
    }

    function enterPathEdit(): void {
        if (searchOpen)
            searchOpen = false;
        if (editingPath)
            return;
        editingPath = true;
        pathInput.text = root.tabModel.activePath;
        pathInput.forceActiveFocus();
        pathInput.selectAll();
        completions = root.tabModel.pathCompletions(pathInput.text);
        completionIdx = -1;
        completionAnchorTick++;
    }

    function commitPathEdit(): void {
        const dest = pathInput.text.trim();
        editingPath = false;
        completions = [];
        if (dest.length > 0)
            root.tabModel.navigate(dest);
    }

    function cancelPathEdit(): void {
        editingPath = false;
        completions = [];
        completionIdx = -1;
    }

    function openSearch(): void {
        if (editingPath)
            cancelPathEdit();
        searchOpen = true;
        searchInput.text = root.activeModel ? root.activeModel.filterQuery : "";
        Qt.callLater(() => {
            searchInput.forceActiveFocus();
            searchInput.selectAll();
        });
    }

    function closeSearch(clearText: bool): void {
        if (clearText) {
            if (root.activeModel)
                root.activeModel.filterQuery = "";
            searchInput.text = "";
        }
        searchOpen = false;
    }

    Connections {
        target: root.tabModel

        function onActiveTabChanged(): void {
            const q = root.activeModel ? root.activeModel.filterQuery : "";
            searchInput.text = q;
            if (q.length > 0)
                root.searchOpen = true;
            else if (!searchInput.activeFocus)
                root.searchOpen = false;
        }
    }

    Connections {
        target: root.activeModel

        function onFilterQueryChanged(): void {
            const q = root.activeModel ? root.activeModel.filterQuery : "";
            if (searchInput.text !== q)
                searchInput.text = q;
        }
    }

    spacing: Tokens.dp(5)
    implicitHeight: Tokens.dp(38)

    DragHandler {
        target: null
        enabled: !AppController.nativeTilingWm
        dragThreshold: 4
        onActiveChanged: {
            if (active) {
                const w = root.Window.window;
                if (w)
                    w.startSystemMove();
            }
        }
    }

    Item {
        id: compactLeftWrap

        readonly property bool shown: root.showCompactTabControls && root.showSidebarToggle
        readonly property real naturalW: Tokens.dp(34) + Tokens.dp(5) + 1

        visible: Layout.preferredWidth > 0.5 || opacity > 0.01
        enabled: shown
        clip: true
        opacity: shown ? 1 : 0
        Layout.alignment: Qt.AlignVCenter
        Layout.preferredWidth: shown ? naturalW : 0
        Layout.preferredHeight: Tokens.dp(34)
        Layout.rightMargin: shown ? 0 : -root.spacing

        Behavior on Layout.preferredWidth {
            enabled: Tokens.animationsEnabled
            NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
        }
        Behavior on Layout.rightMargin {
            enabled: Tokens.animationsEnabled
            NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
        }
        Behavior on opacity {
            Anim {
                type: Anim.FastEffects
            }
        }

        Row {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: Tokens.dp(5)

            IconButton {
                implicitWidth: Tokens.dp(34)
                implicitHeight: Tokens.dp(34)
                padding: 0
                icon: root.sidebarHidden ? "arrow_right" : "arrow_left"
                type: IconButton.Text
                isRound: true
                label.fill: 1
                font: Tokens.font.icon.size(20 * Tokens.uiScale).build()
                inactiveOnColour: hovered ? Colours.palette.m3onSurface : Colours.palette.m3onSurfaceVariant
                onClicked: root.toggleSidebarRequested()
            }

            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 1
                height: Tokens.dp(18)
                color: Qt.alpha(Colours.palette.m3outlineVariant, 0.45)
            }
        }
    }

    // History Back / Forward (M3E ButtonRow)
    ButtonRow {
        spacing: 2

        IconButton {
            implicitWidth: Tokens.dp(34)
            implicitHeight: Tokens.dp(34)
            padding: 0
            font: Tokens.font.icon.size(18 * Tokens.uiScale).build()
            icon: "arrow_back"
            type: IconButton.Text
            isRound: true
            disabled: !root.tabModel.canGoBack
            onClicked: root.tabModel.goBack()
        }

        IconButton {
            implicitWidth: Tokens.dp(34)
            implicitHeight: Tokens.dp(34)
            padding: 0
            font: Tokens.font.icon.size(18 * Tokens.uiScale).build()
            icon: "arrow_forward"
            type: IconButton.Text
            isRound: true
            disabled: !root.tabModel.canGoForward
            onClicked: root.tabModel.goForward()
        }
    }

    // Center Bar: Concentric Breadcrumbs / Inline Path Editor OR Expandable M3E Search
    Item {
        Layout.fillWidth: true
        implicitHeight: Tokens.dp(36)

        // Breadcrumbs + Path Edit Capsule
        StyledRect {
            id: addressBox

            anchors.fill: parent
            visible: opacity > 0.01
            enabled: !root.searchOpen
            opacity: root.searchOpen ? 0 : 1
            scale: root.searchOpen ? 0.97 : 1.0
            radius: root.editingPath ? Tokens.rounding.large : Tokens.rounding.full
            color: Colours.tPalette.m3surfaceContainer
            border.width: root.editingPath ? 1.5 : 0
            border.color: Colours.palette.m3primary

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

            Behavior on radius {
                Anim {
                    type: Anim.FastSpatial
                }
            }

            RowLayout {
                visible: !root.editingPath
                anchors.fill: parent
                anchors.leftMargin: Tokens.dp(3)
                anchors.rightMargin: Tokens.dp(3)
                spacing: Tokens.dp(2)

                HorizontalFadeFlickable {
                    id: crumbFlick

                    Layout.fillHeight: true
                    Layout.fillWidth: true
                    contentWidth: Math.max(width, crumbRow.implicitWidth)
                    contentHeight: height

                    onContentWidthChanged: contentX = Math.max(0, contentWidth - width)
                    onWidthChanged: contentX = Math.max(0, contentWidth - width)

                    MouseArea {
                        x: 0
                        y: 0
                        width: crumbFlick.contentWidth
                        height: crumbFlick.height
                        z: -1
                        cursorShape: Qt.IBeamCursor
                        onClicked: root.enterPathEdit()
                    }

                    Row {
                        id: crumbRow

                        height: crumbFlick.height
                        spacing: 1

                        Repeater {
                            id: crumbRep

                            model: root.displayCrumbs

                            Row {
                                id: crumb

                                required property int index
                                required property var modelData
                                readonly property bool isLast: index === root.displayCrumbs.length - 1
                                readonly property bool hasIcon: Boolean((modelData.icon && modelData.icon.length > 0) || modelData.isHome || modelData.isTrash || modelData.isRecent || modelData.isArchive || modelData.isRoot)
                                readonly property bool showLabel: !((Boolean(modelData.isHome) || Boolean(modelData.isSpecial)) && !isLast)
                                readonly property bool isDropTarget: !crumb.modelData.isTrash && !crumb.modelData.isRecent
                                    && !crumb.modelData.isArchive && !AppController.isArchiveUri(crumb.modelData.path || "")
                                    && root.dragController !== null
                                    && root.dragController.anyActive
                                    && root.dragController.hoveredTargetZone === "crumb"
                                    && root.dragController.hoveredTargetPath === crumb.modelData.path

                                height: crumbRow.height
                                spacing: 1

                                StyledText {
                                    visible: crumb.index > 0
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "/"
                                    color: Qt.alpha(Colours.palette.m3onSurfaceVariant, 0.55)
                                    font: Tokens.font.body.small
                                }

                                StyledRect {
                                    id: crumbPill

                                    height: Tokens.dp(28)
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: crumbInner.implicitWidth + crumbInner.anchors.leftMargin + crumbInner.anchors.rightMargin
                                    radius: Tokens.rounding.full
                                    color: crumb.isDropTarget ? Colours.palette.m3primaryContainer : "transparent"
                                    border.width: crumb.isDropTarget ? 1.5 : 0
                                    border.color: Colours.palette.m3primary

                                    StateLayer {
                                        id: crumbMouse

                                        acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                                        radius: parent.radius
                                        onClicked: mouse => {
                                            if (mouse.button === Qt.RightButton) {
                                                const pt = crumbMouse.mapToItem(null, mouse.x, mouse.y);
                                                root.crumbContextRequested(pt.x, pt.y, crumb.modelData.path, crumb.modelData.label);
                                            } else if (mouse.button === Qt.MiddleButton) {
                                                if (AppController.windowMode === "multi")
                                                    AppController.openNewExplorerWindow(crumb.modelData.path, "");
                                                else
                                                    root.tabModel.addTab(crumb.modelData.path, true);
                                            } else if (!crumb.isLast) {
                                                root.tabModel.navigate(crumb.modelData.path);
                                            } else {
                                                root.enterPathEdit();
                                            }
                                        }
                                    }

                                    RowLayout {
                                        id: crumbInner

                                        anchors.fill: parent
                                        anchors.leftMargin: crumb.showLabel ? Tokens.dp(6) : Tokens.dp(5)
                                        anchors.rightMargin: crumb.showLabel ? Tokens.dp(6) : Tokens.dp(5)
                                        spacing: Tokens.dp(4)

                                        MaterialIcon {
                                            visible: crumb.hasIcon
                                            Layout.alignment: Qt.AlignVCenter
                                            text: {
                                                if (crumb.modelData.icon && crumb.modelData.icon.length > 0)
                                                    return crumb.modelData.icon;
                                                if (crumb.modelData.isTrash)
                                                    return "delete";
                                                if (crumb.modelData.isRecent)
                                                    return "history";
                                                if (crumb.modelData.isArchive)
                                                    return "folder_zip";
                                                if (crumb.modelData.isRoot)
                                                    return "hard_drive";
                                                return "home";
                                            }
                                            fill: 1
                                            fontStyle: Tokens.font.icon.size(16 * Tokens.uiScale).build()
                                            color: crumb.isLast ? Colours.palette.m3primary : Colours.palette.m3onSurfaceVariant
                                        }

                                        StyledText {
                                            visible: crumb.showLabel
                                            Layout.alignment: Qt.AlignVCenter
                                            text: crumb.modelData.label
                                            font: crumb.isLast ? Tokens.font.label.large : Tokens.font.body.small
                                            color: crumb.isLast ? Colours.palette.m3onSurface : Colours.palette.m3onSurfaceVariant
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Trailing click switches to editable path mode cleanly
                    MouseArea {
                        anchors.left: crumbRow.right
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        width: Math.max(36, crumbFlick.width - crumbRow.implicitWidth)
                        cursorShape: Qt.IBeamCursor
                        onClicked: root.enterPathEdit()
                    }
                }

                IconButton {
                    implicitWidth: Tokens.dp(28)
                    implicitHeight: Tokens.dp(28)
                    padding: 0
                    font: Tokens.font.icon.size(16 * Tokens.uiScale).build()
                    icon: "search"
                    type: IconButton.Text
                    isRound: true
                    inactiveOnColour: Colours.palette.m3onSurfaceVariant
                    onClicked: root.openSearch()
                }
            }

            // Editable path input
            TextFieldBase {
                id: pathInput

                visible: root.editingPath
                anchors.fill: parent
                anchors.leftMargin: Tokens.padding.medium
                anchors.rightMargin: Tokens.padding.small
                verticalAlignment: TextInput.AlignVCenter
                font: Tokens.font.body.small
                placeholderText: "/home/..."

                onTextEdited: {
                    root.completions = root.tabModel.pathCompletions(text);
                    root.completionIdx = -1;
                    root.completionAnchorTick++;
                }
                onAccepted: root.commitPathEdit()
                Keys.onEscapePressed: root.cancelPathEdit()
                Keys.onTabPressed: event => {
                    event.accepted = true;
                    if (root.completions.length > 0) {
                        const nextIdx = (root.completionIdx + 1) % root.completions.length;
                        text = root.completions[nextIdx];
                        cursorPosition = text.length;
                        root.completions = root.tabModel.pathCompletions(text);
                        root.completionIdx = -1;
                        root.completionAnchorTick++;
                    }
                }
                Keys.onDownPressed: event => {
                    event.accepted = true;
                    if (root.completions.length > 0) {
                        root.completionIdx = (root.completionIdx + 1) % root.completions.length;
                        text = root.completions[root.completionIdx];
                        cursorPosition = text.length;
                    }
                }
                Keys.onUpPressed: event => {
                    event.accepted = true;
                    if (root.completions.length > 0) {
                        root.completionIdx = (root.completionIdx <= 0)
                            ? (root.completions.length - 1)
                            : (root.completionIdx - 1);
                        text = root.completions[root.completionIdx];
                        cursorPosition = text.length;
                    }
                }
                onActiveFocusChanged: {
                    if (!activeFocus && root.editingPath && !completionPopup.containsPress)
                        root.cancelPathEdit();
                }
            }

            // Path Autocomplete Popup (window-level overlay so sibling z/clip never hides or blocks clicks)
            Elevation {
                id: completionPopup

                property bool containsPress: false

                parent: addressBox.Window.window ? addressBox.Window.window.contentItem : addressBox
                visible: root.editingPath && root.completions.length > 0
                z: 950
                x: {
                    const _t = root.completionAnchorTick;
                    if (!parent || parent === addressBox)
                        return 0;
                    const pt = addressBox.mapToItem(parent, 0, 0);
                    return Math.max(Tokens.padding.small, Math.min(pt.x, parent.width - width - Tokens.padding.small));
                }
                y: {
                    const _t = root.completionAnchorTick;
                    if (!parent || parent === addressBox)
                        return addressBox.height + Tokens.spacing.extraSmall;
                    const pt = addressBox.mapToItem(parent, 0, addressBox.height + Tokens.spacing.extraSmall);
                    return Math.max(Tokens.padding.small, Math.min(pt.y, parent.height - height - Tokens.padding.small));
                }
                width: addressBox.width
                implicitHeight: compCol.implicitHeight + Tokens.padding.extraSmall * 2
                radius: Tokens.rounding.large
                level: 3

                StyledRect {
                    anchors.fill: parent
                    radius: parent.radius
                    color: Colours.palette.m3surfaceContainerLow
                    border.width: 1
                    border.color: Qt.alpha(Colours.palette.m3outlineVariant, 0.35)

                    MouseArea {
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.AllButtons
                        onPressed: completionPopup.containsPress = true
                        onReleased: Qt.callLater(() => completionPopup.containsPress = false)
                        onCanceled: completionPopup.containsPress = false
                        onWheel: e => e.accepted = true
                    }

                    ColumnLayout {
                        id: compCol

                        anchors.fill: parent
                        anchors.margins: Tokens.padding.extraSmall
                        spacing: 2

                        Repeater {
                            model: root.completions

                            Rectangle {
                                id: compRow

                                required property int index
                                required property string modelData

                                Layout.fillWidth: true
                                implicitHeight: 34
                                radius: Tokens.rounding.medium
                                color: compRowMouse.containsMouse || index === root.completionIdx
                                    ? (index === root.completionIdx ? Colours.palette.m3secondaryContainer : Qt.alpha(Colours.palette.m3onSurface, 0.08))
                                    : "transparent"

                                MouseArea {
                                    id: compRowMouse

                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    acceptedButtons: Qt.LeftButton
                                    onEntered: root.completionIdx = compRow.index
                                    onPressed: completionPopup.containsPress = true
                                    onReleased: Qt.callLater(() => completionPopup.containsPress = false)
                                    onCanceled: completionPopup.containsPress = false
                                    onClicked: {
                                        root.completionIdx = compRow.index;
                                        pathInput.text = compRow.modelData;
                                        root.commitPathEdit();
                                    }
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: Tokens.padding.medium
                                    anchors.rightMargin: Tokens.padding.medium
                                    spacing: Tokens.spacing.small

                                    MaterialIcon {
                                        text: "folder"
                                        fill: 1
                                        fontStyle: Tokens.font.icon.small
                                        color: Colours.palette.m3primary
                                    }

                                    StyledText {
                                        Layout.fillWidth: true
                                        text: compRow.modelData
                                        font: Tokens.font.body.small
                                        color: compRow.index === root.completionIdx ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface
                                        elide: Text.ElideMiddle
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // Expandable M3E Search Bar Row
        Item {
            id: searchRow

            anchors.fill: parent
            visible: opacity > 0.01
            enabled: root.searchOpen
            opacity: root.searchOpen ? 1 : 0
            scale: root.searchOpen ? 1.0 : 0.97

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

            SearchBar {
                id: searchInput

                anchors.fill: parent
                implicitHeight: Tokens.dp(36)
                rightPadding: Tokens.dp(34)
                clearIcon.visible: false
                font: Tokens.font.body.small
                placeholderText: Tr.empty + Tr.tr("search_placeholder")
                bg.color: Colours.tPalette.m3surfaceContainer

                onTextEdited: {
                    if (root.activeModel)
                        root.activeModel.filterQuery = text;
                }
                Keys.onEscapePressed: root.closeSearch(true)
            }

            IconButton {
                anchors.right: parent.right
                anchors.rightMargin: Tokens.dp(3)
                anchors.verticalCenter: parent.verticalCenter
                implicitWidth: Tokens.dp(28)
                implicitHeight: Tokens.dp(28)
                padding: 0
                font: Tokens.font.icon.size(16 * Tokens.uiScale).build()
                icon: "close"
                type: IconButton.Text
                isRound: true
                inactiveOnColour: Colours.palette.m3onSurfaceVariant
                onClicked: root.closeSearch(true)
            }
        }
    }

    // Compact New Tab Button when tab bar is auto-hidden
    Item {
        visible: Layout.preferredWidth > 0.5 || opacity > 0.01
        enabled: root.showCompactTabControls
        clip: true
        opacity: root.showCompactTabControls ? 1 : 0
        Layout.alignment: Qt.AlignVCenter
        Layout.preferredWidth: root.showCompactTabControls ? Tokens.dp(34) : 0
        Layout.preferredHeight: Tokens.dp(34)
        Layout.leftMargin: root.showCompactTabControls ? 0 : -root.spacing

        Behavior on Layout.preferredWidth {
            enabled: Tokens.animationsEnabled
            NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
        }
        Behavior on Layout.leftMargin {
            enabled: Tokens.animationsEnabled
            NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
        }
        Behavior on opacity {
            Anim {
                type: Anim.FastEffects
            }
        }

        IconButton {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            implicitWidth: Tokens.dp(34)
            implicitHeight: Tokens.dp(34)
            padding: 0
            font: Tokens.font.icon.size(18 * Tokens.uiScale).build()
            icon: "add"
            type: IconButton.Text
            isRound: true
            onClicked: root.newTabRequested()
        }
    }

    // Single M3E Grid / List Toggle Button (squircle proportions)
    IconButton {
        implicitWidth: Tokens.dp(34)
        implicitHeight: Tokens.dp(34)
        padding: 0
        font: Tokens.font.icon.size(18 * Tokens.uiScale).build()
        icon: root.tabModel.activeViewMode === "grid" ? "grid_view" : "view_list"
        type: root.tabModel.activeViewMode === "grid" ? IconButton.Filled : IconButton.Tonal
        isRound: false
        defaultRadius: Tokens.dp(10)
        checkedRadius: Tokens.dp(10)
        pressedRadius: Tokens.rounding.small
        shapeMorph: true
        onClicked: root.tabModel.activeViewMode = (root.tabModel.activeViewMode === "grid" ? "list" : "grid")
    }

    // Sort & Options Popover (or three-dots overflow menu when >= 1 plugin contributes toolbar items)
    IconButton {
        id: optionsBtn

        implicitWidth: Tokens.dp(34)
        implicitHeight: Tokens.dp(34)
        padding: 0
        font: Tokens.font.icon.size(18 * Tokens.uiScale).build()
        icon: root.hasPluginMenu ? "more_vert" : "tune"
        type: IconButton.Text
        isRound: true
        checked: optionsPopover.expanded
        onClicked: {
            if (root.hasPluginMenu) {
                const pt = optionsBtn.mapToItem(null, optionsBtn.width, optionsBtn.height + Tokens.spacing.extraSmall);
                root.overflowMenuRequested(pt.x, pt.y);
            } else {
                optionsPopover.expanded = !optionsPopover.expanded;
            }
        }

        component PopOptionRow: StyledRect {
            id: optRow

            required property string iconName
            required property string textLabel
            property bool active: false

            signal triggered()

            Layout.fillWidth: true
            implicitHeight: Tokens.dp(34)
            radius: Tokens.rounding.medium
            color: optRow.active ? Qt.alpha(Colours.palette.m3secondaryContainer, 0.72) : "transparent"

            StateLayer {
                radius: parent.radius
                onClicked: optRow.triggered()
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Tokens.padding.small
                anchors.rightMargin: Tokens.padding.small
                spacing: Tokens.spacing.small

                MaterialIcon {
                    text: optRow.iconName
                    fontStyle: Tokens.font.icon.small
                    color: optRow.active ? Colours.palette.m3primary : Colours.palette.m3onSurfaceVariant
                }

                StyledText {
                    Layout.fillWidth: true
                    text: optRow.textLabel
                    font: Tokens.font.body.small
                    color: Colours.palette.m3onSurface
                    elide: Text.ElideRight
                }

                MaterialIcon {
                    text: "check"
                    fontStyle: Tokens.font.icon.small
                    color: Colours.palette.m3primary
                    opacity: optRow.active ? 1 : 0
                }
            }
        }

        MouseArea {
            id: optionsPopover

            property bool expanded: false
            property int anchorTick: 0

            parent: optionsBtn.Window.window ? optionsBtn.Window.window.contentItem : null
            anchors.fill: parent
            z: 950
            enabled: expanded
            visible: opacity > 0.01
            opacity: expanded ? 1 : 0
            acceptedButtons: Qt.AllButtons
            hoverEnabled: expanded
            onClicked: expanded = false
            onExpandedChanged: if (expanded) anchorTick++

            Behavior on opacity {
                Anim {
                    type: Anim.FastEffects
                }
            }

            Elevation {
                id: popCard

                x: {
                    const _t = optionsPopover.anchorTick;
                    if (!optionsPopover.parent)
                        return 0;
                    const raw = optionsBtn.mapToItem(optionsPopover.parent, optionsBtn.width - width, 0).x;
                    return Math.max(Tokens.padding.small, Math.min(raw, optionsPopover.parent.width - width - Tokens.padding.small));
                }
                y: {
                    const _t = optionsPopover.anchorTick;
                    if (!optionsPopover.parent)
                        return 0;
                    const raw = optionsBtn.mapToItem(optionsPopover.parent, 0, optionsBtn.height).y + Tokens.spacing.small;
                    return Math.max(Tokens.padding.small, Math.min(raw, optionsPopover.parent.height - height - Tokens.padding.small));
                }
                radius: Tokens.rounding.large
                level: 3
                implicitWidth: Tokens.dp(268)
                implicitHeight: popCol.implicitHeight + popCol.anchors.margins * 2

                transform: Scale {
                    yScale: optionsPopover.expanded ? 1 : 0.85
                    origin.y: 0

                    Behavior on yScale {
                        Anim {
                            type: Anim.FastSpatial
                        }
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.AllButtons
                    onWheel: e => e.accepted = true
                }

                StyledRect {
                    anchors.fill: parent
                    radius: parent.radius
                    color: Colours.palette.m3surfaceContainerLow
                    border.width: 1
                    border.color: Qt.alpha(Colours.palette.m3outlineVariant, 0.35)

                    ColumnLayout {
                        id: popCol

                        anchors.fill: parent
                        anchors.margins: Tokens.padding.small
                        spacing: Tokens.spacing.extraSmall / 2

                        PopOptionRow {
                            iconName: "sort_by_alpha"
                            textLabel: Tr.empty + Tr.tr("sort_name")
                            active: root.activeModel ? root.activeModel.sortField === FileModel.Name : false
                            onTriggered: {
                                if (root.activeModel)
                                    root.activeModel.sortField = FileModel.Name;
                            }
                        }

                        PopOptionRow {
                            iconName: "straighten"
                            textLabel: Tr.empty + Tr.tr("sort_size")
                            active: root.activeModel ? root.activeModel.sortField === FileModel.Size : false
                            onTriggered: {
                                if (root.activeModel)
                                    root.activeModel.sortField = FileModel.Size;
                            }
                        }

                        PopOptionRow {
                            iconName: "schedule"
                            textLabel: Tr.empty + Tr.tr("sort_modified")
                            active: root.activeModel ? root.activeModel.sortField === FileModel.Modified : false
                            onTriggered: {
                                if (root.activeModel)
                                    root.activeModel.sortField = FileModel.Modified;
                            }
                        }

                        PopOptionRow {
                            iconName: "category"
                            textLabel: Tr.empty + Tr.tr("sort_type")
                            active: root.activeModel ? root.activeModel.sortField === FileModel.Type : false
                            onTriggered: {
                                if (root.activeModel)
                                    root.activeModel.sortField = FileModel.Type;
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.topMargin: Tokens.spacing.extraSmall
                            Layout.bottomMargin: Tokens.spacing.extraSmall
                            implicitHeight: 1
                            color: Qt.alpha(Colours.palette.m3outlineVariant, 0.35)
                        }

                        PopOptionRow {
                            iconName: "swap_vert"
                            textLabel: Tr.empty + Tr.tr("sort_desc")
                            active: root.activeModel ? root.activeModel.sortOrder === FileModel.Descending : false
                            onTriggered: {
                                if (root.activeModel) {
                                    root.activeModel.sortOrder = (root.activeModel.sortOrder === FileModel.Ascending)
                                        ? FileModel.Descending : FileModel.Ascending;
                                }
                            }
                        }

                        PopOptionRow {
                            iconName: "create_new_folder"
                            textLabel: Tr.empty + Tr.tr("folders_first")
                            active: root.activeModel ? root.activeModel.foldersFirst : true
                            onTriggered: {
                                if (root.activeModel)
                                    root.activeModel.foldersFirst = !root.activeModel.foldersFirst;
                            }
                        }

                        PopOptionRow {
                            iconName: "visibility"
                            textLabel: Tr.empty + Tr.tr("show_hidden")
                            active: root.activeModel ? root.activeModel.showHidden : false
                            onTriggered: {
                                if (root.activeModel)
                                    root.activeModel.showHidden = !root.activeModel.showHidden;
                            }
                        }

                        Rectangle {
                            visible: AppController.folderViewMode === "global" && root.tabModel.activePath.length > 0
                            Layout.fillWidth: true
                            Layout.topMargin: Tokens.spacing.extraSmall
                            Layout.bottomMargin: Tokens.spacing.extraSmall
                            implicitHeight: 1
                            color: Qt.alpha(Colours.palette.m3outlineVariant, 0.35)
                        }

                        PopOptionRow {
                            visible: AppController.folderViewMode === "global" && root.tabModel.activePath.length > 0
                            iconName: "push_pin"
                            textLabel: Tr.empty + Tr.tr("remember_for_folder")
                            active: root.tabModel ? root.tabModel.currentFolderRemembered : false
                            onTriggered: {
                                if (root.tabModel)
                                    root.tabModel.toggleRememberCurrentFolder();
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.topMargin: Tokens.spacing.extraSmall
                            Layout.bottomMargin: Tokens.spacing.extraSmall
                            implicitHeight: 1
                            color: Qt.alpha(Colours.palette.m3outlineVariant, 0.35)
                        }

                        Item {
                            Layout.fillWidth: true
                            implicitHeight: Tokens.dp(34)

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: Tokens.padding.small
                                anchors.rightMargin: Tokens.padding.small
                                spacing: Tokens.spacing.extraSmall

                                MaterialIcon {
                                    text: "zoom_in"
                                    fontStyle: Tokens.font.icon.small
                                    color: Colours.palette.m3onSurfaceVariant
                                }

                                StyledText {
                                    Layout.fillWidth: true
                                    text: Tr.empty + Tr.tr("view_scale")
                                    font: Tokens.font.body.small
                                    color: Colours.palette.m3onSurface
                                    elide: Text.ElideRight
                                }

                                IconButton {
                                    implicitWidth: Tokens.dp(26)
                                    implicitHeight: Tokens.dp(26)
                                    padding: 0
                                    font: Tokens.font.icon.size(16 * Tokens.uiScale).build()
                                    icon: "remove"
                                    type: IconButton.Text
                                    isRound: true
                                    disabled: root.currentScalePercent() <= 70
                                    onClicked: root.stepScale(-10)
                                }

                                StyledRect {
                                    implicitHeight: Tokens.dp(24)
                                    implicitWidth: Math.max(Tokens.dp(42), scaleValLbl.implicitWidth + Tokens.padding.small)
                                    radius: Tokens.rounding.full
                                    color: Colours.palette.m3surfaceContainerHighest

                                    StateLayer {
                                        radius: parent.radius
                                        onClicked: root.resetScale()
                                    }

                                    StyledText {
                                        id: scaleValLbl

                                        anchors.centerIn: parent
                                        text: root.currentScalePercent() + "%"
                                        font: Tokens.font.mono.small
                                        color: Colours.palette.m3onSurface
                                    }
                                }

                                IconButton {
                                    implicitWidth: Tokens.dp(26)
                                    implicitHeight: Tokens.dp(26)
                                    padding: 0
                                    font: Tokens.font.icon.size(16 * Tokens.uiScale).build()
                                    icon: "add"
                                    type: IconButton.Text
                                    isRound: true
                                    disabled: root.currentScalePercent() >= 160
                                    onClicked: root.stepScale(10)
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
