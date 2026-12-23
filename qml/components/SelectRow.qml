pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import Nest.Core

ConnectedRect {
    id: root

    property bool flat: false
    property alias label: label.text
    property string subtext
    property alias menuItems: splitButton.menuItems
    property alias active: splitButton.active
    property alias fallbackText: splitButton.fallbackText
    property alias fallbackIcon: splitButton.fallbackIcon
    property alias menuOnTop: splitButton.menuOnTop
    property alias maxMenuHeight: splitButton.maxMenuHeight
    property var infoItems: []

    signal selected(MenuItem item)

    readonly property real minTwoLineHeight: _titleMetrics.height + _subMetrics.height

    FontMetrics { id: _titleMetrics; font: Tokens.font.body.small }
    FontMetrics { id: _subMetrics; font: Tokens.font.label.small }

    Layout.fillWidth: true
    implicitHeight: Math.max(rowLayout.implicitHeight, minTwoLineHeight) + rowLayout.anchors.topMargin + rowLayout.anchors.bottomMargin
    color: flat ? "transparent" : Colours.ui.contentCardBg
    topLeftRadius: flat ? 0 : (first ? Tokens.rounding.extraLarge : Tokens.rounding.extraSmall)
    topRightRadius: flat ? 0 : (first ? Tokens.rounding.extraLarge : Tokens.rounding.extraSmall)
    bottomLeftRadius: flat ? 0 : (last ? Tokens.rounding.extraLarge : Tokens.rounding.extraSmall)
    bottomRightRadius: flat ? 0 : (last ? Tokens.rounding.extraLarge : Tokens.rounding.extraSmall)
    clip: false
    z: splitButton.expanded ? 5 : 0

    RowLayout {
        id: rowLayout

        anchors.fill: parent
        anchors.topMargin: root.flat ? Tokens.padding.extraSmall : Tokens.padding.medium
        anchors.bottomMargin: root.flat ? Tokens.padding.extraSmall : Tokens.padding.medium
        anchors.leftMargin: root.flat ? 0 : Tokens.padding.large
        anchors.rightMargin: root.flat ? 0 : Tokens.padding.large
        spacing: Tokens.spacing.medium

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0

            StyledText {
                id: label

                Layout.fillWidth: true
                font: Tokens.font.body.small
                elide: Text.ElideRight
            }

            StyledText {
                Layout.fillWidth: true
                visible: root.subtext.length > 0
                text: root.subtext
                color: Colours.palette.m3outline
                font: Tokens.font.label.small
                elide: Text.ElideRight
            }
        }

        RowLayout {
            spacing: Tokens.spacing.extraSmall

            IconButton {
                id: infoBtn

            visible: root.infoItems && root.infoItems.length > 0
            implicitWidth: Tokens.dp(32)
            implicitHeight: Tokens.dp(32)
            padding: 0
            font: Tokens.font.icon.size(18 * Tokens.uiScale).build()
            icon: "info"
            type: IconButton.Text
            isRound: true
            checked: infoPopover.expanded
            inactiveOnColour: Colours.palette.m3onSurfaceVariant
            onClicked: {
                if (infoPopover.expanded) {
                    infoPopover.expanded = false;
                } else {
                    infoPopover.openInfoPopover();
                }
            }

            MouseArea {
                id: infoPopover

                property bool expanded: false

                function openInfoPopover(): void {
                    const host = infoPopover.parent;
                    if (host) {
                        const pt = infoBtn.mapToItem(host, 0, 0);
                        const cardW = infoCard.implicitWidth > 0 ? infoCard.implicitWidth : Tokens.dp(340);
                        const cardH = infoCard.implicitHeight;
                        infoCard.x = Math.max(Tokens.padding.small, Math.min(pt.x + infoBtn.width - cardW, host.width - cardW - Tokens.padding.small));
                        const below = pt.y + infoBtn.height + Tokens.spacing.small;
                        const maxY = host.height - cardH - Tokens.padding.small;
                        if (below <= maxY)
                            infoCard.y = below;
                        else
                            infoCard.y = Math.max(Tokens.padding.small, pt.y - cardH - Tokens.spacing.small);
                    }
                    infoPopover.expanded = true;
                }

                parent: infoBtn.Window.window ? infoBtn.Window.window.contentItem : root
                anchors.fill: parent
                z: 960
                enabled: expanded
                visible: opacity > 0.01
                opacity: expanded ? 1 : 0
                acceptedButtons: Qt.AllButtons
                hoverEnabled: expanded
                onClicked: expanded = false

                Behavior on opacity {
                    Anim {
                        type: Anim.FastEffects
                    }
                }

                Elevation {
                    id: infoCard

                    radius: Tokens.rounding.large
                    level: 3
                    implicitWidth: Tokens.dp(340)
                    implicitHeight: infoCol.implicitHeight + Tokens.padding.medium * 2

                    transform: Scale {
                        yScale: infoPopover.expanded ? 1 : 0.88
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
                        color: Colours.ui.popoverBg
                        border.width: 1
                        border.color: Qt.alpha(Colours.palette.m3outlineVariant, 0.35)

                        ColumnLayout {
                            id: infoCol

                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: Tokens.padding.medium
                            spacing: Tokens.spacing.small

                            Repeater {
                                model: root.infoItems

                                ColumnLayout {
                                    id: infoEntry

                                    required property int index
                                    required property var modelData

                                    Layout.fillWidth: true
                                    spacing: Tokens.spacing.extraSmall / 2

                                    Rectangle {
                                        visible: infoEntry.index > 0
                                        Layout.fillWidth: true
                                        Layout.bottomMargin: Tokens.spacing.extraSmall
                                        implicitHeight: 1
                                        color: Qt.alpha(Colours.palette.m3outlineVariant, 0.25)
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: Tokens.spacing.small

                                        MaterialIcon {
                                            visible: Boolean(infoEntry.modelData && infoEntry.modelData.icon)
                                            text: String((infoEntry.modelData && infoEntry.modelData.icon) || "info")
                                            fontStyle: Tokens.font.icon.small
                                            color: (infoEntry.modelData && infoEntry.modelData.active)
                                                ? Colours.palette.m3primary
                                                : Colours.palette.m3onSurfaceVariant
                                        }

                                        StyledText {
                                            Layout.fillWidth: true
                                            text: String((infoEntry.modelData && infoEntry.modelData.title) || "")
                                            font: Tokens.font.label.large
                                            color: (infoEntry.modelData && infoEntry.modelData.active)
                                                ? Colours.palette.m3primary
                                                : Colours.palette.m3onSurface
                                            elide: Text.ElideRight
                                        }
                                    }

                                    StyledText {
                                        Layout.fillWidth: true
                                        wrapMode: Text.WordWrap
                                        text: String((infoEntry.modelData && infoEntry.modelData.desc) || "")
                                        font: Tokens.font.body.small
                                        color: Colours.palette.m3onSurfaceVariant
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

            SplitButton {
                id: splitButton

                type: SplitButton.Tonal
                stateLayer.onClicked: splitButton.expanded = !splitButton.expanded

                Connections {
                    target: splitButton.menu
                    function onItemSelected(item: MenuItem): void {
                        root.selected(item);
                    }
                }
            }
        }
    }
}
