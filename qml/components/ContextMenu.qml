pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nest.Core

MouseArea {
    id: root

    property bool expanded: false
    property real menuX: 0
    property real menuY: 0
    property var menuItems: []
    property int openSubIndex: -1
    property real openSubAnchorY: 0
    property var subMenuItems: (openSubIndex >= 0 && menuItems && openSubIndex < menuItems.length && menuItems[openSubIndex].children)
        ? menuItems[openSubIndex].children : []

    function open(x: real, y: real, items: var): void {
        openSubIndex = -1;
        menuX = x;
        menuY = y;
        menuItems = items;
        expanded = true;
    }

    function openWithSubmenu(x: real, y: real, items: var, subIndex: int): void {
        menuX = x;
        menuY = y;
        menuItems = items;
        expanded = true;
        Qt.callLater(() => {
            if (subIndex >= 0 && subIndex < repeater.count) {
                const entry = repeater.itemAt(subIndex);
                if (entry) {
                    const pt = entry.mapToItem(menu, 0, 0);
                    openSubAnchorY = menu.y + pt.y;
                }
                openSubIndex = subIndex;
            }
        });
    }

    function close(): void {
        openSubIndex = -1;
        expanded = false;
    }

    anchors.fill: parent
    z: 850
    visible: opacity > 0.01
    enabled: expanded
    hoverEnabled: expanded
    acceptedButtons: Qt.AllButtons
    cursorShape: expanded ? Qt.ArrowCursor : undefined
    onPressed: close()

    opacity: expanded ? 1 : 0
    layer.enabled: opacity < 1

    Behavior on opacity {
        Anim {
            type: Anim.DefaultEffects
        }
    }

    Elevation {
        id: menu

        readonly property bool flipY: root.parent ? (root.menuY + height > root.parent.height - Tokens.padding.small) : false

        x: root.parent ? Math.max(Tokens.padding.small, Math.min(root.menuX, root.parent.width - width - Tokens.padding.small)) : 0
        y: root.parent ? Math.max(Tokens.padding.small, Math.min(flipY ? (root.menuY - height) : root.menuY, root.parent.height - height - Tokens.padding.small)) : 0

        radius: Tokens.rounding.large
        level: 2

        implicitWidth: Math.max(220, Math.min(300, column.implicitWidth + column.anchors.margins * 2))
        implicitHeight: column.implicitHeight + column.anchors.margins * 2

        transform: Scale {
            yScale: root.expanded ? 1 : 0.1
            origin.y: menu.flipY ? menu.height : 0

            Behavior on yScale {
                Anim {}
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

            ColumnLayout {
                id: column

                anchors.fill: parent
                anchors.margins: Tokens.padding.extraSmall
                spacing: 0

                Repeater {
                    id: repeater

                    model: root.menuItems

                    StyledRect {
                        id: menuEntry

                        required property var modelData
                        required property int index

                        readonly property bool isSep: modelData.separator === true
                        readonly property bool isDisabled: modelData.disabled === true
                        readonly property bool isDestructive: modelData.destructive === true
                        readonly property bool hasChildren: Boolean(modelData.children && modelData.children.length > 0)
                        readonly property bool isChecked: modelData.checked === true

                        Layout.fillWidth: true
                        implicitWidth: isSep ? 0 : optionRow.implicitWidth + Tokens.padding.medium * 2
                        implicitHeight: isSep
                            ? sepLine.height + Tokens.padding.extraSmall * 2
                            : optionRow.implicitHeight + Tokens.padding.small * 2

                        color: (hasChildren && root.openSubIndex === index)
                            ? Qt.alpha(Colours.palette.m3secondaryContainer, 0.72)
                            : (isChecked ? Qt.alpha(Colours.palette.m3secondaryContainer, 0.45) : "transparent")
                        radius: Tokens.rounding.extraSmall
                        topLeftRadius: index === 0 ? Tokens.rounding.medium : radius
                        topRightRadius: index === 0 ? Tokens.rounding.medium : radius
                        bottomLeftRadius: index === repeater.count - 1 ? Tokens.rounding.medium : radius
                        bottomRightRadius: index === repeater.count - 1 ? Tokens.rounding.medium : radius

                        Rectangle {
                            id: sepLine
                            visible: menuEntry.isSep
                            width: parent.width - Tokens.padding.medium * 2
                            height: 1
                            anchors.centerIn: parent
                            color: Colours.palette.m3outlineVariant
                            opacity: 0.55
                        }

                        HoverHandler {
                            enabled: root.expanded && !menuEntry.isSep
                            onHoveredChanged: {
                                if (!hovered)
                                    return;
                                if (menuEntry.hasChildren) {
                                    const pt = menuEntry.mapToItem(root, 0, 0);
                                    root.openSubAnchorY = pt.y;
                                    root.openSubIndex = menuEntry.index;
                                } else {
                                    root.openSubIndex = -1;
                                }
                            }
                        }

                        StateLayer {
                            visible: !menuEntry.isSep
                            disabled: !root.expanded || menuEntry.isSep || menuEntry.isDisabled
                            topLeftRadius: menuEntry.topLeftRadius
                            topRightRadius: menuEntry.topRightRadius
                            bottomLeftRadius: menuEntry.bottomLeftRadius
                            bottomRightRadius: menuEntry.bottomRightRadius
                            color: menuEntry.isDestructive ? Colours.palette.m3error : Colours.palette.m3onSurface
                            onClicked: {
                                if (menuEntry.hasChildren) {
                                    if (typeof menuEntry.modelData.action === "function") {
                                        root.close();
                                        menuEntry.modelData.action();
                                        return;
                                    }
                                    const pt = menuEntry.mapToItem(root, 0, 0);
                                    root.openSubAnchorY = pt.y;
                                    root.openSubIndex = (root.openSubIndex === menuEntry.index) ? -1 : menuEntry.index;
                                    return;
                                }
                                root.close();
                                if (menuEntry.modelData.action)
                                    menuEntry.modelData.action();
                            }
                        }

                        RowLayout {
                            id: optionRow
                            visible: !menuEntry.isSep
                            anchors.fill: parent
                            anchors.leftMargin: Tokens.padding.medium
                            anchors.rightMargin: Tokens.padding.medium
                            anchors.topMargin: Tokens.padding.small
                            anchors.bottomMargin: Tokens.padding.small
                            spacing: Tokens.spacing.small
                            opacity: menuEntry.isDisabled ? 0.38 : 1

                            Image {
                                Layout.alignment: Qt.AlignVCenter
                                visible: Boolean(menuEntry.modelData?.iconSource && String(menuEntry.modelData.iconSource).length > 0)
                                Layout.preferredWidth: Tokens.dp(18)
                                Layout.preferredHeight: Tokens.dp(18)
                                sourceSize.width: Tokens.dp(24)
                                sourceSize.height: Tokens.dp(24)
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                                asynchronous: true
                                source: String(menuEntry.modelData?.iconSource ?? "")
                            }

                            MaterialIcon {
                                Layout.alignment: Qt.AlignVCenter
                                visible: !(menuEntry.modelData?.iconSource && String(menuEntry.modelData.iconSource).length > 0) && text.length > 0
                                text: menuEntry.modelData?.icon ?? ""
                                fill: menuEntry.modelData?.fill ?? 0
                                color: menuEntry.isDestructive
                                    ? Colours.palette.m3error
                                    : (menuEntry.isChecked ? Colours.palette.m3primary : Colours.palette.m3onSurfaceVariant)
                            }

                            StyledText {
                                Layout.alignment: Qt.AlignVCenter
                                Layout.fillWidth: true
                                text: menuEntry.modelData?.text ?? ""
                                color: menuEntry.isDestructive
                                    ? Colours.palette.m3error
                                    : (menuEntry.isChecked ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface)
                                elide: Text.ElideRight
                            }

                            MaterialIcon {
                                Layout.alignment: Qt.AlignVCenter
                                visible: menuEntry.isChecked && !menuEntry.hasChildren
                                text: "check"
                                fontStyle: Tokens.font.icon.small
                                color: Colours.palette.m3primary
                            }

                            StyledText {
                                Layout.alignment: Qt.AlignVCenter
                                visible: text.length > 0 && !menuEntry.hasChildren
                                text: menuEntry.modelData?.shortcut ?? ""
                                color: Colours.palette.m3outline
                                font: Tokens.font.label.small
                            }

                            MaterialIcon {
                                Layout.alignment: Qt.AlignVCenter
                                visible: menuEntry.hasChildren
                                text: "chevron_right"
                                fontStyle: Tokens.font.icon.small
                                color: Colours.palette.m3onSurfaceVariant
                            }
                        }
                    }
                }
            }
        }
    }

    // Floating Submenu Card
    Elevation {
        id: subMenu

        readonly property bool showSub: root.expanded && root.openSubIndex >= 0 && root.subMenuItems.length > 0
        readonly property real rightX: menu.x + menu.width + Tokens.padding.extraSmall
        readonly property real leftX: menu.x - width - Tokens.padding.extraSmall
        readonly property bool fitsRight: !root.parent || (rightX + width <= root.parent.width - Tokens.padding.small)

        visible: opacity > 0.01
        opacity: showSub ? 1 : 0
        x: fitsRight ? rightX : Math.max(Tokens.padding.small, leftX)
        y: root.parent
            ? Math.max(Tokens.padding.small, Math.min(root.openSubAnchorY - Tokens.padding.extraSmall, root.parent.height - height - Tokens.padding.small))
            : 0
        radius: Tokens.rounding.large
        level: 3

        implicitWidth: Math.max(210, Math.min(280, subColumn.implicitWidth + subColumn.anchors.margins * 2))
        implicitHeight: subColumn.implicitHeight + subColumn.anchors.margins * 2

        Behavior on opacity {
            Anim {
                type: Anim.FastEffects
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
            color: Colours.palette.m3surfaceContainer

            ColumnLayout {
                id: subColumn

                anchors.fill: parent
                anchors.margins: Tokens.padding.extraSmall
                spacing: 0

                Repeater {
                    id: subRepeater

                    model: root.subMenuItems

                    StyledRect {
                        id: subEntry

                        required property var modelData
                        required property int index

                        readonly property bool isSep: modelData.separator === true
                        readonly property bool isDisabled: modelData.disabled === true
                        readonly property bool isDestructive: modelData.destructive === true
                        readonly property bool isChecked: modelData.checked === true

                        Layout.fillWidth: true
                        implicitWidth: isSep ? 0 : subRow.implicitWidth + Tokens.padding.medium * 2
                        implicitHeight: isSep
                            ? subSepLine.height + Tokens.padding.extraSmall * 2
                            : subRow.implicitHeight + Tokens.padding.small * 2

                        color: isChecked ? Qt.alpha(Colours.palette.m3secondaryContainer, 0.65) : "transparent"
                        radius: Tokens.rounding.extraSmall
                        topLeftRadius: index === 0 ? Tokens.rounding.medium : radius
                        topRightRadius: index === 0 ? Tokens.rounding.medium : radius
                        bottomLeftRadius: index === subRepeater.count - 1 ? Tokens.rounding.medium : radius
                        bottomRightRadius: index === subRepeater.count - 1 ? Tokens.rounding.medium : radius

                        Rectangle {
                            id: subSepLine
                            visible: subEntry.isSep
                            width: parent.width - Tokens.padding.medium * 2
                            height: 1
                            anchors.centerIn: parent
                            color: Colours.palette.m3outlineVariant
                            opacity: 0.55
                        }

                        StateLayer {
                            visible: !subEntry.isSep
                            disabled: !subMenu.showSub || subEntry.isSep || subEntry.isDisabled
                            topLeftRadius: subEntry.topLeftRadius
                            topRightRadius: subEntry.topRightRadius
                            bottomLeftRadius: subEntry.bottomLeftRadius
                            bottomRightRadius: subEntry.bottomRightRadius
                            color: subEntry.isDestructive ? Colours.palette.m3error : Colours.palette.m3onSurface
                            onClicked: {
                                root.close();
                                if (subEntry.modelData.action)
                                    subEntry.modelData.action();
                            }
                        }

                        RowLayout {
                            id: subRow
                            visible: !subEntry.isSep
                            anchors.fill: parent
                            anchors.leftMargin: Tokens.padding.medium
                            anchors.rightMargin: Tokens.padding.medium
                            anchors.topMargin: Tokens.padding.small
                            anchors.bottomMargin: Tokens.padding.small
                            spacing: Tokens.spacing.small
                            opacity: subEntry.isDisabled ? 0.38 : 1

                            Image {
                                Layout.alignment: Qt.AlignVCenter
                                visible: Boolean(subEntry.modelData?.iconSource && String(subEntry.modelData.iconSource).length > 0)
                                Layout.preferredWidth: Tokens.dp(18)
                                Layout.preferredHeight: Tokens.dp(18)
                                sourceSize.width: Tokens.dp(24)
                                sourceSize.height: Tokens.dp(24)
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                                asynchronous: true
                                source: String(subEntry.modelData?.iconSource ?? "")
                            }

                            MaterialIcon {
                                Layout.alignment: Qt.AlignVCenter
                                visible: !(subEntry.modelData?.iconSource && String(subEntry.modelData.iconSource).length > 0) && text.length > 0
                                text: subEntry.modelData?.icon ?? ""
                                fill: subEntry.modelData?.fill ?? 0
                                color: subEntry.isDestructive
                                    ? Colours.palette.m3error
                                    : (subEntry.isChecked ? Colours.palette.m3primary : Colours.palette.m3onSurfaceVariant)
                            }

                            StyledText {
                                Layout.alignment: Qt.AlignVCenter
                                Layout.fillWidth: true
                                text: subEntry.modelData?.text ?? ""
                                color: subEntry.isDestructive
                                    ? Colours.palette.m3error
                                    : (subEntry.isChecked ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface)
                                elide: Text.ElideRight
                            }

                            MaterialIcon {
                                Layout.alignment: Qt.AlignVCenter
                                visible: subEntry.isChecked
                                text: "check"
                                fontStyle: Tokens.font.icon.small
                                color: Colours.palette.m3primary
                            }

                            StyledText {
                                Layout.alignment: Qt.AlignVCenter
                                visible: text.length > 0
                                text: subEntry.modelData?.shortcut ?? ""
                                color: Colours.palette.m3outline
                                font: Tokens.font.label.small
                            }
                        }
                    }
                }
            }
        }
    }
}
