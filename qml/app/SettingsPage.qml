pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nest.Core
import Nest.Components

Item {
    id: root

    property real topRightReserve: 0
    property string subPage: ""
    property var sysInfo: AppController.systemInfo()
    readonly property bool capturingShortcut: shortcutsSubPage.recordingActionId.length > 0

    readonly property string githubIconSvgUri: "data:image/svg+xml;utf8," + encodeURIComponent(
        "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'><path fill='" +
        Colours.palette.m3onSurfaceVariant +
        "' d='M12 .297c-6.63 0-12 5.373-12 12 0 5.303 3.438 9.8 8.205 11.385.6.113.82-.258.82-.577 0-.285-.01-1.04-.015-2.04-3.338.724-4.042-1.61-4.042-1.61C4.422 18.07 3.633 17.7 3.633 17.7c-1.087-.744.084-.729.084-.729 1.205.084 1.838 1.236 1.838 1.236 1.07 1.835 2.809 1.305 3.495.998.108-.776.417-1.305.76-1.605-2.665-.3-5.466-1.332-5.466-5.93 0-1.31.465-2.38 1.235-3.22-.135-.303-.54-1.523.105-3.176 0 0 1.005-.322 3.3 1.23.96-.267 1.98-.399 3-.405 1.02.006 2.04.138 3 .405 2.28-1.552 3.285-1.23 3.285-1.23.645 1.653.24 2.873.12 3.176.765.84 1.23 1.91 1.23 3.22 0 4.61-2.805 5.625-5.475 5.92.42.36.81 1.096.81 2.22 0 1.606-.015 2.896-.015 3.286 0 .315.21.69.825.57C20.565 22.092 24 17.592 24 12.297c0-6.627-5.373-12-12-12'/></svg>"
    )

    Connections {
        target: Tr
        function onLanguageChanged(): void {
            root.sysInfo = AppController.systemInfo();
        }
    }

    signal backRequested()
    signal installPluginArchiveRequested()
    signal confirmDialogRequested(string heading, string body, string acceptLabel, bool destructive, var callback)

    function openSubPage(name: string): void {
        const target = String(name || "");
        if (target === "sidebar")
            subPage = "places";
        else if (target === "explorer")
            subPage = "files";
        else if (target === "windows" || target === "media")
            subPage = "behavior";
        else if (target === "home")
            subPage = "";
        else
            subPage = target;
    }

    function openPluginSettings(pluginId: string): void {
        subPage = "plugins";
        pluginsSubPage.selectPluginById(pluginId);
    }

    function goBack(): void {
        if (subPage === "shortcuts" && shortcutsSubPage.recordingActionId.length > 0) {
            shortcutsSubPage.recordingActionId = "";
            return;
        }
        if (subPage === "plugins" && pluginsSubPage.selectedPlugin !== null) {
            pluginsSubPage.selectedPlugin = null;
            return;
        }
        if (subPage.length > 0)
            subPage = "";
        else
            backRequested();
    }

    onVisibleChanged: {
        if (visible) {
            AppController.refreshDefaultFileManagerStatus();
            AppController.refreshDefaultMediaViewerStatus();
            AppController.refreshIconThemeStatus();
        } else {
            subPage = "";
        }
    }

    clip: true

    component SubPageContainer: Item {
        id: subFrame

        required property string pageId
        required property string pageTitle
        default property alias pageContent: subCol.data

        anchors.fill: parent
        layer.enabled: opacity < 1
        visible: opacity > 0.01
        enabled: root.subPage === subFrame.pageId
        opacity: root.subPage === subFrame.pageId ? 1 : 0

        transform: Translate {
            x: root.subPage === subFrame.pageId ? 0 : 24

            Behavior on x {
                Anim {
                    type: Anim.FastSpatial
                }
            }
        }

        Behavior on opacity {
            Anim {
                type: Anim.DefaultEffects
            }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: Tokens.padding.medium
            spacing: Tokens.spacing.medium

            RowLayout {
                Layout.fillWidth: true
                Layout.rightMargin: Math.max(0, root.topRightReserve - Tokens.padding.medium)
                spacing: Tokens.spacing.small

                IconButton {
                    implicitWidth: Tokens.dp(36)
                    implicitHeight: Tokens.dp(36)
                    padding: 0
                    font: Tokens.font.icon.size(20 * Tokens.uiScale).build()
                    icon: "arrow_back"
                    type: IconButton.Text
                    isRound: true
                    onClicked: root.subPage = ""
                }

                StyledText {
                    Layout.fillWidth: true
                    text: subFrame.pageTitle
                    font: Tokens.font.headline.small
                    color: Colours.palette.m3onSurface
                    elide: Text.ElideRight
                }
            }

            VerticalFadeFlickable {
                id: subScroll

                Layout.fillWidth: true
                Layout.fillHeight: true
                topMargin: Tokens.padding.extraSmall
                bottomMargin: Tokens.padding.extraLarge
                contentWidth: width
                contentHeight: subCol.implicitHeight

                SmoothWheelHandler {
                    flickable: subScroll
                    stepPx: 145
                }

                StyledScrollBar.vertical: StyledScrollBar {
                    flickable: subScroll
                }

                ColumnLayout {
                    id: subCol

                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Math.min(subScroll.width - Tokens.padding.large * 2, Tokens.dp(660))
                    spacing: Tokens.spacing.extraSmall / 2
                }
            }
        }
    }

    // Main Settings Overview
    ColumnLayout {
        id: mainPage

        anchors.fill: parent
        anchors.margins: Tokens.padding.medium
        spacing: Tokens.spacing.medium
        layer.enabled: opacity < 1
        visible: opacity > 0.01
        enabled: root.subPage === ""
        opacity: root.subPage === "" ? 1 : 0

        transform: Translate {
            x: root.subPage === "" ? 0 : -24

            Behavior on x {
                Anim {
                    type: Anim.FastSpatial
                }
            }
        }

        Behavior on opacity {
            Anim {
                type: Anim.DefaultEffects
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.rightMargin: Math.max(0, root.topRightReserve - Tokens.padding.medium)
            spacing: Tokens.spacing.small

            IconButton {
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
                text: Tr.empty + Tr.tr("settings")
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
            contentHeight: settingsCol.implicitHeight

            SmoothWheelHandler {
                flickable: scrollArea
                stepPx: 145
            }

            StyledScrollBar.vertical: StyledScrollBar {
                flickable: scrollArea
            }

            ColumnLayout {
                id: settingsCol

                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(scrollArea.width - Tokens.padding.large * 2, Tokens.dp(660))
                spacing: Tokens.spacing.extraSmall / 2

                // 1. Язык
                SectionHeader {
                    first: true
                    text: Tr.empty + Tr.tr("settings_sec_language")
                }

                SelectRow {
                    id: langRow

                    property var dynamicLangItems: []

                    first: true
                    last: true
                    menuOnTop: false
                    maxMenuHeight: Tokens.dp(320)
                    label: Tr.empty + Tr.tr("settings_lang")
                    subtext: Tr.empty + Tr.tr("settings_lang_sub")
                    onSelected: item => {
                        if (item && item.value !== undefined)
                            AppController.languageMode = String(item.value);
                    }

                    Component {
                        id: langMenuItemComp

                        MenuItem {}
                    }

                    function buildLangMenu(): void {
                        const created = [];
                        const sysItem = langMenuItemComp.createObject(langRow, {
                            value: "system",
                            text: Tr.systemLanguageLabel,
                            activeIcon: "translate",
                            icon: ""
                        });
                        created.push(sysItem);

                        const entries = Tr.languageEntries || [];
                        for (let i = 0; i < entries.length; ++i) {
                            const ent = entries[i];
                            const code = String(ent.code || "");
                            const name = String(ent.name || code);
                            const item = langMenuItemComp.createObject(langRow, {
                                value: code,
                                text: name,
                                activeIcon: "translate",
                                icon: ""
                            });
                            created.push(item);
                        }
                        dynamicLangItems = created;
                        menuItems = created;
                        syncLangMenuState();
                    }

                    function syncLangMenuState(): void {
                        const items = dynamicLangItems || [];
                        if (items.length === 0)
                            return;
                        const mode = AppController.languageMode;
                        let matched = null;
                        for (let i = 0; i < items.length; ++i) {
                            const it = items[i];
                            if (!it)
                                continue;
                            const val = String(it.value || "");
                            const isCur = (val === mode);
                            it.icon = isCur ? "check" : "";
                            if (isCur)
                                matched = it;
                        }
                        active = matched || items[0];
                    }

                    Component.onCompleted: buildLangMenu()

                    Connections {
                        target: AppController
                        function onSettingsChanged(): void {
                            langRow.syncLangMenuState();
                        }
                    }

                    Connections {
                        target: Tr
                        function onLanguageChanged(): void {
                            langRow.syncLangMenuState();
                        }
                        function onCatalogsChanged(): void {
                            langRow.buildLangMenu();
                        }
                    }
                }

                // 2. Разделы настроек
                SectionHeader {
                    text: Tr.empty + Tr.tr("settings_sec_sections")
                }

                NavRow {
                    first: true
                    icon: "palette"
                    text: Tr.empty + Tr.tr("settings_sec_appearance")
                    subtext: Tr.empty + Tr.tr("settings_sec_appearance_sub")
                    onClicked: root.subPage = "appearance"
                }

                NavRow {
                    icon: "folder_open"
                    text: Tr.empty + Tr.tr("settings_sec_files_title")
                    subtext: Tr.empty + Tr.tr("settings_sec_files_sub")
                    onClicked: root.subPage = "files"
                }

                NavRow {
                    icon: "tune"
                    text: Tr.empty + Tr.tr("settings_sec_behavior")
                    subtext: Tr.empty + Tr.tr("settings_sec_behavior_sub")
                    onClicked: root.subPage = "behavior"
                }

                NavRow {
                    icon: "dock_to_left"
                    text: Tr.empty + Tr.tr("settings_sidebar_places")
                    subtext: Tr.empty + Tr.tr("settings_sidebar_places_sub")
                    onClicked: root.subPage = "places"
                }

                NavRow {
                    icon: "keyboard"
                    text: Tr.empty + Tr.tr("settings_shortcuts")
                    subtext: Tr.empty + Tr.tr("settings_shortcuts_sub")
                    onClicked: root.subPage = "shortcuts"
                }

                NavRow {
                    last: true
                    icon: "extension"
                    text: Tr.empty + Tr.tr("settings_plugins")
                    subtext: Tr.empty + Tr.tr("settings_plugins_sub")
                    onClicked: root.subPage = "plugins"
                }

                // 3. Система
                SectionHeader {
                    text: Tr.empty + Tr.tr("settings_sec_system")
                }

                ConnectedRect {
                    first: true
                    Layout.fillWidth: true
                    implicitHeight: defaultFmRow.implicitHeight + Tokens.padding.small * 2

                    RowLayout {
                        id: defaultFmRow

                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.margins: Tokens.padding.large
                        spacing: Tokens.spacing.medium

                        MaterialIcon {
                            text: AppController.isDefaultFileManager ? "verified" : "folder_special"
                            fill: 1
                            fontStyle: Tokens.font.icon.medium
                            color: AppController.isDefaultFileManager ? Colours.palette.m3primary : Colours.palette.m3onSurfaceVariant
                        }

                        Column {
                            Layout.fillWidth: true
                            spacing: 0

                            StyledText {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                text: Tr.empty + Tr.tr("settings_default_fm")
                                font: Tokens.font.body.small
                                elide: Text.ElideRight
                            }

                            StyledText {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                text: Tr.empty + Tr.tr("settings_default_fm_sub")
                                color: Colours.palette.m3outline
                                font: Tokens.font.label.small
                                elide: Text.ElideRight
                            }
                        }

                        TextButton {
                            type: TextButton.Tonal
                            isRound: true
                            horizontalPadding: Tokens.padding.large
                            verticalPadding: Tokens.padding.small
                            visible: !AppController.isDefaultFileManager
                            text: Tr.empty + Tr.tr("btn_set_default")
                            onClicked: AppController.setAsDefaultFileManager()
                        }
                    }
                }

                ConnectedRect {
                    Layout.fillWidth: true
                    implicitHeight: defaultMediaRow.implicitHeight + Tokens.padding.small * 2

                    RowLayout {
                        id: defaultMediaRow

                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.margins: Tokens.padding.large
                        spacing: Tokens.spacing.medium

                        MaterialIcon {
                            text: AppController.isDefaultMediaViewer ? "verified" : "perm_media"
                            fill: 1
                            fontStyle: Tokens.font.icon.medium
                            color: AppController.isDefaultMediaViewer ? Colours.palette.m3primary : Colours.palette.m3onSurfaceVariant
                        }

                        Column {
                            Layout.fillWidth: true
                            spacing: 0

                            StyledText {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                text: Tr.empty + Tr.tr("settings_default_media")
                                font: Tokens.font.body.small
                                elide: Text.ElideRight
                            }

                            StyledText {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                text: Tr.empty + Tr.tr("settings_default_media_sub")
                                color: Colours.palette.m3outline
                                font: Tokens.font.label.small
                                elide: Text.ElideRight
                            }
                        }

                        TextButton {
                            type: TextButton.Tonal
                            isRound: true
                            horizontalPadding: Tokens.padding.large
                            verticalPadding: Tokens.padding.small
                            visible: !AppController.isDefaultMediaViewer
                            text: Tr.empty + Tr.tr("btn_set_default")
                            onClicked: AppController.setAsDefaultMediaViewer()
                        }
                    }
                }

                NavRow {
                    last: true
                    icon: AppController.isNestIconThemeActive ? "verified" : "interests"
                    text: Tr.empty + Tr.tr("settings_nest_icons")
                    subtext: Tr.empty + Tr.tr("settings_nest_icons_sub")
                    onClicked: root.subPage = "icons"
                }

                // 4. О приложении
                SectionHeader {
                    text: Tr.empty + Tr.tr("settings_sec_about")
                }

                InfoRow {
                    first: true
                    icon: "apps"
                    label: Tr.empty + Tr.tr("settings_version")
                    value: "1.1.0"
                }

                ConnectedRect {
                    id: githubRow

                    last: true
                    Layout.fillWidth: true
                    implicitHeight: githubInner.implicitHeight + Tokens.padding.medium * 2

                    StateLayer {
                        topLeftRadius: parent.topLeftRadius
                        topRightRadius: parent.topRightRadius
                        bottomLeftRadius: parent.bottomLeftRadius
                        bottomRightRadius: parent.bottomRightRadius
                        onClicked: AppController.openUrlExternal("https://github.com/yunscryy/nest")
                    }

                    RowLayout {
                        id: githubInner

                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.leftMargin: Tokens.padding.large
                        anchors.rightMargin: Tokens.padding.large
                        spacing: Tokens.spacing.medium

                        Image {
                            Layout.alignment: Qt.AlignVCenter
                            Layout.preferredWidth: Tokens.dp(20)
                            Layout.preferredHeight: Tokens.dp(20)
                            sourceSize.width: Tokens.dp(24)
                            sourceSize.height: Tokens.dp(24)
                            source: root.githubIconSvgUri
                            fillMode: Image.PreserveAspectFit
                        }

                        Column {
                            Layout.fillWidth: true
                            spacing: 0

                            StyledText {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                text: Tr.empty + Tr.tr("settings_github")
                                font: Tokens.font.body.small
                                elide: Text.ElideRight
                            }

                            StyledText {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                text: Tr.empty + Tr.tr("settings_github_sub")
                                color: Colours.palette.m3outline
                                font: Tokens.font.label.small
                                elide: Text.ElideRight
                            }
                        }

                        MaterialIcon {
                            Layout.alignment: Qt.AlignVCenter
                            text: "open_in_new"
                            fontStyle: Tokens.font.icon.medium
                            color: Colours.palette.m3onSurfaceVariant
                        }
                    }
                }
            }
        }
    }

    // Subpage 1: Внешний вид
    SubPageContainer {
        pageId: "appearance"
        pageTitle: Tr.empty + Tr.tr("settings_sec_appearance")

        SectionHeader {
            first: true
            text: Tr.empty + Tr.tr("settings_sub_theme")
        }

        SelectRow {
            id: themeRow

            first: true
            menuOnTop: false
            label: Tr.empty + Tr.tr("settings_theme")
            subtext: Tr.empty + Tr.tr("settings_theme_sub")
            menuItems: [
                MenuItem { id: themeSystemItem; value: "system"; text: Tr.empty + Tr.tr("settings_theme_system"); activeIcon: "contrast"; icon: AppController.themeMode === "system" ? "check" : "" },
                MenuItem { id: themeDarkItem; value: "dark"; text: Tr.empty + Tr.tr("settings_theme_dark"); activeIcon: "dark_mode"; icon: AppController.themeMode === "dark" ? "check" : "" },
                MenuItem { id: themeLightItem; value: "light"; text: Tr.empty + Tr.tr("settings_theme_light"); activeIcon: "light_mode"; icon: AppController.themeMode === "light" ? "check" : "" }
            ]
            onSelected: item => {
                if (item && item.value !== undefined)
                    AppController.themeMode = String(item.value);
            }

            Binding {
                target: themeRow
                property: "active"
                value: {
                    if (AppController.themeMode === "dark")
                        return themeDarkItem;
                    if (AppController.themeMode === "light")
                        return themeLightItem;
                    return themeSystemItem;
                }
            }
        }

        SelectRow {
            id: variantRow

            property var dynamicPalItems: []

            last: Colours.systemAccentAvailable || !Colours.currentPaletteUsesAccent
            label: Tr.empty + Tr.tr("settings_variant")
            subtext: Tr.empty + Tr.tr("settings_variant_sub")
            onSelected: item => {
                if (item && item.value !== undefined)
                    AppController.themeVariant = String(item.value);
            }

            Component {
                id: palMenuItemComp

                MenuItem {}
            }

            function buildPalMenu(): void {
                const list = Colours.availablePalettes || [];
                const created = [];
                for (let i = 0; i < list.length; ++i) {
                    const p = list[i];
                    const pid = String(p.id || "");
                    const nKey = String(p.nameKey || "");
                    const labelTxt = nKey.length > 0 ? Tr.tr(nKey) : String(p.name || pid);
                    const obj = palMenuItemComp.createObject(variantRow, {
                        value: pid,
                        text: labelTxt,
                        activeIcon: String(p.icon || "palette"),
                        icon: ""
                    });
                    if (obj)
                        created.push(obj);
                }
                dynamicPalItems = created;
                menuItems = created;
                syncPalMenuState();
            }

            function syncPalMenuState(): void {
                const items = dynamicPalItems || [];
                if (items.length === 0)
                    return;
                const cur = AppController.themeVariant;
                let matched = null;
                for (let i = 0; i < items.length; ++i) {
                    const it = items[i];
                    if (!it)
                        continue;
                    const isCur = (String(it.value || "") === cur);
                    it.icon = isCur ? "check" : "";
                    if (isCur)
                        matched = it;
                }
                active = matched || items[0];
            }

            Component.onCompleted: buildPalMenu()

            Connections {
                target: Colours
                function onPalettesChanged(): void {
                    variantRow.buildPalMenu();
                }
                function onSchemeReloaded(): void {
                    variantRow.syncPalMenuState();
                }
            }

            Connections {
                target: Tr
                function onLanguageChanged(): void {
                    variantRow.buildPalMenu();
                }
            }
        }

        ConnectedRect {
            visible: !Colours.systemAccentAvailable && Colours.currentPaletteUsesAccent
            last: true
            Layout.fillWidth: true
            implicitHeight: hexRow.implicitHeight + Tokens.padding.small * 2

            RowLayout {
                id: hexRow

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.margins: Tokens.padding.large
                spacing: Tokens.spacing.medium

                StyledRect {
                    Layout.alignment: Qt.AlignVCenter
                    implicitWidth: Tokens.dp(24)
                    implicitHeight: Tokens.dp(24)
                    radius: Tokens.rounding.full
                    color: Colours.palette.m3primary
                    border.width: 1
                    border.color: Qt.alpha(Colours.palette.m3outline, 0.3)
                }

                Column {
                    Layout.fillWidth: true
                    spacing: 0

                    StyledText {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        text: Tr.empty + Tr.tr("settings_custom_hex")
                        font: Tokens.font.body.small
                        elide: Text.ElideRight
                    }

                    StyledText {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        text: Tr.empty + Tr.tr("settings_custom_hex_sub")
                        color: Colours.palette.m3outline
                        font: Tokens.font.label.small
                        elide: Text.ElideRight
                    }
                }

                StyledTextField {
                    id: hexInput

                    Layout.preferredWidth: Tokens.dp(118)
                    text: AppController.customAccentHex
                    placeholderText: "#4285f4"
                    maximumLength: 7
                    font: Tokens.font.mono.small
                    onTextEdited: {
                        const raw = text.trim();
                        const candidate = raw.startsWith("#") ? raw : ("#" + raw);
                        if (/^#[0-9A-Fa-f]{6}$/.test(candidate)) {
                            AppController.appColorMode = "custom";
                            AppController.customAccentHex = candidate;
                        }
                    }
                    onAccepted: {
                        const raw = text.trim();
                        const candidate = raw.startsWith("#") ? raw : ("#" + raw);
                        if (/^#[0-9A-Fa-f]{6}$/.test(candidate)) {
                            AppController.appColorMode = "custom";
                            AppController.customAccentHex = candidate;
                        } else {
                            text = AppController.customAccentHex;
                        }
                    }
                }
            }
        }

        SectionHeader {
            text: Tr.empty + Tr.tr("settings_sub_effects")
        }

        ToggleRow {
            id: transparencyToggle

            first: true
            text: Tr.empty + Tr.tr("settings_transparency")
            subtext: Tr.empty + Tr.tr("settings_transparency_sub")
            onToggled: AppController.transparencyEnabled = checked

            Binding {
                target: transparencyToggle
                property: "checked"
                value: AppController.transparencyEnabled
            }
        }

        ToggleRow {
            id: itemBgToggle

            text: Tr.empty + Tr.tr("settings_item_bg")
            subtext: Tr.empty + Tr.tr("settings_item_bg_sub")
            onToggled: AppController.showItemBackground = checked

            Binding {
                target: itemBgToggle
                property: "checked"
                value: AppController.showItemBackground
            }
        }

        SelectRow {
            id: animSpeedRow

            menuOnTop: false
            label: Tr.empty + Tr.tr("settings_anim_speed")
            subtext: Tr.empty + Tr.tr("settings_anim_speed_sub")
            menuItems: [
                MenuItem { id: animSpeedOffItem; value: 0.0; text: Tr.empty + Tr.tr("anim_speed_off"); activeIcon: "motion_photos_off"; icon: AppController.animationSpeed <= 0.01 ? "check" : "" },
                MenuItem { id: animSpeed05Item; value: 0.5; text: "0.5×"; activeIcon: "speed"; icon: Math.abs(AppController.animationSpeed - 0.5) < 0.05 ? "check" : "" },
                MenuItem { id: animSpeed075Item; value: 0.75; text: "0.75×"; activeIcon: "speed"; icon: Math.abs(AppController.animationSpeed - 0.75) < 0.05 ? "check" : "" },
                MenuItem { id: animSpeed10Item; value: 1.0; text: "1.0×"; activeIcon: "speed"; icon: Math.abs(AppController.animationSpeed - 1.0) < 0.05 ? "check" : "" },
                MenuItem { id: animSpeed125Item; value: 1.25; text: "1.25×"; activeIcon: "speed"; icon: Math.abs(AppController.animationSpeed - 1.25) < 0.05 ? "check" : "" },
                MenuItem { id: animSpeed15Item; value: 1.5; text: "1.5×"; activeIcon: "speed"; icon: Math.abs(AppController.animationSpeed - 1.5) < 0.05 ? "check" : "" },
                MenuItem { id: animSpeed20Item; value: 2.0; text: "2.0×"; activeIcon: "speed"; icon: Math.abs(AppController.animationSpeed - 2.0) < 0.05 ? "check" : "" }
            ]
            onSelected: item => {
                if (item && item.value !== undefined)
                    AppController.animationSpeed = Number(item.value);
            }

            Binding {
                target: animSpeedRow
                property: "active"
                value: {
                    const s = AppController.animationSpeed;
                    if (s <= 0.01)
                        return animSpeedOffItem;
                    if (Math.abs(s - 0.5) < 0.05)
                        return animSpeed05Item;
                    if (Math.abs(s - 0.75) < 0.05)
                        return animSpeed075Item;
                    if (Math.abs(s - 1.25) < 0.05)
                        return animSpeed125Item;
                    if (Math.abs(s - 1.5) < 0.05)
                        return animSpeed15Item;
                    if (Math.abs(s - 2.0) < 0.05)
                        return animSpeed20Item;
                    return animSpeed10Item;
                }
            }
        }

        StepperRow {
            last: true
            label: Tr.empty + Tr.tr("settings_scale")
            subtext: Tr.empty + Tr.tr("settings_scale_sub")
            from: 85
            to: 130
            stepSize: 5
            suffix: "%"
            value: AppController.uiScale
            showReset: false
            onMoved: v => AppController.uiScale = Math.round(v)
        }

        SectionHeader {
            text: Tr.empty + Tr.tr("settings_sub_window")
        }

        ToggleRow {
            id: winControlsToggle

            first: true
            last: true
            text: Tr.empty + Tr.tr("settings_window_controls")
            subtext: Tr.empty + Tr.tr("settings_window_controls_sub")
            onToggled: AppController.showWindowControls = checked

            Binding {
                target: winControlsToggle
                property: "checked"
                value: AppController.showWindowControls
            }
        }
    }

    // Subpage 2: Файлы и интерфейс
    SubPageContainer {
        pageId: "files"
        pageTitle: Tr.empty + Tr.tr("settings_sec_files_title")

        SectionHeader {
            first: true
            text: Tr.empty + Tr.tr("settings_sub_view_folders")
        }

        SelectRow {
            id: folderViewModeRow

            first: true
            menuOnTop: false
            label: Tr.empty + Tr.tr("settings_folder_view_mode")
            subtext: Tr.empty + Tr.tr("settings_folder_view_mode_sub")
            infoItems: [
                {
                    icon: "layers",
                    title: Tr.empty + Tr.tr("folder_view_global"),
                    desc: Tr.empty + Tr.tr("folder_view_desc_global"),
                    active: AppController.folderViewMode === "global"
                },
                {
                    icon: "folder",
                    title: Tr.empty + Tr.tr("folder_view_per_folder"),
                    desc: Tr.empty + Tr.tr("folder_view_desc_per_folder"),
                    active: AppController.folderViewMode === "per_folder"
                }
            ]
            menuItems: [
                MenuItem { id: fvmGlobalItem; value: "global"; text: Tr.empty + Tr.tr("folder_view_global"); activeIcon: "layers"; icon: AppController.folderViewMode === "global" ? "check" : "" },
                MenuItem { id: fvmPerFolderItem; value: "per_folder"; text: Tr.empty + Tr.tr("folder_view_per_folder"); activeIcon: "folder"; icon: AppController.folderViewMode === "per_folder" ? "check" : "" }
            ]
            onSelected: item => {
                if (item && item.value !== undefined)
                    AppController.folderViewMode = String(item.value);
            }

            Binding {
                target: folderViewModeRow
                property: "active"
                value: AppController.folderViewMode === "per_folder" ? fvmPerFolderItem : fvmGlobalItem
            }
        }

        SelectRow {
            id: defaultViewRow

            visible: AppController.folderViewMode === "per_folder"
            menuOnTop: false
            label: Tr.empty + Tr.tr("settings_default_view")
            subtext: Tr.empty + Tr.tr("settings_default_view_sub")
            menuItems: [
                MenuItem { id: viewGridItem; value: "grid"; text: Tr.empty + Tr.tr("view_grid"); activeIcon: "grid_view"; icon: AppController.defaultViewMode === "grid" ? "check" : "" },
                MenuItem { id: viewListItem; value: "list"; text: Tr.empty + Tr.tr("view_list"); activeIcon: "view_list"; icon: AppController.defaultViewMode === "list" ? "check" : "" }
            ]
            onSelected: item => {
                if (item && item.value !== undefined)
                    AppController.defaultViewMode = String(item.value);
            }

            Binding {
                target: defaultViewRow
                property: "active"
                value: AppController.defaultViewMode === "list" ? viewListItem : viewGridItem
            }
        }

        ToggleRow {
            id: foldersFirstToggle

            visible: AppController.folderViewMode === "per_folder"
            text: Tr.empty + Tr.tr("settings_folders_first")
            subtext: Tr.empty + Tr.tr("settings_folders_first_sub")
            onToggled: AppController.foldersFirst = checked

            Binding {
                target: foldersFirstToggle
                property: "checked"
                value: AppController.foldersFirst
            }
        }

        ToggleRow {
            id: showHiddenToggle

            visible: AppController.folderViewMode === "per_folder"
            text: Tr.empty + Tr.tr("settings_show_hidden")
            subtext: Tr.empty + Tr.tr("settings_show_hidden_sub")
            onToggled: AppController.showHidden = checked

            Binding {
                target: showHiddenToggle
                property: "checked"
                value: AppController.showHidden
            }
        }

        ToggleRow {
            id: showExtToggle

            last: true
            text: Tr.empty + Tr.tr("settings_show_ext")
            subtext: Tr.empty + Tr.tr("settings_show_ext_sub")
            onToggled: AppController.showFileExtensions = checked

            Binding {
                target: showExtToggle
                property: "checked"
                value: AppController.showFileExtensions
            }
        }

        SectionHeader {
            text: Tr.empty + Tr.tr("settings_sub_list_nav")
        }

        NavRow {
            first: true
            icon: "view_column"
            text: Tr.empty + Tr.tr("settings_list_columns")
            subtext: Tr.empty + Tr.tr("settings_list_columns_sub")
            onClicked: root.subPage = "columns"
        }

        ToggleRow {
            id: treeViewToggle

            text: Tr.empty + Tr.tr("settings_tree_view")
            subtext: Tr.empty + Tr.tr("settings_tree_view_sub")
            onToggled: AppController.treeViewEnabled = checked

            Binding {
                target: treeViewToggle
                property: "checked"
                value: AppController.treeViewEnabled
            }
        }

        ToggleRow {
            id: singleClickToggle

            last: true
            text: Tr.empty + Tr.tr("settings_single_click")
            subtext: Tr.empty + Tr.tr("settings_single_click_sub")
            onToggled: AppController.singleClickOpen = checked

            Binding {
                target: singleClickToggle
                property: "checked"
                value: AppController.singleClickOpen
            }
        }

        SectionHeader {
            text: Tr.empty + Tr.tr("settings_sub_thumbnails")
        }

        ToggleRow {
            id: showThumbsToggle

            first: true
            text: Tr.empty + Tr.tr("settings_show_thumbnails")
            subtext: Tr.empty + Tr.tr("settings_show_thumbnails_sub")
            onToggled: AppController.showThumbnails = checked

            Binding {
                target: showThumbsToggle
                property: "checked"
                value: AppController.showThumbnails
            }
        }

        ToggleRow {
            id: mediaBadgesToggle

            last: true
            text: Tr.empty + Tr.tr("settings_media_badges")
            subtext: Tr.empty + Tr.tr("settings_media_badges_sub")
            onToggled: AppController.showMediaBadges = checked

            Binding {
                target: mediaBadgesToggle
                property: "checked"
                value: AppController.showMediaBadges
            }
        }

        SectionHeader {
            text: Tr.empty + Tr.tr("settings_sub_clipboard")
        }

        SelectRow {
            id: clipImgModeRow

            first: true
            label: Tr.empty + Tr.tr("settings_clip_img_mode")
            subtext: Tr.empty + Tr.tr("settings_clip_img_mode_sub")
            menuItems: [
                MenuItem {
                    id: clipImgAutoItem
                    value: "auto"
                    text: Tr.empty + Tr.tr("clip_img_auto")
                    activeIcon: "content_paste"
                    icon: AppController.clipboardImagePasteMode === "auto" ? "check" : ""
                },
                MenuItem {
                    id: clipImgPromptItem
                    value: "prompt"
                    text: Tr.empty + Tr.tr("clip_img_prompt")
                    activeIcon: "edit"
                    icon: AppController.clipboardImagePasteMode === "prompt" ? "check" : ""
                }
            ]
            onSelected: item => {
                if (item && item.value !== undefined)
                    AppController.clipboardImagePasteMode = String(item.value);
            }

            Binding {
                target: clipImgModeRow
                property: "active"
                value: AppController.clipboardImagePasteMode === "prompt" ? clipImgPromptItem : clipImgAutoItem
            }
        }

        ToggleRow {
            id: clipBannerToggle

            last: true
            text: Tr.empty + Tr.tr("settings_clip_banner")
            subtext: Tr.empty + Tr.tr("settings_clip_banner_sub")
            onToggled: AppController.showClipboardBanner = checked

            Binding {
                target: clipBannerToggle
                property: "checked"
                value: AppController.showClipboardBanner
            }
        }

        SectionHeader {
            text: Tr.empty + Tr.tr("settings_sub_menu")
        }

        ToggleRow {
            id: compactCtxToggle

            first: true
            text: Tr.empty + Tr.tr("settings_compact_ctx")
            subtext: Tr.empty + Tr.tr("settings_compact_ctx_sub")
            onToggled: AppController.compactContextMenu = checked

            Binding {
                target: compactCtxToggle
                property: "checked"
                value: AppController.compactContextMenu
            }
        }

        ToggleRow {
            id: showDeleteToggle

            text: Tr.empty + Tr.tr("settings_show_delete")
            subtext: Tr.empty + Tr.tr("settings_show_delete_sub")
            onToggled: AppController.showPermanentDelete = checked

            Binding {
                target: showDeleteToggle
                property: "checked"
                value: AppController.showPermanentDelete
            }
        }

        ToggleRow {
            id: showDuplicateToggle

            last: true
            text: Tr.empty + Tr.tr("settings_show_duplicate")
            subtext: Tr.empty + Tr.tr("settings_show_duplicate_sub")
            onToggled: AppController.showDuplicateAction = checked

            Binding {
                target: showDuplicateToggle
                property: "checked"
                value: AppController.showDuplicateAction
            }
        }
    }

    // Subpage 3: Окна и поведение
    SubPageContainer {
        pageId: "behavior"
        pageTitle: Tr.empty + Tr.tr("settings_sec_behavior")

        SectionHeader {
            first: true
            text: Tr.empty + Tr.tr("settings_sub_performance")
        }

        SelectRow {
            id: perfProfileRow

            first: true
            last: true
            label: Tr.empty + Tr.tr("settings_perf_profile")
            subtext: Tr.empty + Tr.tr("settings_perf_profile_sub")
            infoItems: [
                {
                    icon: "tune",
                    title: Tr.empty + Tr.tr("perf_mode_normal"),
                    desc: Tr.empty + Tr.tr("perf_mode_desc_normal"),
                    active: AppController.performanceProfile !== "low_memory"
                },
                {
                    icon: "memory",
                    title: Tr.empty + Tr.tr("perf_mode_low_memory"),
                    desc: Tr.empty + Tr.tr("perf_mode_desc_low_memory"),
                    active: AppController.performanceProfile === "low_memory"
                }
            ]
            menuItems: [
                MenuItem { id: ppNormalItem; value: "normal"; text: Tr.empty + Tr.tr("perf_mode_normal"); activeIcon: "tune"; icon: AppController.performanceProfile !== "low_memory" ? "check" : "" },
                MenuItem { id: ppLowItem; value: "low_memory"; text: Tr.empty + Tr.tr("perf_mode_low_memory"); activeIcon: "memory"; icon: AppController.performanceProfile === "low_memory" ? "check" : "" }
            ]
            onSelected: item => {
                if (item && item.value !== undefined)
                    AppController.performanceProfile = String(item.value);
            }

            Binding {
                target: perfProfileRow
                property: "active"
                value: AppController.performanceProfile === "low_memory" ? ppLowItem : ppNormalItem
            }
        }

        SectionHeader {
            text: Tr.empty + Tr.tr("settings_sub_explorer")
        }

        SelectRow {
            id: windowModeRow

            first: true
            label: Tr.empty + Tr.tr("settings_window_mode")
            subtext: Tr.empty + Tr.tr("settings_window_mode_sub")
            infoItems: [
                {
                    icon: "web_asset",
                    title: Tr.empty + Tr.tr("win_mode_single"),
                    desc: Tr.empty + Tr.tr("win_mode_desc_single"),
                    active: AppController.windowMode === "single"
                },
                {
                    icon: "picture_in_picture_alt",
                    title: Tr.empty + Tr.tr("win_mode_balanced"),
                    desc: Tr.empty + Tr.tr("win_mode_desc_balanced"),
                    active: AppController.windowMode === "balanced"
                },
                {
                    icon: "filter_none",
                    title: Tr.empty + Tr.tr("win_mode_multi"),
                    desc: Tr.empty + Tr.tr("win_mode_desc_multi"),
                    active: AppController.windowMode === "multi"
                }
            ]
            menuItems: [
                MenuItem { id: wmSingleItem; value: "single"; text: Tr.empty + Tr.tr("win_mode_single"); activeIcon: "web_asset"; icon: AppController.windowMode === "single" ? "check" : "" },
                MenuItem { id: wmBalancedItem; value: "balanced"; text: Tr.empty + Tr.tr("win_mode_balanced"); activeIcon: "picture_in_picture_alt"; icon: AppController.windowMode === "balanced" ? "check" : "" },
                MenuItem { id: wmMultiItem; value: "multi"; text: Tr.empty + Tr.tr("win_mode_multi"); activeIcon: "filter_none"; icon: AppController.windowMode === "multi" ? "check" : "" }
            ]
            onSelected: item => {
                if (item && item.value !== undefined)
                    AppController.windowMode = String(item.value);
            }

            Binding {
                target: windowModeRow
                property: "active"
                value: {
                    if (AppController.windowMode === "single")
                        return wmSingleItem;
                    if (AppController.windowMode === "multi")
                        return wmMultiItem;
                    return wmBalancedItem;
                }
            }
        }

        SelectRow {
            id: pickerModeRow

            visible: AppController.nativeTilingWm
            label: Tr.empty + Tr.tr("settings_picker_mode")
            subtext: Tr.empty + Tr.tr("settings_picker_mode_sub")
            menuItems: [
                MenuItem { id: pmFloating; value: "floating"; text: Tr.empty + Tr.tr("picker_mode_floating"); activeIcon: "picture_in_picture_alt"; icon: AppController.pickerWindowMode === "floating" ? "check" : "" },
                MenuItem { id: pmTiled; value: "tiled"; text: Tr.empty + Tr.tr("picker_mode_tiled"); activeIcon: "dock_to_right"; icon: AppController.pickerWindowMode === "tiled" ? "check" : "" }
            ]
            onSelected: item => {
                if (item && item.value !== undefined)
                    AppController.pickerWindowMode = String(item.value);
            }

            Binding {
                target: pickerModeRow
                property: "active"
                value: AppController.pickerWindowMode === "tiled" ? pmTiled : pmFloating
            }
        }

        ToggleRow {
            id: saveSessionToggle

            text: Tr.empty + Tr.tr("settings_save_session")
            subtext: Tr.empty + Tr.tr("settings_save_session_sub")
            onToggled: AppController.saveSession = checked

            Binding {
                target: saveSessionToggle
                property: "checked"
                value: AppController.saveSession
            }
        }

        ToggleRow {
            id: autoHideTabbarToggle

            text: Tr.empty + Tr.tr("set_auto_hide_tabbar")
            subtext: Tr.empty + Tr.tr("set_auto_hide_tabbar_desc")
            onToggled: AppController.autoHideTabBar = checked

            Binding {
                target: autoHideTabbarToggle
                property: "checked"
                value: AppController.autoHideTabBar
            }
        }

        ToggleRow {
            id: transferTabsOnCloseToggle

            visible: AppController.windowMode === "balanced"
            text: Tr.empty + Tr.tr("set_transfer_tabs_on_close")
            subtext: Tr.empty + Tr.tr("set_transfer_tabs_on_close_desc")
            onToggled: AppController.transferTabsOnClose = checked

            Binding {
                target: transferTabsOnCloseToggle
                property: "checked"
                value: AppController.transferTabsOnClose
            }
        }

        StepperRow {
            last: true
            label: Tr.empty + Tr.tr("settings_scroll_speed")
            subtext: Tr.empty + Tr.tr("settings_scroll_speed_sub")
            from: 50
            to: 250
            stepSize: 10
            suffix: "%"
            value: Math.round(AppController.scrollSpeed * 100)
            showReset: false
            onMoved: v => AppController.scrollSpeed = Math.round(v) / 100.0
        }

        SectionHeader {
            text: Tr.empty + Tr.tr("settings_sub_viewers_behavior")
        }

        ToggleRow {
            id: ignoreDefViewerToggle

            first: true
            text: Tr.empty + Tr.tr("settings_ignore_default_viewer")
            subtext: Tr.empty + Tr.tr("settings_ignore_default_viewer_sub")
            onToggled: AppController.ignoreDefaultViewerInExplorer = checked

            Binding {
                target: ignoreDefViewerToggle
                property: "checked"
                value: AppController.ignoreDefaultViewerInExplorer
            }
        }

        SelectRow {
            id: viewerOpenModeRow

            label: Tr.empty + Tr.tr("set_viewer_open_mode")
            subtext: Tr.empty + Tr.tr("set_viewer_open_mode_desc")
            menuItems: [
                MenuItem { id: voCurrentTab; value: "current_tab"; text: Tr.empty + Tr.tr("set_viewer_open_current"); activeIcon: "tab"; icon: AppController.viewerOpenMode === "current_tab" ? "check" : "" },
                MenuItem { id: voNewTab; value: "new_tab"; text: Tr.empty + Tr.tr("set_viewer_open_new_tab"); activeIcon: "tab_new_right"; icon: AppController.viewerOpenMode === "new_tab" ? "check" : "" }
            ]
            onSelected: item => {
                if (item && item.value !== undefined)
                    AppController.viewerOpenMode = String(item.value);
            }

            Binding {
                target: viewerOpenModeRow
                property: "active"
                value: AppController.viewerOpenMode === "new_tab" ? voNewTab : voCurrentTab
            }
        }

        ToggleRow {
            id: pauseMediaOnTabSwitchToggle

            text: Tr.empty + Tr.tr("set_pause_media_on_tab_switch")
            subtext: Tr.empty + Tr.tr("set_pause_media_on_tab_switch_desc")
            onToggled: AppController.pauseMediaOnTabSwitch = checked

            Binding {
                target: pauseMediaOnTabSwitchToggle
                property: "checked"
                value: AppController.pauseMediaOnTabSwitch
            }
        }

        ToggleRow {
            id: resumeAudioToggle

            text: Tr.empty + Tr.tr("settings_resume_audio_video")
            subtext: Tr.empty + Tr.tr("settings_resume_audio_video_sub")
            onToggled: AppController.resumeAudioAfterVideo = checked

            Binding {
                target: resumeAudioToggle
                property: "checked"
                value: AppController.resumeAudioAfterVideo
            }
        }

        ToggleRow {
            id: simultaneousAudioToggle

            text: Tr.empty + Tr.tr("set_allow_simultaneous_audio")
            subtext: Tr.empty + Tr.tr("set_allow_simultaneous_audio_desc")
            onToggled: AppController.allowSimultaneousAudio = checked

            Binding {
                target: simultaneousAudioToggle
                property: "checked"
                value: AppController.allowSimultaneousAudio
            }
        }

        ToggleRow {
            id: builtInTermToggle

            last: true
            text: Tr.empty + Tr.tr("settings_builtin_terminal")
            subtext: Tr.empty + Tr.tr("settings_builtin_terminal_sub")
            onToggled: AppController.builtInTerminalEnabled = checked

            Binding {
                target: builtInTermToggle
                property: "checked"
                value: AppController.builtInTerminalEnabled
            }
        }
    }

    // Sidebar Places Sub-page
    PlacesSettingsPage {
        id: placesSubPage

        anchors.fill: parent
        topRightReserve: root.topRightReserve
        showBackButton: true
        layer.enabled: opacity < 1
        visible: opacity > 0.01
        enabled: root.subPage === "places"
        opacity: root.subPage === "places" ? 1 : 0
        onBackRequested: root.subPage = ""

        transform: Translate {
            x: root.subPage === "places" ? 0 : 24

            Behavior on x {
                Anim {
                    type: Anim.FastSpatial
                }
            }
        }

        Behavior on opacity {
            Anim {
                type: Anim.DefaultEffects
            }
        }
    }

    // Shortcuts Sub-page
    ShortcutsSettingsPage {
        id: shortcutsSubPage

        anchors.fill: parent
        topRightReserve: root.topRightReserve
        showBackButton: true
        layer.enabled: opacity < 1
        visible: opacity > 0.01
        enabled: root.subPage === "shortcuts"
        opacity: root.subPage === "shortcuts" ? 1 : 0
        onBackRequested: root.subPage = ""

        transform: Translate {
            x: root.subPage === "shortcuts" ? 0 : 24

            Behavior on x {
                Anim {
                    type: Anim.FastSpatial
                }
            }
        }

        Behavior on opacity {
            Anim {
                type: Anim.DefaultEffects
            }
        }
    }

    // Plugins Sub-page
    PluginsSettingsPage {
        id: pluginsSubPage

        anchors.fill: parent
        topRightReserve: root.topRightReserve
        showBackButton: true
        layer.enabled: opacity < 1
        visible: opacity > 0.01
        enabled: root.subPage === "plugins"
        opacity: root.subPage === "plugins" ? 1 : 0
        onBackRequested: root.subPage = ""
        onInstallArchiveRequested: root.installPluginArchiveRequested()
        onConfirmDialogRequested: (h, b, a, d, cb) => root.confirmDialogRequested(h, b, a, d, cb)

        transform: Translate {
            x: root.subPage === "plugins" ? 0 : 24

            Behavior on x {
                Anim {
                    type: Anim.FastSpatial
                }
            }
        }

        Behavior on opacity {
            Anim {
                type: Anim.DefaultEffects
            }
        }
    }

    // Nest Icons Sub-page
    IconThemeSettingsPage {
        id: iconsSubPage

        anchors.fill: parent
        topRightReserve: root.topRightReserve
        showBackButton: true
        layer.enabled: opacity < 1
        visible: opacity > 0.01
        enabled: root.subPage === "icons"
        opacity: root.subPage === "icons" ? 1 : 0
        onBackRequested: root.subPage = ""

        transform: Translate {
            x: root.subPage === "icons" ? 0 : 24

            Behavior on x {
                Anim {
                    type: Anim.FastSpatial
                }
            }
        }

        Behavior on opacity {
            Anim {
                type: Anim.DefaultEffects
            }
        }
    }

    // List Columns Sub-page
    ListColumnsSettingsPage {
        id: columnsSubPage

        anchors.fill: parent
        topRightReserve: root.topRightReserve
        showBackButton: true
        layer.enabled: opacity < 1
        visible: opacity > 0.01
        enabled: root.subPage === "columns"
        opacity: root.subPage === "columns" ? 1 : 0
        onBackRequested: root.subPage = "files"

        transform: Translate {
            x: root.subPage === "columns" ? 0 : 24

            Behavior on x {
                Anim {
                    type: Anim.FastSpatial
                }
            }
        }

        Behavior on opacity {
            Anim {
                type: Anim.DefaultEffects
            }
        }
    }
}
