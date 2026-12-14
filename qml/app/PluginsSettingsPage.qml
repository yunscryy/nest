pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nest.Core
import Nest.Components

Item {
    id: root

    property real topRightReserve: 0
    property bool showBackButton: true
    property var selectedPlugin: null

    signal backRequested()
    signal installArchiveRequested()
    signal confirmDialogRequested(string heading, string body, string acceptLabel, bool destructive, var callback)

    property var _pluginList: PluginManager.plugins

    onVisibleChanged: {
        if (!visible)
            selectedPlugin = null;
        else
            _pluginList = PluginManager.plugins;
    }

    Connections {
        target: PluginManager
        function onPluginsChanged(): void {
            root._pluginList = PluginManager.plugins;
            if (root.selectedPlugin !== null) {
                const pid = String(root.selectedPlugin.id || "");
                let updated = null;
                for (let i = 0; i < root._pluginList.length; i++) {
                    if (String(root._pluginList[i].id || "") === pid) {
                        updated = root._pluginList[i];
                        break;
                    }
                }
                root.selectedPlugin = updated;
            }
        }
    }

    function selectPluginById(pid: string): void {
        root._pluginList = PluginManager.plugins;
        for (let i = 0; i < root._pluginList.length; ++i) {
            if (String(root._pluginList[i].id || "") === pid) {
                root.selectedPlugin = root._pluginList[i];
                return;
            }
        }
    }

    function permissionLabel(perm: string): string {
        switch (perm) {
        case "native_library": return Tr.tr("plugins_perm_native");
        case "run_processes": return Tr.tr("plugins_perm_process");
        case "override_builtin_viewers": return Tr.tr("plugins_perm_override_viewer");
        case "override_terminal": return Tr.tr("plugins_perm_override_terminal");
        case "desktop_integration": return Tr.tr("plugins_perm_desktop");
        case "network": return Tr.tr("plugins_perm_network");
        default: return perm;
        }
    }

    function buildPluginSettingsApi(pluginId: string): var {
        return {
            pluginId: pluginId,
            tr: (k, fb) => PluginManager.pluginTr(pluginId, k, fb || ""),
            arg1: (k, a1) => PluginManager.pluginArg1(pluginId, k, a1),
            arg2: (k, a1, a2) => PluginManager.pluginArg2(pluginId, k, a1, a2),
            getSetting: (k, defVal) => PluginManager.getSetting(pluginId, k, defVal),
            setSetting: (k, val) => PluginManager.setSetting(pluginId, k, val),
            desktopAppInstalled: () => PluginManager.isDesktopAppInstalled(pluginId),
            installDesktopApp: () => PluginManager.installDesktopApp(pluginId),
            uninstallDesktopApp: () => PluginManager.uninstallDesktopApp(pluginId)
        };
    }

    function requestUninstallPlugin(pluginData: var): void {
        const pid = String(pluginData.id || "");
        const pname = String(pluginData.name || pid);
        root.confirmDialogRequested(
            Tr.arg1("plugins_uninstall_title", pname),
            Tr.tr("plugins_uninstall_body"),
            Tr.tr("plugins_uninstall_confirm"),
            true,
            () => PluginManager.uninstallPlugin(pid)
        );
    }

    // Main Plugins List
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Tokens.padding.medium
        spacing: Tokens.spacing.medium
        layer.enabled: opacity < 1
        visible: opacity > 0.01
        enabled: root.selectedPlugin === null
        opacity: root.selectedPlugin === null ? 1 : 0

        transform: Translate {
            x: root.selectedPlugin === null ? 0 : -24
            Behavior on x { Anim { type: Anim.FastSpatial } }
        }
        Behavior on opacity { Anim { type: Anim.DefaultEffects } }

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
                text: Tr.empty + Tr.tr("settings_plugins")
                font: Tokens.font.headline.small
                color: Colours.palette.m3onSurface
                elide: Text.ElideRight
            }
        }

        VerticalFadeFlickable {
            id: listFlick

            Layout.fillWidth: true
            Layout.fillHeight: true
            topMargin: Tokens.padding.extraSmall
            bottomMargin: Tokens.padding.extraLarge
            contentWidth: width
            contentHeight: listCol.implicitHeight

            SmoothWheelHandler {
                flickable: listFlick
                stepPx: 145
            }

            StyledScrollBar.vertical: StyledScrollBar {
                flickable: listFlick
            }

            ColumnLayout {
                id: listCol

                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(listFlick.width - Tokens.padding.large * 2, Tokens.dp(660))
                spacing: Tokens.spacing.extraSmall / 2

                ConnectedRect {
                    visible: root._pluginList.length === 0
                    first: true
                    last: true
                    Layout.fillWidth: true
                    implicitHeight: emptyCol.implicitHeight + Tokens.padding.large * 2

                    ColumnLayout {
                        id: emptyCol

                        anchors.centerIn: parent
                        width: parent.width - Tokens.padding.large * 2
                        spacing: Tokens.spacing.small

                        MaterialIcon {
                            Layout.alignment: Qt.AlignHCenter
                            text: "extension_off"
                            font: Tokens.font.icon.size(32).build()
                            color: Colours.palette.m3onSurfaceVariant
                        }

                        StyledText {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            text: Tr.empty + Tr.tr("plugins_empty")
                            font: Tokens.font.body.medium
                            color: Colours.palette.m3onSurfaceVariant
                        }
                    }
                }

                Repeater {
                    model: root._pluginList

                    delegate: ConnectedRect {
                        id: pluginCard

                        required property int index
                        required property var modelData

                        readonly property var pluginData: modelData
                        readonly property bool isEnabled: Boolean(pluginData.enabled)
                        readonly property bool hasErr: Boolean(pluginData.hasError)
                        readonly property bool canUninstall: Boolean(pluginData.canUninstall)
                        readonly property bool hasSettings: Boolean(pluginData.hasSettings)

                        first: index === 0
                        last: index === root._pluginList.length - 1
                        Layout.fillWidth: true
                        implicitHeight: rowContent.implicitHeight + Tokens.padding.medium * 2

                        RowLayout {
                            id: rowContent

                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: Tokens.padding.large
                            anchors.rightMargin: Tokens.padding.large
                            spacing: Tokens.spacing.medium

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.alignment: Qt.AlignVCenter
                                spacing: Tokens.dp(3)

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Tokens.spacing.small

                                    StyledText {
                                        Layout.maximumWidth: Math.max(Tokens.dp(120), rowContent.width * 0.58)
                                        text: String(pluginCard.pluginData.name || pluginCard.pluginData.id)
                                        font: Tokens.font.body.large
                                        color: Colours.palette.m3onSurface
                                        elide: Text.ElideRight
                                    }

                                    StyledText {
                                        text: "v" + String(pluginCard.pluginData.version || "1.0.0")
                                        font: Tokens.font.label.small
                                        color: Colours.palette.m3onSurfaceVariant
                                    }

                                    Item { Layout.fillWidth: true }
                                }

                                StyledText {
                                    Layout.fillWidth: true
                                    visible: text.length > 0
                                    text: String(pluginCard.pluginData.description || "")
                                    font: Tokens.font.body.small
                                    color: Colours.palette.m3onSurfaceVariant
                                    wrapMode: Text.WordWrap
                                }

                                StyledText {
                                    Layout.fillWidth: true
                                    visible: pluginCard.hasErr
                                    text: String(pluginCard.pluginData.errorString || (Tr.empty + Tr.tr("plugins_load_error")))
                                    font: Tokens.font.label.small
                                    color: Colours.palette.m3error
                                    wrapMode: Text.WordWrap
                                }
                            }

                            RowLayout {
                                Layout.alignment: Qt.AlignVCenter
                                spacing: Tokens.spacing.small

                                IconButton {
                                    Layout.alignment: Qt.AlignVCenter
                                    visible: pluginCard.hasSettings
                                    icon: "settings"
                                    type: IconButton.Text
                                    isRound: true
                                    inactiveOnColour: Colours.palette.m3onSurfaceVariant
                                    font: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                                    onClicked: root.selectedPlugin = pluginCard.pluginData
                                }

                                IconButton {
                                    Layout.alignment: Qt.AlignVCenter
                                    visible: pluginCard.canUninstall
                                    icon: "delete"
                                    type: IconButton.Text
                                    isRound: true
                                    inactiveOnColour: Colours.palette.m3error
                                    font: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                                    onClicked: root.requestUninstallPlugin(pluginCard.pluginData)
                                }

                                StyledSwitch {
                                    id: enableSwitch

                                    Layout.alignment: Qt.AlignVCenter
                                    cLayer: 2
                                    disabled: pluginCard.hasErr
                                    onToggled: PluginManager.setPluginEnabled(String(pluginCard.pluginData.id || ""), checked)

                                    Binding {
                                        target: enableSwitch
                                        property: "checked"
                                        value: pluginCard.isEnabled
                                    }
                                }
                            }
                        }
                    }
                }

                Item {
                    Layout.fillWidth: true
                    implicitHeight: Tokens.spacing.small
                }

                RowButton {
                    first: true
                    last: true
                    icon: "add"
                    text: Tr.empty + Tr.tr("plugins_add_btn")
                    onClicked: root.installArchiveRequested()
                }
            }
        }
    }

    // Plugin Settings Sub-view
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Tokens.padding.medium
        spacing: Tokens.spacing.medium
        layer.enabled: opacity < 1
        visible: opacity > 0.01
        enabled: root.selectedPlugin !== null
        opacity: root.selectedPlugin !== null ? 1 : 0

        transform: Translate {
            x: root.selectedPlugin !== null ? 0 : 24
            Behavior on x { Anim { type: Anim.FastSpatial } }
        }
        Behavior on opacity { Anim { type: Anim.DefaultEffects } }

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
                onClicked: root.selectedPlugin = null
            }

            StyledText {
                Layout.fillWidth: true
                text: Tr.empty + (root.selectedPlugin ? String(root.selectedPlugin.name || root.selectedPlugin.id || "") : "")
                font: Tokens.font.headline.small
                color: Colours.palette.m3onSurface
                elide: Text.ElideRight
            }
        }

        VerticalFadeFlickable {
            id: settingsFlick

            Layout.fillWidth: true
            Layout.fillHeight: true
            topMargin: Tokens.padding.extraSmall
            bottomMargin: Tokens.padding.extraLarge
            contentWidth: width
            contentHeight: settingsCol.implicitHeight

            SmoothWheelHandler {
                flickable: settingsFlick
                stepPx: 145
            }

            StyledScrollBar.vertical: StyledScrollBar {
                flickable: settingsFlick
            }

            ColumnLayout {
                id: settingsCol

                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(settingsFlick.width - Tokens.padding.large * 2, Tokens.dp(660))
                spacing: Tokens.spacing.extraSmall / 2

                Loader {
                    id: customSettingsLoader

                    Layout.fillWidth: true
                    visible: status === Loader.Ready
                    source: root.selectedPlugin && String(root.selectedPlugin.settingsPageUrl || "").length > 0
                        ? String(root.selectedPlugin.settingsPageUrl)
                        : ""
                    onLoaded: {
                        if (!item || !root.selectedPlugin)
                            return;
                        const pid = String(root.selectedPlugin.id || "");
                        // qmllint disable missing-property
                        if (item.hasOwnProperty("pluginId"))
                            item.pluginId = pid;
                        if (item.hasOwnProperty("pluginApi"))
                            item.pluginApi = root.buildPluginSettingsApi(pid);
                        // qmllint enable missing-property
                    }
                }

                Repeater {
                    model: root.selectedPlugin && (!root.selectedPlugin.settingsPageUrl || String(root.selectedPlugin.settingsPageUrl).length === 0)
                        ? (root.selectedPlugin.settingsSchema || [])
                        : []

                    delegate: ConnectedRect {
                        id: schemaCard

                        required property int index
                        required property var modelData

                        readonly property var schemaList: root.selectedPlugin ? (root.selectedPlugin.settingsSchema || []) : []
                        readonly property string pid: root.selectedPlugin ? String(root.selectedPlugin.id || "") : ""
                        readonly property string skey: String(modelData.key || "")
                        readonly property string stype: String(modelData.type || "string")
                        readonly property var curVal: PluginManager.getSetting(pid, skey, modelData["default"])

                        first: index === 0
                        last: index === schemaList.length - 1
                        Layout.fillWidth: true
                        implicitHeight: schemaRow.implicitHeight + Tokens.padding.medium * 2

                        RowLayout {
                            id: schemaRow

                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: Tokens.padding.large
                            anchors.rightMargin: Tokens.padding.large
                            spacing: Tokens.spacing.medium

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.alignment: Qt.AlignVCenter
                                spacing: Tokens.dp(2)

                                StyledText {
                                    Layout.fillWidth: true
                                    text: String(schemaCard.modelData.label || schemaCard.skey)
                                    font: Tokens.font.body.large
                                    color: Colours.palette.m3onSurface
                                    elide: Text.ElideRight
                                }

                                StyledText {
                                    Layout.fillWidth: true
                                    visible: text.length > 0
                                    text: String(schemaCard.modelData.subtext || "")
                                    font: Tokens.font.body.small
                                    color: Colours.palette.m3onSurfaceVariant
                                    wrapMode: Text.WordWrap
                                }
                            }

                            StyledSwitch {
                                Layout.alignment: Qt.AlignVCenter
                                visible: schemaCard.stype === "bool"
                                cLayer: 2
                                checked: Boolean(schemaCard.curVal)
                                onToggled: PluginManager.setSetting(schemaCard.pid, schemaCard.skey, checked)
                            }

                            RowLayout {
                                Layout.alignment: Qt.AlignVCenter
                                visible: schemaCard.stype === "int"
                                spacing: Tokens.spacing.extraSmall

                                IconButton {
                                    icon: "remove"
                                    type: IconButton.Tonal
                                    isRound: true
                                    onClicked: {
                                        const minV = Number(schemaCard.modelData.min ?? 0);
                                        const stepV = Number(schemaCard.modelData.step ?? 1);
                                        PluginManager.setSetting(schemaCard.pid, schemaCard.skey, Math.max(minV, Number(schemaCard.curVal) - stepV));
                                    }
                                }

                                StyledText {
                                    Layout.minimumWidth: Tokens.dp(32)
                                    horizontalAlignment: Text.AlignHCenter
                                    text: String(schemaCard.curVal)
                                    font: Tokens.font.body.medium
                                    color: Colours.palette.m3onSurface
                                }

                                IconButton {
                                    icon: "add"
                                    type: IconButton.Tonal
                                    isRound: true
                                    onClicked: {
                                        const maxV = Number(schemaCard.modelData.max ?? 999);
                                        const stepV = Number(schemaCard.modelData.step ?? 1);
                                        PluginManager.setSetting(schemaCard.pid, schemaCard.skey, Math.min(maxV, Number(schemaCard.curVal) + stepV));
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
