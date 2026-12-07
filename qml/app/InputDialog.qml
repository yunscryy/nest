import QtQuick
import QtQuick.Layouts
import Nest.Core
import Nest.Components

Item {
    id: root

    property bool open: false
    property string heading: ""
    property string subtitle: ""
    property string acceptLabel: Tr.tr("btn_create")
    property bool passwordMode: false
    property bool showPassword: false
    property var callback: null

    function openPrompt(titleText: string, subText: string, defaultVal: string, acceptText: string, cb: var): void {
        passwordMode = false;
        showPassword = false;
        heading = titleText;
        subtitle = subText;
        acceptLabel = acceptText || Tr.tr("btn_ok");
        callback = cb;
        field.text = defaultVal || "";
        open = true;
        Qt.callLater(() => {
            field.forceActiveFocus();
            const dot = field.text.lastIndexOf(".");
            if (dot > 0)
                field.select(0, dot);
            else
                field.selectAll();
        });
    }

    function openPasswordPrompt(titleText: string, subText: string, acceptText: string, cb: var): void {
        passwordMode = true;
        showPassword = false;
        heading = titleText;
        subtitle = subText;
        acceptLabel = acceptText || Tr.tr("btn_ok");
        callback = cb;
        field.text = "";
        open = true;
        Qt.callLater(() => field.forceActiveFocus());
    }

    function submit(): void {
        const val = passwordMode ? field.text : field.text.trim();
        if (val.length === 0)
            return;
        const cb = callback;
        open = false;
        if (cb)
            cb(val);
    }

    anchors.fill: parent
    z: 905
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
            onClicked: root.open = false
        }
    }

    Elevation {
        anchors.centerIn: parent
        width: Math.min(parent.width - Tokens.padding.extraLarge * 2, 420)
        height: col.implicitHeight + Tokens.padding.largeIncreased * 2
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
                id: col

                anchors.fill: parent
                anchors.margins: Tokens.padding.largeIncreased
                spacing: Tokens.spacing.medium

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    StyledText {
                        Layout.fillWidth: true
                        text: root.heading
                        font: Tokens.font.title.medium
                    }

                    StyledText {
                        Layout.fillWidth: true
                        visible: root.subtitle.length > 0
                        text: root.subtitle
                        font: Tokens.font.body.small
                        color: Colours.palette.m3onSurfaceVariant
                        wrapMode: Text.WordWrap
                    }
                }

                Item {
                    Layout.fillWidth: true
                    implicitHeight: 42

                    StyledTextField {
                        id: field

                        anchors.fill: parent
                        echoMode: (root.passwordMode && !root.showPassword) ? TextInput.Password : TextInput.Normal
                        rightPadding: horizontalPadding + (root.passwordMode ? Tokens.dp(34) : 0)
                        onAccepted: root.submit()
                        Keys.onEscapePressed: root.open = false
                    }

                    IconButton {
                        visible: root.passwordMode
                        anchors.right: parent.right
                        anchors.rightMargin: Tokens.padding.small
                        anchors.verticalCenter: parent.verticalCenter
                        implicitWidth: Tokens.dp(30)
                        implicitHeight: Tokens.dp(30)
                        padding: 0
                        icon: root.showPassword ? "visibility_off" : "visibility"
                        type: IconButton.Text
                        isRound: true
                        font: Tokens.font.icon.size(18 * Tokens.uiScale).build()
                        inactiveOnColour: Colours.palette.m3onSurfaceVariant
                        onClicked: root.showPassword = !root.showPassword
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: Tokens.spacing.extraSmall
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
                        onClicked: root.open = false
                    }

                    TextButton {
                        text: root.acceptLabel
                        type: TextButton.Filled
                        isRound: true
                        horizontalPadding: Tokens.padding.large
                        verticalPadding: Tokens.padding.small
                        disabled: field.text.trim().length === 0
                        onClicked: root.submit()
                    }
                }
            }
        }
    }
}
