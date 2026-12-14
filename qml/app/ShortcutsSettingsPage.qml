pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nest.Core
import Nest.Components

Item {
    id: root

    property real topRightReserve: 0
    property bool showBackButton: true
    property string recordingActionId: ""
    property var definitions: []

    signal backRequested()

    function reloadDefs(): void {
        definitions = AppController.shortcutDefinitions();
    }

    function formatKeyEvent(event: var): string {
        const k = event.key;
        if (k === Qt.Key_Control || k === Qt.Key_Shift || k === Qt.Key_Alt || k === Qt.Key_Meta || k === Qt.Key_AltGr)
            return "";
        const parts = [];
        if ((event.modifiers & Qt.ControlModifier) !== 0)
            parts.push("Ctrl");
        if ((event.modifiers & Qt.ShiftModifier) !== 0)
            parts.push("Shift");
        if ((event.modifiers & Qt.AltModifier) !== 0)
            parts.push("Alt");
        if ((event.modifiers & Qt.MetaModifier) !== 0)
            parts.push("Meta");

        let keyStr = "";
        switch (k) {
        case Qt.Key_Space: keyStr = "Space"; break;
        case Qt.Key_Return:
        case Qt.Key_Enter: keyStr = "Return"; break;
        case Qt.Key_Backspace: keyStr = "Backspace"; break;
        case Qt.Key_Delete: keyStr = "Delete"; break;
        case Qt.Key_Tab:
        case Qt.Key_Backtab: keyStr = "Tab"; break;
        case Qt.Key_Left: keyStr = "Left"; break;
        case Qt.Key_Right: keyStr = "Right"; break;
        case Qt.Key_Up: keyStr = "Up"; break;
        case Qt.Key_Down: keyStr = "Down"; break;
        case Qt.Key_Home: keyStr = "Home"; break;
        case Qt.Key_End: keyStr = "End"; break;
        case Qt.Key_PageUp: keyStr = "PgUp"; break;
        case Qt.Key_PageDown: keyStr = "PgDown"; break;
        default:
            if (k >= Qt.Key_F1 && k <= Qt.Key_F12) {
                keyStr = "F" + String(k - Qt.Key_F1 + 1);
            } else if (k >= Qt.Key_A && k <= Qt.Key_Z) {
                keyStr = String.fromCharCode(k);
            } else if (k >= Qt.Key_0 && k <= Qt.Key_9) {
                keyStr = String.fromCharCode(k);
            } else {
                const raw = String(event.text || "").trim();
                if (raw.length === 1)
                    keyStr = raw.toUpperCase();
            }
            break;
        }
        if (!keyStr)
            return "";
        parts.push(keyStr);
        return parts.join("+");
    }

    function defsForGroup(groupName: string): var {
        return (root.definitions || []).filter(it => it && String(it.group) === groupName);
    }

    Component.onCompleted: reloadDefs()

    Connections {
        target: AppController
        function onShortcutsChanged(): void {
            root.reloadDefs();
        }
    }

    // Key capture listener active while recordingActionId is set
    Item {
        id: keyCapture

        focus: root.recordingActionId.length > 0
        Keys.onPressed: event => {
            if (!root.recordingActionId)
                return;
            event.accepted = true;
            if (event.key === Qt.Key_Escape) {
                root.recordingActionId = "";
                return;
            }
            const seq = root.formatKeyEvent(event);
            if (!seq)
                return;
            const act = root.recordingActionId;
            root.recordingActionId = "";
            AppController.setShortcut(act, seq);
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
                visible: root.showBackButton
                implicitWidth: Tokens.dp(36)
                implicitHeight: Tokens.dp(36)
                padding: 0
                font: Tokens.font.icon.size(20 * Tokens.uiScale).build()
                icon: "arrow_back"
                type: IconButton.Text
                isRound: true
                onClicked: {
                    root.recordingActionId = "";
                    root.backRequested();
                }
            }

            StyledText {
                Layout.fillWidth: true
                text: Tr.empty + Tr.tr("settings_shortcuts")
                font: Tokens.font.headline.small
                color: Colours.palette.m3onSurface
                elide: Text.ElideRight
            }

            TextButton {
                type: TextButton.Text
                isRound: true
                horizontalPadding: Tokens.padding.medium
                verticalPadding: Tokens.dp(6)
                text: Tr.empty + Tr.tr("btn_reset_all")
                onClicked: {
                    root.recordingActionId = "";
                    AppController.resetAllShortcuts();
                }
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
                spacing: Tokens.spacing.medium

                Repeater {
                    model: [
                        { group: "nav", headerKey: "shortcuts_group_nav" },
                        { group: "files", headerKey: "shortcuts_group_files" },
                        { group: "media", headerKey: "shortcuts_group_media" }
                    ]

                    ColumnLayout {
                        id: grpCol

                        required property var modelData
                        readonly property var rows: root.defsForGroup(modelData.group)

                        Layout.fillWidth: true
                        spacing: Tokens.spacing.extraSmall / 2

                        SectionHeader {
                            Layout.bottomMargin: Tokens.spacing.extraSmall
                            text: Tr.empty + Tr.tr(grpCol.modelData.headerKey)
                        }

                        Repeater {
                            model: grpCol.rows

                            ConnectedRect {
                                id: scRow

                                required property int index
                                required property var modelData
                                readonly property bool recording: root.recordingActionId === String(modelData.id)
                                readonly property string seqText: String(modelData.currentSeq || "")

                                first: index === 0
                                last: index === grpCol.rows.length - 1
                                Layout.fillWidth: true
                                implicitHeight: rowLay.implicitHeight + Tokens.padding.small * 2
                                color: Colours.tPalette.m3surfaceContainer

                                RowLayout {
                                    id: rowLay

                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.margins: Tokens.padding.large
                                    spacing: Tokens.spacing.small

                                    StyledText {
                                        Layout.fillWidth: true
                                        text: Tr.empty + Tr.tr("shortcut_" + scRow.modelData.id)
                                        font: Tokens.font.body.small
                                        elide: Text.ElideRight
                                    }

                                    TextButton {
                                        type: scRow.recording ? TextButton.Filled : TextButton.Tonal
                                        isRound: true
                                        horizontalPadding: Tokens.padding.medium
                                        verticalPadding: Tokens.dp(5)
                                        font: Tokens.font.label.small
                                        text: scRow.recording
                                            ? (Tr.empty + Tr.tr("shortcut_press_keys"))
                                            : (scRow.seqText.length > 0 ? scRow.seqText : (Tr.empty + Tr.tr("shortcut_unbound")))
                                        onClicked: {
                                            if (scRow.recording) {
                                                root.recordingActionId = "";
                                            } else {
                                                root.recordingActionId = String(scRow.modelData.id);
                                                keyCapture.forceActiveFocus();
                                            }
                                        }
                                    }

                                    IconButton {
                                        visible: scRow.seqText.length > 0
                                        implicitWidth: Tokens.dp(28)
                                        implicitHeight: Tokens.dp(28)
                                        padding: 0
                                        icon: "close"
                                        type: IconButton.Text
                                        isRound: true
                                        font: Tokens.font.icon.small
                                        inactiveOnColour: Colours.palette.m3onSurfaceVariant
                                        onClicked: {
                                            root.recordingActionId = "";
                                            AppController.setShortcut(String(scRow.modelData.id), "");
                                        }
                                    }

                                    IconButton {
                                        visible: Boolean(scRow.modelData.isModified)
                                        implicitWidth: Tokens.dp(28)
                                        implicitHeight: Tokens.dp(28)
                                        padding: 0
                                        icon: "restart_alt"
                                        type: IconButton.Text
                                        isRound: true
                                        font: Tokens.font.icon.small
                                        inactiveOnColour: Colours.palette.m3primary
                                        onClicked: {
                                            root.recordingActionId = "";
                                            AppController.resetShortcut(String(scRow.modelData.id));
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
}
