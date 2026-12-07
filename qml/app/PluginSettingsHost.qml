pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nest.Core
import Nest.Components

Item {
    id: root

    property real topRightReserve: 0
    property var pluginData: ({})

    readonly property string pluginId: String(pluginData.id || "")
    readonly property string pluginName: String(pluginData.name || pluginId)
    readonly property string settingsPageUrl: String(pluginData.settingsPageUrl || "")
    readonly property var settingsSchema: pluginData.settingsSchema || []
    readonly property bool hasCustomPage: settingsPageUrl.length > 0

    property int _settingsTick: 0

    signal backRequested()

    Connections {
        target: PluginManager
        function onPluginSettingChanged(pid: string, key: string, value: var): void {
            if (pid === root.pluginId)
                root._settingsTick++;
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
                onClicked: root.backRequested()
            }

            StyledText {
                Layout.fillWidth: true
                text: root.pluginName
                font: Tokens.font.headline.small
                color: Colours.palette.m3onSurface
                elide: Text.ElideRight
            }

            IconButton {
                visible: !root.hasCustomPage && root.settingsSchema.length > 0
                implicitWidth: Tokens.dp(36)
                implicitHeight: Tokens.dp(36)
                padding: 0
                font: Tokens.font.icon.size(18 * Tokens.uiScale).build()
                icon: "restart_alt"
                type: IconButton.Text
                isRound: true
                onClicked: PluginManager.resetSettings(root.pluginId)
            }
        }

        // Custom QML settings page
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.hasCustomPage

            Loader {
                id: customLoader

                anchors.fill: parent
                active: root.visible && root.hasCustomPage
                asynchronous: false
                source: active ? root.settingsPageUrl : ""
                onStatusChanged: {
                    if (status === Loader.Error && root.pluginId.length > 0)
                        PluginManager.reportPluginError(root.pluginId, "Failed to load plugin settingsPage QML");
                }
                onLoaded: {
                    if (item) {
                        if ("pluginId" in item)
                            item.pluginId = root.pluginId;
                        if ("pluginData" in item)
                            item.pluginData = root.pluginData;
                    }
                }
            }

            ColumnLayout {
                anchors.centerIn: parent
                visible: customLoader.status === Loader.Error
                spacing: Tokens.spacing.small

                MaterialIcon {
                    Layout.alignment: Qt.AlignHCenter
                    text: "error_outline"
                    fontStyle: Tokens.font.icon.extraLarge
                    color: Colours.palette.m3error
                }

                StyledText {
                    Layout.alignment: Qt.AlignHCenter
                    text: Tr.empty + Tr.tr("plugins_load_error")
                    font: Tokens.font.body.medium
                    color: Colours.palette.m3error
                }
            }
        }

        // Declarative schema-based M3E settings
        VerticalFadeFlickable {
            id: schemaScroll

            visible: !root.hasCustomPage
            Layout.fillWidth: true
            Layout.fillHeight: true
            topMargin: Tokens.padding.extraSmall
            bottomMargin: Tokens.padding.extraLarge
            contentWidth: width
            contentHeight: schemaCol.implicitHeight

            SmoothWheelHandler {
                flickable: schemaScroll
                stepPx: 145
            }

            StyledScrollBar.vertical: StyledScrollBar {
                flickable: schemaScroll
            }

            ColumnLayout {
                id: schemaCol

                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(schemaScroll.width - Tokens.padding.large * 2, Tokens.dp(660))
                spacing: Tokens.spacing.extraSmall / 2

                Repeater {
                    id: schemaRep

                    model: root.settingsSchema

                    Item {
                        id: fieldWrap

                        required property var modelData
                        required property int index

                        readonly property string fieldKey: String(modelData.key || "")
                        readonly property string fieldType: String(modelData.type || "bool")
                        readonly property string fieldLabel: String(modelData.label || fieldKey)
                        readonly property string fieldSubtext: String(modelData.subtext || "")
                        readonly property bool isFirst: index === 0
                        readonly property bool isLast: index === schemaRep.count - 1
                        readonly property var currentValue: {
                            const _t = root._settingsTick;
                            return PluginManager.getSetting(root.pluginId, fieldKey, modelData.default);
                        }

                        Layout.fillWidth: true
                        implicitHeight: fieldLoader.item ? fieldLoader.item.implicitHeight : 0

                        Loader {
                            id: fieldLoader

                            anchors.left: parent.left
                            anchors.right: parent.right
                            sourceComponent: {
                                if (fieldWrap.fieldType === "select")
                                    return selectComp;
                                if (fieldWrap.fieldType === "int" || fieldWrap.fieldType === "stepper")
                                    return stepperComp;
                                if (fieldWrap.fieldType === "string")
                                    return stringComp;
                                return boolComp;
                            }
                        }

                        Component {
                            id: boolComp

                            ToggleRow {
                                first: fieldWrap.isFirst
                                last: fieldWrap.isLast
                                text: fieldWrap.fieldLabel
                                subtext: fieldWrap.fieldSubtext
                                checked: Boolean(fieldWrap.currentValue)
                                onToggled: PluginManager.setSetting(root.pluginId, fieldWrap.fieldKey, checked)
                            }
                        }

                        Component {
                            id: selectComp

                            SelectRow {
                                id: sRow

                                property var createdItems: []

                                first: fieldWrap.isFirst
                                last: fieldWrap.isLast
                                label: fieldWrap.fieldLabel
                                subtext: fieldWrap.fieldSubtext
                                onSelected: item => {
                                    if (item && item.value !== undefined)
                                        PluginManager.setSetting(root.pluginId, fieldWrap.fieldKey, item.value);
                                }

                                Component {
                                    id: optItemComp
                                    MenuItem {}
                                }

                                function rebuild(): void {
                                    const opts = fieldWrap.modelData.options || [];
                                    const built = [];
                                    const cur = String(fieldWrap.currentValue ?? "");
                                    let activeItem = null;
                                    for (let i = 0; i < opts.length; ++i) {
                                        const o = opts[i];
                                        const val = String(o.value ?? "");
                                        const isCur = (val === cur);
                                        const it = optItemComp.createObject(sRow, {
                                            value: val,
                                            text: String(o.label || val),
                                            activeIcon: String(o.icon || "tune"),
                                            icon: isCur ? "check" : ""
                                        });
                                        if (it) {
                                            built.push(it);
                                            if (isCur)
                                                activeItem = it;
                                        }
                                    }
                                    createdItems = built;
                                    menuItems = built;
                                    active = activeItem || (built.length > 0 ? built[0] : null);
                                }

                                Component.onCompleted: rebuild()

                                Connections {
                                    target: fieldWrap
                                    function onCurrentValueChanged(): void {
                                        const cur = String(fieldWrap.currentValue ?? "");
                                        const items = sRow.createdItems || [];
                                        let matched = null;
                                        for (let i = 0; i < items.length; ++i) {
                                            const isCur = (String(items[i].value) === cur);
                                            items[i].icon = isCur ? "check" : "";
                                            if (isCur)
                                                matched = items[i];
                                        }
                                        if (matched)
                                            sRow.active = matched;
                                    }
                                }
                            }
                        }

                        Component {
                            id: stepperComp

                            StepperRow {
                                first: fieldWrap.isFirst
                                last: fieldWrap.isLast
                                label: fieldWrap.fieldLabel
                                subtext: fieldWrap.fieldSubtext
                                from: Number(fieldWrap.modelData.min ?? 0)
                                to: Number(fieldWrap.modelData.max ?? 100)
                                stepSize: Number(fieldWrap.modelData.step ?? 1)
                                suffix: String(fieldWrap.modelData.suffix || "")
                                value: Math.round(Number(fieldWrap.currentValue ?? from))
                                showReset: false
                                onMoved: v => PluginManager.setSetting(root.pluginId, fieldWrap.fieldKey, Math.round(v))
                            }
                        }

                        Component {
                            id: stringComp

                            ConnectedRect {
                                first: fieldWrap.isFirst
                                last: fieldWrap.isLast
                                Layout.fillWidth: true
                                implicitHeight: strRow.implicitHeight + Tokens.padding.small * 2
                                color: Colours.layer(Colours.palette.m3surfaceContainerHigh, 1)

                                RowLayout {
                                    id: strRow

                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.margins: Tokens.padding.large
                                    spacing: Tokens.spacing.medium

                                    Column {
                                        Layout.fillWidth: true
                                        spacing: 0

                                        StyledText {
                                            anchors.left: parent.left
                                            anchors.right: parent.right
                                            text: fieldWrap.fieldLabel
                                            font: Tokens.font.body.small
                                            elide: Text.ElideRight
                                        }

                                        StyledText {
                                            visible: fieldWrap.fieldSubtext.length > 0
                                            anchors.left: parent.left
                                            anchors.right: parent.right
                                            text: fieldWrap.fieldSubtext
                                            color: Colours.palette.m3outline
                                            font: Tokens.font.label.small
                                            elide: Text.ElideRight
                                        }
                                    }

                                    StyledTextField {
                                        Layout.preferredWidth: Tokens.dp(170)
                                        text: String(fieldWrap.currentValue ?? "")
                                        placeholderText: String(fieldWrap.modelData.placeholder || "")
                                        font: Tokens.font.body.small
                                        onAccepted: PluginManager.setSetting(root.pluginId, fieldWrap.fieldKey, text)
                                        onEditingFinished: PluginManager.setSetting(root.pluginId, fieldWrap.fieldKey, text)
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
