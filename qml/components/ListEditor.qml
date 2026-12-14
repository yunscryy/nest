pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nest.Core

ListView {
    id: root

    property var values: []
    property bool first: false
    property bool last: true
    property bool showRemoveButton: true
    property bool draggingAny: false

    signal itemMoved(int from, int to)
    signal itemRemoved(int index)
    signal itemToggled(int index, bool checked)

    function dampOvershoot(overshoot: real, maxOvershoot: real): real {
        return overshoot / (1 + overshoot / maxOvershoot);
    }

    function syncModel(): void {
        if (draggingAny)
            return;
        const arr = root.values || [];
        let sameOrder = arr.length === itemsModel.count;
        if (sameOrder) {
            for (let i = 0; i < arr.length; ++i) {
                if (itemsModel.get(i).itemId !== String(arr[i].id || "")) {
                    sameOrder = false;
                    break;
                }
            }
        }
        if (sameOrder) {
            for (let i = 0; i < arr.length; ++i) {
                const entry = arr[i];
                const cur = itemsModel.get(i);
                const lbl = String(entry.label || entry.id || "");
                const ico = String(entry.icon || "");
                const ena = Boolean(entry.enabled);
                if (cur.itemLabel !== lbl)
                    itemsModel.setProperty(i, "itemLabel", lbl);
                if (cur.itemIcon !== ico)
                    itemsModel.setProperty(i, "itemIcon", ico);
                if (cur.itemEnabled !== ena)
                    itemsModel.setProperty(i, "itemEnabled", ena);
            }
            return;
        }

        // Incremental remove when a single entry was deleted
        if (arr.length === itemsModel.count - 1) {
            let removedIdx = -1;
            let j = 0;
            for (let i = 0; i < itemsModel.count; ++i) {
                if (j < arr.length && itemsModel.get(i).itemId === String(arr[j].id || "")) {
                    ++j;
                } else if (removedIdx < 0) {
                    removedIdx = i;
                } else {
                    removedIdx = -2;
                    break;
                }
            }
            if (removedIdx >= 0) {
                itemsModel.remove(removedIdx);
                return;
            }
        }

        // Incremental append when a single entry was added at the end
        if (arr.length === itemsModel.count + 1) {
            let prefixMatch = true;
            for (let i = 0; i < itemsModel.count; ++i) {
                if (itemsModel.get(i).itemId !== String(arr[i].id || "")) {
                    prefixMatch = false;
                    break;
                }
            }
            if (prefixMatch) {
                const e = arr[arr.length - 1];
                itemsModel.append({
                    itemId: String(e.id || ""),
                    itemLabel: String(e.label || e.id || ""),
                    itemIcon: String(e.icon || ""),
                    itemEnabled: Boolean(e.enabled)
                });
                return;
            }
        }

        itemsModel.clear();
        for (let i = 0; i < arr.length; ++i) {
            const e = arr[i];
            itemsModel.append({
                itemId: String(e.id || ""),
                itemLabel: String(e.label || e.id || ""),
                itemIcon: String(e.icon || ""),
                itemEnabled: Boolean(e.enabled)
            });
        }
    }

    onValuesChanged: syncModel()
    Component.onCompleted: syncModel()

    Layout.fillWidth: true
    implicitHeight: contentHeight

    spacing: Tokens.spacing.extraSmall / 2
    interactive: false

    ListModel {
        id: itemsModel
    }

    model: itemsModel

    add: Transition {
        Anim {
            properties: "opacity"
            type: Anim.DefaultEffects
            from: 0
            to: 1
        }
    }

    remove: Transition {
        Anim {
            properties: "opacity"
            type: Anim.DefaultEffects
            to: 0
        }
    }

    move: Transition {
        Anim {
            properties: "opacity"
            type: Anim.DefaultEffects
            to: 1
        }
        Anim {
            properties: "y"
        }
    }

    displaced: Transition {
        Anim {
            properties: "opacity"
            type: Anim.DefaultEffects
            to: 1
        }
        Anim {
            properties: "y"
        }
    }

    Behavior on implicitHeight {
        Anim {}
    }

    delegate: Item {
        id: item

        required property int index
        required property string itemId
        required property string itemLabel
        required property string itemIcon
        required property bool itemEnabled

        property bool held: false
        property point pressPos: Qt.point(0, 0)
        property int pressIndex: -1
        property real lastMoveY: 0

        property real topRadius: (root?.first && index === 0) ? Tokens.rounding.extraLarge : Tokens.rounding.extraSmall
        property real bottomRadius: (root?.last && index === root.count - 1) ? Tokens.rounding.extraLarge : Tokens.rounding.extraSmall
        property real radiusLerpProg: 0

        function lerpRadius(a: real, b: real): real {
            return a + (b - a) * radiusLerpProg;
        }

        width: root ? root.width : 0
        implicitHeight: row.implicitHeight + row.anchors.margins * 2
        z: held || returnAnim.running ? 10 : 0

        state: held ? "held" : ""

        states: State {
            name: "held"

            PropertyChanges {
                item.radiusLerpProg: 1
                placeholder.opacity: 0.1
                elevation.opacity: 1
                itemBg.color: Colours.palette.m3primaryContainer
                dragIcon.color: Colours.palette.m3onPrimaryContainer
                placeIcon.color: Colours.palette.m3onPrimaryContainer
                label.color: Colours.palette.m3onPrimaryContainer
            }
        }

        transitions: Transition {
            Anim {
                properties: "opacity,radiusLerpProg"
                type: Anim.SlowEffects
            }
            PropertyAction {
                properties: "color,inactiveOnColour"
            }
        }

        Behavior on topRadius {
            Anim {
                type: Anim.DefaultEffects
            }
        }

        Behavior on bottomRadius {
            Anim {
                type: Anim.DefaultEffects
            }
        }

        StyledRect {
            id: placeholder

            anchors.fill: parent
            color: Colours.palette.m3primary
            topLeftRadius: item.topRadius
            topRightRadius: item.topRadius
            bottomLeftRadius: item.bottomRadius
            bottomRightRadius: item.bottomRadius
            opacity: 0
        }

        MouseArea {
            id: mouse

            anchors.fill: parent
            preventStealing: true

            onPressed: e => {
                returnAnim.stop();
                item.pressPos = Qt.point(e.x, e.y);
                item.pressIndex = item.index;
                item.lastMoveY = item.y;
                item.held = true;
                root.draggingAny = true;

                itemContent.x = Qt.binding(() => {
                    if (!root)
                        return 0;
                    const maxOvershoot = Tokens.padding.extraExtraLarge;
                    const dx = mouse.mouseX - item.pressPos.x;
                    return root.dampOvershoot(Math.abs(dx), maxOvershoot) * Math.sign(dx);
                });
                itemContent.y = Qt.binding(() => {
                    if (!root)
                        return 0;
                    const maxOvershoot = Tokens.padding.extraLarge;
                    const yDiff = item.y - item.lastMoveY;
                    const dy = mouse.mouseY - item.pressPos.y - yDiff;
                    const absY = item.mapToItem(root.contentItem, 0, dy).y;
                    const maxY = Math.max(0, root.implicitHeight - item.implicitHeight);
                    if (absY < 0)
                        return dy - absY - root.dampOvershoot(-absY, maxOvershoot);
                    if (absY > maxY)
                        return dy - absY + maxY + root.dampOvershoot(absY - maxY, maxOvershoot);
                    return dy;
                });
            }

            onPositionChanged: e => {
                if (!item.held)
                    return;
                item.lastMoveY = item.y;
                const absY = item.mapToItem(root.contentItem, 0, e.y).y;
                const swap = root.itemAt(root.width * 0.5, absY);
                if (!swap || swap === item)
                    return;

                const idx = item.index;
                // qmllint disable missing-property
                const swapIdx = swap.index;
                // qmllint enable missing-property
                if (idx >= 0 && swapIdx >= 0 && idx !== swapIdx && swapIdx < itemsModel.count)
                    itemsModel.move(idx, swapIdx, 1);
            }

            onReleased: {
                itemContent.x = itemContent.x;
                itemContent.y = itemContent.y;
                returnAnim.start();
                item.held = false;
                root.draggingAny = false;

                const idx = item.index;
                if (item.pressIndex >= 0 && idx >= 0 && idx !== item.pressIndex)
                    root.itemMoved(item.pressIndex, idx);
            }

            onCanceled: {
                itemContent.x = itemContent.x;
                itemContent.y = itemContent.y;
                returnAnim.start();
                item.held = false;
                root.draggingAny = false;
                root.syncModel();
            }
        }

        Anim {
            id: returnAnim

            target: itemContent
            properties: "x,y"
            to: 0
        }

        Item {
            id: itemContent

            width: item.width
            height: item.implicitHeight

            Elevation {
                id: elevation

                anchors.fill: parent
                radius: itemBg.radius
                level: 3
                opacity: 0
            }

            StyledRect {
                id: itemBg

                anchors.fill: parent
                color: Colours.tPalette.m3surfaceContainer
                radius: item.lerpRadius(Tokens.rounding.extraSmall, Tokens.rounding.large)
                topLeftRadius: item.lerpRadius(item.topRadius, Tokens.rounding.large)
                topRightRadius: item.lerpRadius(item.topRadius, Tokens.rounding.large)
                bottomLeftRadius: item.lerpRadius(item.bottomRadius, Tokens.rounding.large)
                bottomRightRadius: item.lerpRadius(item.bottomRadius, Tokens.rounding.large)
            }

            MouseArea {
                id: stateLayer

                anchors.fill: parent
                acceptedButtons: Qt.NoButton
                hoverEnabled: true
                cursorShape: mouse.pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor

                StyledRect {
                    anchors.fill: parent
                    topLeftRadius: itemBg.topLeftRadius
                    topRightRadius: itemBg.topRightRadius
                    bottomLeftRadius: itemBg.bottomLeftRadius
                    bottomRightRadius: itemBg.bottomRightRadius
                    color: Colours.palette.m3onSurface
                    opacity: parent.containsMouse && !item.held ? 0.08 : 0

                    Behavior on opacity {
                        Anim {
                            type: Anim.DefaultEffects
                        }
                    }
                }
            }

            RowLayout {
                id: row

                anchors.fill: parent
                anchors.margins: Tokens.padding.medium
                anchors.leftMargin: Tokens.padding.largeIncreased
                anchors.rightMargin: Tokens.padding.large
                spacing: Tokens.spacing.medium

                MaterialIcon {
                    id: dragIcon

                    text: "drag_indicator"
                    color: Qt.alpha(Colours.palette.m3onSurfaceVariant, enabledSwitch.checked ? 1 : 0.5)
                    fontStyle: Tokens.font.icon.medium
                }

                MaterialIcon {
                    id: placeIcon

                    visible: item.itemIcon.length > 0
                    text: item.itemIcon
                    fill: 1
                    color: Qt.alpha(Colours.palette.m3primary, enabledSwitch.checked ? 1 : 0.5)
                    fontStyle: Tokens.font.icon.medium
                }

                StyledText {
                    id: label

                    Layout.fillWidth: true
                    text: item.itemLabel
                    font: Tokens.font.body.small
                    color: Qt.alpha(Colours.palette.m3onSurface, enabledSwitch.checked ? 1 : 0.5)
                    elide: Text.ElideRight
                }

                StyledSwitch {
                    id: enabledSwitch

                    checked: item.itemEnabled
                    onToggled: root.itemToggled(item.index, enabledSwitch.checked)
                }

                IconButton {
                    visible: root.showRemoveButton
                    type: IconButton.Text
                    isRound: true
                    icon: "delete"
                    inactiveOnColour: Colours.palette.m3error
                    font: Tokens.font.icon.medium
                    label.fill: 0
                    onClicked: root.itemRemoved(item.index)
                }
            }
        }
    }
}
