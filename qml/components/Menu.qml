pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import Nest.Core

MouseArea {
    id: root

    enum Side {
        Top,
        Bottom,
        Left,
        Right
    }

    required property Item attachTo
    property int attachSideX: Menu.Right
    property int attachSideY: Menu.Bottom
    property int thisSideX: Menu.Right
    property int thisSideY: Menu.Top
    property real marginX: 0
    property real marginY: Tokens.spacing.extraSmall

    property list<MenuItem> items
    property MenuItem active: items[0] ?? null
    property bool expanded: false
    property bool showActiveHighlight: true
    property real maxHeight: Tokens.dp(340)

    signal itemSelected(item: MenuItem)

    parent: root.attachTo && root.attachTo.Window.window ? root.attachTo.Window.window.contentItem : null
    anchors.fill: parent
    z: 950

    enabled: expanded
    visible: opacity > 0.01
    acceptedButtons: Qt.AllButtons
    hoverEnabled: expanded
    cursorShape: expanded ? Qt.ArrowCursor : undefined
    onClicked: expanded = false

    opacity: expanded ? 1 : 0
    layer.enabled: opacity < 1

    Behavior on opacity {
        Anim {
            type: Anim.DefaultEffects
        }
    }

    QtObject {
        id: watcher
        property int transform: 0
    }
    onExpandedChanged: {
        if (expanded)
            watcher.transform++;
        else
            menuFlick.contentY = 0;
    }

    Elevation {
        id: menu

        readonly property real attachTopY: {
            const _t = watcher.transform;
            const item = root.attachTo;
            if (!root.parent || !item)
                return Tokens.padding.small;
            return item.mapToItem(root.parent, 0, 0).y;
        }
        readonly property real attachBottomY: {
            const _t = watcher.transform;
            const item = root.attachTo;
            if (!root.parent || !item)
                return Tokens.padding.small;
            return item.mapToItem(root.parent, 0, item.height).y;
        }
        readonly property real spaceBelow: root.parent
            ? (root.parent.height - (attachBottomY + root.marginY) - Tokens.padding.large)
            : Tokens.dp(420)
        readonly property real spaceAbove: root.parent
            ? ((attachTopY - root.marginY) - Tokens.padding.large)
            : Tokens.dp(420)
        readonly property real neededHeight: root.maxHeight > 0
            ? Math.min(naturalHeight, root.maxHeight)
            : naturalHeight
        readonly property bool openUp: {
            if (root.thisSideY === Menu.Bottom)
                return !(spaceAbove < neededHeight && spaceBelow > spaceAbove);
            return spaceBelow < neededHeight && spaceAbove > spaceBelow;
        }
        readonly property real maxAllowedHeight: {
            if (!root.parent)
                return root.maxHeight > 0 ? Math.min(Tokens.dp(420), root.maxHeight) : Tokens.dp(420);
            const fullCap = Math.max(Tokens.dp(80), root.parent.height - Tokens.padding.large * 2);
            const avail = openUp ? spaceAbove : spaceBelow;
            const capped = root.maxHeight > 0 ? Math.min(fullCap, avail, root.maxHeight) : Math.min(fullCap, avail);
            return Math.max(Math.min(Tokens.dp(120), Math.max(Tokens.dp(60), avail)), capped);
        }
        readonly property real naturalWidth: Math.max(210, column.implicitWidth + menuFlick.anchors.margins * 2)
        readonly property real naturalHeight: column.implicitHeight + menuFlick.anchors.margins * 2

        x: {
            const _t = watcher.transform;
            const item = root.attachTo;
            if (!root.parent || !item)
                return 0;
            let off = root.attachSideX === Menu.Left ? 0 : item.width;
            if (root.thisSideX === Menu.Right)
                off -= width;
            const raw = item.mapToItem(root.parent, off, 0).x + root.marginX;
            return Math.max(Tokens.padding.small, Math.min(raw, root.parent.width - width - Tokens.padding.small));
        }
        y: {
            if (!root.parent || !root.attachTo)
                return 0;
            const maxY = Math.max(Tokens.padding.small, root.parent.height - implicitHeight - Tokens.padding.large);
            const rawY = openUp
                ? (attachTopY - root.marginY - implicitHeight)
                : (attachBottomY + root.marginY);
            return Math.max(Tokens.padding.small, Math.min(rawY, maxY));
        }

        radius: Tokens.rounding.large
        level: 2

        implicitWidth: naturalWidth + (naturalHeight > maxAllowedHeight ? Tokens.dp(6) : 0)
        implicitHeight: Math.min(naturalHeight, maxAllowedHeight)

        transform: Scale {
            yScale: root.expanded ? 1 : 0.1
            origin.y: menu.openUp ? menu.height : 0

            Behavior on yScale {
                Anim {}
            }
        }

        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.AllButtons
            onWheel: e => {
                if (menuFlick.contentHeight <= menuFlick.height)
                    e.accepted = true;
            }
        }

        StyledRect {
            anchors.fill: parent
            radius: parent.radius
            color: Colours.ui.popoverBg

            Flickable {
                id: menuFlick

                anchors.fill: parent
                anchors.margins: Tokens.padding.extraSmall
                clip: true
                contentWidth: width
                contentHeight: column.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                interactive: contentHeight > height

                SmoothWheelHandler {
                    flickable: menuFlick
                    stepPx: 110
                }

                StyledScrollBar.vertical: StyledScrollBar {
                    flickable: menuFlick
                }

                ColumnLayout {
                    id: column

                    width: menuFlick.width
                    spacing: 0

                    Repeater {
                    id: repeater

                    model: root.items

                    Item {
                        id: entryHost

                        required property int index
                        required property MenuItem modelData
                        readonly property bool isSep: Boolean(modelData?.separator)

                        Layout.fillWidth: true
                        implicitWidth: isSep ? 160 : itemCard.implicitWidth
                        implicitHeight: isSep ? 9 : itemCard.implicitHeight

                        StyledRect {
                            visible: entryHost.isSep
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: Tokens.padding.medium
                            anchors.rightMargin: Tokens.padding.medium
                            height: 1
                            color: Colours.palette.m3outlineVariant
                        }

                        StyledRect {
                            id: itemCard

                            visible: !entryHost.isSep
                            anchors.fill: parent
                            readonly property bool active: root.showActiveHighlight && (entryHost.modelData === root?.active)

                            implicitWidth: menuOptionRow.implicitWidth + Tokens.padding.medium * 2
                            implicitHeight: menuOptionRow.implicitHeight + Tokens.padding.medium * 2

                            radius: active ? Tokens.rounding.medium : Tokens.rounding.extraSmall
                            topLeftRadius: entryHost.index === 0 ? Tokens.rounding.medium : radius
                            topRightRadius: entryHost.index === 0 ? Tokens.rounding.medium : radius
                            bottomLeftRadius: entryHost.index === repeater.count - 1 ? Tokens.rounding.medium : radius
                            bottomRightRadius: entryHost.index === repeater.count - 1 ? Tokens.rounding.medium : radius

                            color: Qt.alpha(Colours.palette.m3tertiaryContainer, active ? 1 : 0)
                            opacity: entryHost.modelData?.disabled ? 0.45 : 1

                            Behavior on radius {
                                Anim {}
                            }

                            StateLayer {
                                topLeftRadius: parent.topLeftRadius
                                topRightRadius: parent.topRightRadius
                                bottomLeftRadius: parent.bottomLeftRadius
                                bottomRightRadius: parent.bottomRightRadius

                                color: itemCard.active ? Colours.palette.m3onTertiaryContainer : Colours.palette.m3onSurface
                                disabled: !root.expanded || Boolean(entryHost.modelData?.disabled)
                                onClicked: {
                                    const picked = entryHost.modelData;
                                    if (picked && !picked.checkable)
                                        root.active = picked;
                                    root.itemSelected(picked);
                                    if (picked)
                                        picked.clicked();
                                    root.expanded = false;
                                }
                            }

                            RowLayout {
                                id: menuOptionRow

                                anchors.fill: parent
                                anchors.margins: Tokens.padding.medium
                                spacing: Tokens.spacing.small

                                MaterialIcon {
                                    Layout.alignment: Qt.AlignVCenter
                                    visible: text.length > 0
                                    text: entryHost.modelData?.icon ?? ""
                                    color: itemCard.active ? Colours.palette.m3onTertiaryContainer : Colours.palette.m3onSurfaceVariant
                                }

                                StyledText {
                                    Layout.alignment: Qt.AlignVCenter
                                    Layout.fillWidth: true
                                    text: entryHost.modelData?.text ?? ""
                                    color: itemCard.active ? Colours.palette.m3onTertiaryContainer : Colours.palette.m3onSurface
                                }

                                Loader {
                                    asynchronous: true
                                    Layout.alignment: Qt.AlignVCenter
                                    active: !entryHost.isSep && (String(entryHost.modelData?.trailingIcon ?? "").length > 0 || (entryHost.modelData?.checkable && entryHost.modelData?.checked))
                                    visible: active

                                    sourceComponent: MaterialIcon {
                                        text: entryHost.modelData?.checkable ? "check" : (entryHost.modelData?.trailingIcon ?? "")
                                        color: itemCard.active ? Colours.palette.m3onTertiaryContainer : Colours.palette.m3primary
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
