pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nest.Core
import Nest.Components

Item {
    id: root

    required property MimeApps mimeApps

    property bool open: false
    property var targetPaths: []
    property var apps: []
    property string filterText: ""
    property int selectedIdx: -1

    readonly property var displayedApps: {
        const q = filterText.trim().toLowerCase();
        if (!q)
            return root.apps;
        return root.apps.filter(a => a.name.toLowerCase().includes(q)
            || (a.description || "").toLowerCase().includes(q)
            || a.id.toLowerCase().includes(q));
    }

    signal openBuiltinRequested(string filePath)
    signal openPluginViewerRequested(string viewerKey, string filePath)

    function openForPaths(paths: var): void {
        targetPaths = paths || [];
        filterField.text = "";
        filterText = "";
        setDefaultCheck.checked = false;
        apps = mimeApps.appsForPath(targetPaths.length > 0 ? targetPaths[0] : "");
        selectedIdx = apps.length > 0 ? 0 : -1;
        open = true;
    }

    function launchSelected(): void {
        if (selectedIdx < 0 || selectedIdx >= displayedApps.length)
            return;
        const appInfo = displayedApps[selectedIdx];
        const paths = targetPaths;
        const makeDefault = setDefaultCheck.checked;
        open = false;

        if (makeDefault && paths.length > 0) {
            const mime = mimeApps.mimeTypeForPath(paths[0]);
            if (appInfo.isBuiltin) {
                AppController.setMimeDefaultOverride(mime, "__nest_builtin__");
                mimeApps.setDefaultApp(paths[0], "dev.nest.FileManager.desktop");
            } else if (appInfo.isPluginViewer) {
                AppController.setMimeDefaultOverride(mime, appInfo.id);
                mimeApps.setDefaultApp(paths[0], "dev.nest.FileManager.desktop");
            } else {
                AppController.setMimeDefaultOverride(mime, appInfo.id);
                mimeApps.setDefaultApp(paths[0], appInfo.id);
            }
        }

        if (appInfo.isBuiltin) {
            if (paths.length > 0)
                root.openBuiltinRequested(paths[0]);
        } else if (appInfo.isPluginViewer) {
            if (paths.length > 0)
                root.openPluginViewerRequested(String(appInfo.pluginViewerKey || ""), paths[0]);
        } else {
            mimeApps.openWith(appInfo.id, paths);
        }
    }

    anchors.fill: parent
    z: 915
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
        anchors.centerIn: parent
        width: Math.min(parent.width - Tokens.padding.extraLarge * 2, 440)
        height: Math.min(parent.height - Tokens.padding.extraLarge * 2, 520)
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
                anchors.fill: parent
                anchors.margins: Tokens.padding.largeIncreased
                spacing: Tokens.spacing.medium

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    StyledText {
                        Layout.fillWidth: true
                        text: Tr.empty + Tr.tr("dlg_open_with")
                        font: Tokens.font.title.medium
                    }

                    StyledText {
                        Layout.fillWidth: true
                        text: root.targetPaths.length === 1
                            ? (Tr.empty + Tr.arg1("dlg_open_with_sub", root.targetPaths[0].split("/").pop()))
                            : (Tr.empty + Tr.arg1("dlg_open_with_many", Tr.pluralItems(root.targetPaths.length)))
                        font: Tokens.font.body.small
                        color: Colours.palette.m3onSurfaceVariant
                        elide: Text.ElideMiddle
                    }
                }

                SearchBar {
                    id: filterField

                    Layout.fillWidth: true
                    implicitHeight: 38
                    bg.color: Colours.layer(Colours.palette.m3surfaceContainer, 1)
                    placeholderText: Tr.empty + Tr.tr("dlg_open_with_filter")
                    font: Tokens.font.body.small
                    onTextChanged: {
                        root.filterText = text;
                        root.selectedIdx = root.displayedApps.length > 0 ? 0 : -1;
                    }
                }

                VerticalFadeListView {
                    id: appList

                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 2
                    model: root.displayedApps

                    SmoothWheelHandler {
                        flickable: appList
                        stepPx: 120
                    }

                    StyledScrollBar.vertical: StyledScrollBar {
                        flickable: appList
                    }

                    delegate: ConnectedRect {
                        id: appRow

                        required property var modelData
                        required property int index

                        readonly property bool isSelected: index === root.selectedIdx

                        first: index === 0
                        last: index === appList.count - 1
                        width: appList.width
                        implicitHeight: 54
                        color: isSelected
                            ? Colours.palette.m3secondaryContainer
                            : Colours.layer(Colours.palette.m3surfaceContainer, 1)

                        StateLayer {
                            topLeftRadius: parent.topLeftRadius
                            topRightRadius: parent.topRightRadius
                            bottomLeftRadius: parent.bottomLeftRadius
                            bottomRightRadius: parent.bottomRightRadius
                            onClicked: root.selectedIdx = appRow.index
                            onDoubleClicked: {
                                root.selectedIdx = appRow.index;
                                root.launchSelected();
                            }
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 11
                            anchors.rightMargin: 14
                            spacing: Tokens.spacing.medium

                            Image {
                                Layout.preferredWidth: 32
                                Layout.preferredHeight: 32
                                asynchronous: true
                                smooth: true
                                fillMode: Image.PreserveAspectFit
                                sourceSize.width: 48
                                sourceSize.height: 48
                                source: "image://nest-icon/" + encodeURIComponent(appRow.modelData.icon || "application-x-executable")
                                    + "?v=" + AppController.iconThemeRevision
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1

                                StyledText {
                                    Layout.fillWidth: true
                                    text: appRow.modelData.name
                                    font: Tokens.font.body.medium
                                    color: appRow.isSelected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface
                                    elide: Text.ElideRight
                                }

                                StyledText {
                                    Layout.fillWidth: true
                                    visible: (appRow.modelData.description || "").length > 0
                                    text: appRow.modelData.description || ""
                                    font: Tokens.font.label.small
                                    color: appRow.isSelected ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurfaceVariant
                                    elide: Text.ElideRight
                                }
                            }

                            StyledRect {
                                visible: Boolean(appRow.modelData.isDefault)
                                implicitWidth: defLbl.implicitWidth + Tokens.padding.medium * 1.5
                                implicitHeight: 24
                                radius: Tokens.rounding.full
                                color: appRow.isSelected ? Colours.palette.m3primary : Colours.palette.m3secondaryContainer

                                StyledText {
                                    id: defLbl
                                    anchors.centerIn: parent
                                    text: Tr.empty + Tr.tr("dlg_open_with_default")
                                    font: Tokens.font.label.small
                                    color: appRow.isSelected ? Colours.palette.m3onPrimary : Colours.palette.m3onSecondaryContainer
                                }
                            }
                        }
                    }

                    StyledText {
                        anchors.centerIn: parent
                        visible: appList.count === 0
                        text: Tr.empty + Tr.tr("dlg_open_with_empty")
                        font: Tokens.font.body.small
                        color: Colours.palette.m3outline
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: Tokens.spacing.extraSmall
                    spacing: Tokens.spacing.small

                    StyledCheckbox {
                        id: setDefaultCheck

                        Layout.alignment: Qt.AlignVCenter
                        Layout.maximumWidth: 200
                        text: Tr.empty + Tr.tr("dlg_open_with_default")
                    }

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
                        text: Tr.empty + Tr.tr("btn_launch")
                        type: TextButton.Filled
                        isRound: true
                        horizontalPadding: Tokens.padding.large
                        verticalPadding: Tokens.padding.small
                        disabled: root.selectedIdx < 0 || root.selectedIdx >= root.displayedApps.length
                        onClicked: root.launchSelected()
                    }
                }
            }
        }
    }
}
