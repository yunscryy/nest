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
        subPage = (name === "files") ? "explorer" : name;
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

    // Palette MenuItems are built dynamically from Colours.availablePalettes in variantRow below

    component SubPageContainer: Item {
        id: subFrame

        required property string pageId
        required property string pageTitle
        default property alias pageContent: subCol.data

        anchors.fill: parent
        visible: opacity > 0.01
        enabled: root.subPage === subFrame.pageId
        opacity: root.subPage === subFrame.pageId ? 1 : 0

        transform: Translate {
            x: root.subPage === subFrame.pageId ? 0 : 36

            Behavior on x {
                Anim {
                    type: Anim.FastSpatial
                }
            }
        }

        Behavior on opacity {
            Anim {
                type: Anim.SlowEffects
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
        visible: opacity > 0.01
        enabled: root.subPage === ""
        opacity: root.subPage === "" ? 1 : 0

        transform: Translate {
            x: root.subPage === "" ? 0 : -36

            Behavior on x {
                Anim {
                    type: Anim.FastSpatial
                }
            }
        }

        Behavior on opacity {
            Anim {
                type: Anim.SlowEffects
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
                    icon: "tune"
                    text: Tr.empty + Tr.tr("settings_sec_files_title")
                    subtext: Tr.empty + Tr.tr("settings_sec_files_sub")
                    onClicked: root.subPage = "explorer"
                }

                NavRow {
                    icon: "web_asset"
                    text: Tr.empty + Tr.tr("settings_sec_windows")
                    subtext: Tr.empty + Tr.tr("settings_sec_windows_sub")
                    onClicked: root.subPage = "windows"
                }

                NavRow {
                    icon: "movie"
                    text: Tr.empty + Tr.tr("settings_sec_media")
                    subtext: Tr.empty + Tr.tr("settings_sec_media_sub")
                    onClicked: root.subPage = "media"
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
                    subtext: Tr.empty + Tr.tr("settings_sec_shortcuts_sub")
                    onClicked: root.subPage = "shortcuts"
                }

                NavRow {
                    last: true
                    icon: "extension"
                    text: Tr.empty + Tr.tr("settings_plugins")
                    subtext: Tr.empty + Tr.tr("settings_plugins_sub")
                    onClicked: root.subPage = "plugins"
                }

                // 2. Система
                SectionHeader {
                    text: Tr.empty + Tr.tr("settings_sec_system")
                }

                // Сделать проводником по умолчанию
                ConnectedRect {
                    first: true
                    Layout.fillWidth: true
                    implicitHeight: defaultFmRow.implicitHeight + Tokens.padding.small * 2
                    color: Colours.layer(Colours.palette.m3surfaceContainerHigh, 1)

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

                // Просмотр медиа по умолчанию
                ConnectedRect {
                    Layout.fillWidth: true
                    implicitHeight: defaultMediaRow.implicitHeight + Tokens.padding.small * 2
                    color: Colours.layer(Colours.palette.m3surfaceContainerHigh, 1)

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
                    icon: "interests"
                    text: Tr.empty + Tr.tr("settings_nest_icons")
                    subtext: Tr.empty + Tr.tr("settings_nest_icons_sub")
                    onClicked: root.subPage = "icons"
                }

                // 3. О приложении
                SectionHeader {
                    text: Tr.empty + Tr.tr("settings_sec_about")
                }

                InfoRow {
                    first: true
                    last: true
                    icon: "apps"
                    label: Tr.empty + Tr.tr("settings_version")
                    value: "1.0.0"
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
            color: Colours.layer(Colours.palette.m3surfaceContainerHigh, 1)

            RowLayout {
                id: hexRow

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.margins: Tokens.padding.large
                spacing: Tokens.spacing.medium

                Rectangle {
                    id: swatchBox

                    readonly property string trimmedHex: {
                        const raw = hexInput.text.trim();
                        return raw.startsWith("#") ? raw : ("#" + raw);
                    }
                    readonly property bool validHex: /^#[0-9A-Fa-f]{6}$/.test(trimmedHex)

                    width: Tokens.dp(24)
                    height: Tokens.dp(24)
                    radius: Tokens.rounding.small
                    color: validHex ? trimmedHex : Colours.palette.m3primary
                    border.width: 1
                    border.color: Qt.alpha(Colours.palette.m3outline, 0.4)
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
            id: animToggle

            text: Tr.empty + Tr.tr("settings_animations")
            subtext: Tr.empty + Tr.tr("settings_animations_sub")
            onToggled: AppController.animationsEnabled = checked

            Binding {
                target: animToggle
                property: "checked"
                value: AppController.animationsEnabled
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
    }

    // Subpage 2: Проводник и файлы
    SubPageContainer {
        pageId: "explorer"
        pageTitle: Tr.empty + Tr.tr("settings_sec_files_title")

        SectionHeader {
            first: true
            text: Tr.empty + Tr.tr("settings_sub_display")
        }

        ToggleRow {
            id: smartViewToggle

            first: true
            text: Tr.empty + Tr.tr("settings_smart_view")
            subtext: Tr.empty + Tr.tr("settings_smart_view_sub")
            onToggled: AppController.smartViewEnabled = checked

            Binding {
                target: smartViewToggle
                property: "checked"
                value: AppController.smartViewEnabled
            }
        }

        ToggleRow {
            id: showExtToggle

            text: Tr.empty + Tr.tr("settings_show_ext")
            subtext: Tr.empty + Tr.tr("settings_show_ext_sub")
            onToggled: AppController.showFileExtensions = checked

            Binding {
                target: showExtToggle
                property: "checked"
                value: AppController.showFileExtensions
            }
        }

        ToggleRow {
            id: showTypeColToggle

            text: Tr.empty + Tr.tr("settings_show_type_col")
            subtext: Tr.empty + Tr.tr("settings_show_type_col_sub")
            onToggled: AppController.showFileTypeColumn = checked

            Binding {
                target: showTypeColToggle
                property: "checked"
                value: AppController.showFileTypeColumn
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

            last: true
            text: Tr.empty + Tr.tr("settings_show_delete")
            subtext: Tr.empty + Tr.tr("settings_show_delete_sub")
            onToggled: AppController.showPermanentDelete = checked

            Binding {
                target: showDeleteToggle
                property: "checked"
                value: AppController.showPermanentDelete
            }
        }

        SectionHeader {
            text: Tr.empty + Tr.tr("terminal_title")
        }

        ToggleRow {
            id: builtInTermToggle

            first: true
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

    // Subpage 3: Окна и вкладки
    SubPageContainer {
        pageId: "windows"
        pageTitle: Tr.empty + Tr.tr("settings_sec_windows")

        SectionHeader {
            first: true
            text: Tr.empty + Tr.tr("settings_sub_explorer")
        }

        SelectRow {
            id: windowModeRow

            first: true
            label: Tr.empty + Tr.tr("settings_window_mode")
            subtext: Tr.empty + Tr.tr("settings_window_mode_sub")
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

        ConnectedRect {
            id: winModeInfoCard

            Layout.fillWidth: true
            implicitHeight: winModeDescText.implicitHeight + Tokens.padding.medium * 2

            StyledText {
                id: winModeDescText

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: Tokens.padding.large
                anchors.rightMargin: Tokens.padding.large
                wrapMode: Text.WordWrap
                font: Tokens.font.body.small
                color: Colours.palette.m3onSurfaceVariant
                text: Tr.empty + (
                    AppController.windowMode === "single" ? Tr.tr("win_mode_desc_single")
                    : (AppController.windowMode === "multi" ? Tr.tr("win_mode_desc_multi") : Tr.tr("win_mode_desc_balanced"))
                )
            }
        }

        ToggleRow {
            id: showTabBarToggle

            last: true
            text: Tr.empty + Tr.tr("settings_show_tab_bar")
            subtext: Tr.empty + Tr.tr("settings_show_tab_bar_sub")
            onToggled: AppController.showTabBar = checked

            Binding {
                target: showTabBarToggle
                property: "checked"
                value: AppController.showTabBar
            }
        }

        SectionHeader {
            text: Tr.empty + Tr.tr("settings_sub_window")
        }

        SelectRow {
            id: pickerModeRow

            visible: AppController.nativeTilingWm
            first: true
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
            id: winControlsToggle

            first: !AppController.nativeTilingWm
            text: Tr.empty + Tr.tr("settings_window_controls")
            subtext: Tr.empty + Tr.tr("settings_window_controls_sub")
            onToggled: AppController.showWindowControls = checked

            Binding {
                target: winControlsToggle
                property: "checked"
                value: AppController.showWindowControls
            }
        }

        ToggleRow {
            id: saveSessionToggle

            last: true
            text: Tr.empty + Tr.tr("settings_save_session")
            subtext: Tr.empty + Tr.tr("settings_save_session_sub")
            onToggled: AppController.saveSession = checked

            Binding {
                target: saveSessionToggle
                property: "checked"
                value: AppController.saveSession
            }
        }
    }

    // Subpage 4: Медиа и просмотр
    SubPageContainer {
        pageId: "media"
        pageTitle: Tr.empty + Tr.tr("settings_sec_media")

        SectionHeader {
            first: true
            text: Tr.empty + Tr.tr("settings_sub_explorer")
        }

        ToggleRow {
            id: ignoreDefViewerToggle

            first: true
            last: true
            text: Tr.empty + Tr.tr("settings_ignore_default_viewer")
            subtext: Tr.empty + Tr.tr("settings_ignore_default_viewer_sub")
            onToggled: AppController.ignoreDefaultViewerInExplorer = checked

            Binding {
                target: ignoreDefViewerToggle
                property: "checked"
                value: AppController.ignoreDefaultViewerInExplorer
            }
        }

        SectionHeader {
            text: Tr.empty + Tr.tr("settings_sub_audio")
        }

        SelectRow {
            id: audioViewRow

            first: true
            label: Tr.empty + Tr.tr("settings_audio_view")
            subtext: Tr.empty + Tr.tr("settings_audio_view_sub")
            menuItems: [
                MenuItem {
                    id: avDockItem
                    value: "dock"
                    text: Tr.empty + Tr.tr("audio_view_dock")
                    activeIcon: "dock_to_bottom"
                    icon: AppController.audioPlayerView === "dock" ? "check" : ""
                },
                MenuItem {
                    id: avFullItem
                    value: "full"
                    text: Tr.empty + Tr.tr("audio_view_full")
                    activeIcon: "music_note"
                    icon: AppController.audioPlayerView === "full" ? "check" : ""
                }
            ]
            onSelected: item => {
                if (item && item.value !== undefined)
                    AppController.audioPlayerView = String(item.value);
            }

            Binding {
                target: audioViewRow
                property: "active"
                value: AppController.audioPlayerView === "full" ? avFullItem : avDockItem
            }
        }

        ToggleRow {
            id: resumeAudioToggle

            last: true
            text: Tr.empty + Tr.tr("settings_resume_audio_video")
            subtext: Tr.empty + Tr.tr("settings_resume_audio_video_sub")
            onToggled: AppController.resumeAudioAfterVideo = checked

            Binding {
                target: resumeAudioToggle
                property: "checked"
                value: AppController.resumeAudioAfterVideo
            }
        }
    }

    // Sidebar Places Sub-page
    PlacesSettingsPage {
        id: placesSubPage

        anchors.fill: parent
        topRightReserve: root.topRightReserve
        visible: opacity > 0.01
        enabled: root.subPage === "places"
        opacity: root.subPage === "places" ? 1 : 0
        onBackRequested: root.subPage = ""

        transform: Translate {
            x: root.subPage === "places" ? 0 : 36

            Behavior on x {
                Anim {
                    type: Anim.FastSpatial
                }
            }
        }

        Behavior on opacity {
            Anim {
                type: Anim.SlowEffects
            }
        }
    }

    // Plugins Sub-page
    PluginsSettingsPage {
        id: pluginsSubPage

        anchors.fill: parent
        topRightReserve: root.topRightReserve
        visible: opacity > 0.01
        enabled: root.subPage === "plugins"
        opacity: root.subPage === "plugins" ? 1 : 0
        onBackRequested: root.subPage = ""
        onInstallArchiveRequested: root.installPluginArchiveRequested()
        onConfirmDialogRequested: (h, b, a, d, cb) => root.confirmDialogRequested(h, b, a, d, cb)

        transform: Translate {
            x: root.subPage === "plugins" ? 0 : 36

            Behavior on x {
                Anim {
                    type: Anim.FastSpatial
                }
            }
        }

        Behavior on opacity {
            Anim {
                type: Anim.SlowEffects
            }
        }
    }

    // Icon Theme Sub-page
    IconThemeSettingsPage {
        id: iconsSubPage

        anchors.fill: parent
        topRightReserve: root.topRightReserve
        visible: opacity > 0.01
        enabled: root.subPage === "icons"
        opacity: root.subPage === "icons" ? 1 : 0
        onBackRequested: root.subPage = ""

        transform: Translate {
            x: root.subPage === "icons" ? 0 : 36

            Behavior on x {
                Anim {
                    type: Anim.FastSpatial
                }
            }
        }

        Behavior on opacity {
            Anim {
                type: Anim.SlowEffects
            }
        }
    }

    // Shortcuts Sub-page
    ShortcutsSettingsPage {
        id: shortcutsSubPage

        anchors.fill: parent
        topRightReserve: root.topRightReserve
        visible: opacity > 0.01
        enabled: root.subPage === "shortcuts"
        opacity: root.subPage === "shortcuts" ? 1 : 0
        onBackRequested: root.subPage = ""

        transform: Translate {
            x: root.subPage === "shortcuts" ? 0 : 36

            Behavior on x {
                Anim {
                    type: Anim.FastSpatial
                }
            }
        }

        Behavior on opacity {
            Anim {
                type: Anim.SlowEffects
            }
        }
    }
}
