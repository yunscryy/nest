import QtQuick
import QtQuick.Layouts
import Nest.Core
import Nest.Components

Item {
    id: root

    property bool open: false
    property string heading: ""
    property string body: ""
    property string acceptLabel: Tr.tr("btn_ok")
    property bool destructive: false
    property bool infoOnly: false
    property var callback: null

    function openConfirm(h: string, b: string, a: string, isDestructive: bool, cb: var): void {
        heading = h;
        body = b;
        acceptLabel = a || Tr.tr("btn_ok");
        destructive = isDestructive;
        infoOnly = false;
        callback = cb;
        open = true;
    }

    function openInfo(h: string, b: string): void {
        heading = h;
        body = b;
        acceptLabel = Tr.tr("btn_ok");
        destructive = false;
        infoOnly = true;
        callback = null;
        open = true;
    }

    anchors.fill: parent
    z: 900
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
        width: Math.min(parent.width - Tokens.padding.extraLarge * 2, 430)
        height: dlgCol.implicitHeight + Tokens.padding.largeIncreased * 2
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
                id: dlgCol

                anchors.fill: parent
                anchors.margins: Tokens.padding.largeIncreased
                spacing: Tokens.spacing.medium

                StyledText {
                    Layout.fillWidth: true
                    text: root.heading
                    font: Tokens.font.title.medium
                    wrapMode: Text.WordWrap
                }

                StyledText {
                    Layout.fillWidth: true
                    text: root.body
                    font: Tokens.font.body.small
                    color: Colours.palette.m3onSurfaceVariant
                    wrapMode: Text.WordWrap
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: Tokens.spacing.extraSmall
                    spacing: Tokens.spacing.small

                    Item {
                        Layout.fillWidth: true
                    }

                    TextButton {
                        visible: !root.infoOnly
                        text: Tr.empty + Tr.tr("btn_cancel")
                        type: TextButton.Text
                        isRound: true
                        horizontalPadding: Tokens.padding.large
                        verticalPadding: Tokens.padding.small
                        onClicked: root.open = false
                    }

                    TextButton {
                        text: root.acceptLabel
                        type: root.destructive ? TextButton.Tonal : TextButton.Filled
                        isRound: true
                        horizontalPadding: Tokens.padding.large
                        verticalPadding: Tokens.padding.small
                        inactiveColour: root.destructive
                            ? Qt.alpha(Colours.palette.m3error, Colours.light ? 0.12 : 0.16)
                            : Colours.palette.m3primary
                        inactiveOnColour: root.destructive ? Colours.palette.m3error : Colours.palette.m3onPrimary
                        onClicked: {
                            const cb = root.callback;
                            root.open = false;
                            if (cb)
                                cb();
                        }
                    }
                }
            }
        }
    }
}
