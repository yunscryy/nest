import QtQuick
import QtQuick.Layouts
import Nest.Core
import Nest.Components

Item {
    id: root

    required property FileOpsManager fileOps

    property bool open: false
    property int jobId: -1
    property string srcPath: ""
    property string dstPath: ""
    property string srcMeta: ""
    property string dstMeta: ""
    property bool isDir: false
    property bool applyAll: false
    property var localCallback: null

    function openConflict(jid: int, sPath: string, dPath: string, sMeta: string, dMeta: string, dirFlag: bool): void {
        localCallback = null;
        jobId = jid;
        srcPath = sPath;
        dstPath = dPath;
        srcMeta = sMeta;
        dstMeta = dMeta;
        isDir = dirFlag;
        applyAll = false;
        open = true;
    }

    function openLocalConflict(dPath: string, dirFlag: bool, cb: var): void {
        jobId = -999;
        srcPath = "";
        dstPath = dPath;
        srcMeta = "";
        dstMeta = "";
        isDir = dirFlag;
        applyAll = false;
        localCallback = cb;
        open = true;
    }

    function resolve(action: string): void {
        open = false;
        if (localCallback) {
            const cb = localCallback;
            localCallback = null;
            cb(action);
        } else {
            fileOps.resolveConflict(jobId, action, applyAll);
        }
    }

    anchors.fill: parent
    z: 920
    visible: opacity > 0.01
    opacity: open ? 1 : 0

    Behavior on opacity {
        Anim {
            type: Anim.DefaultEffects
        }
    }

    Rectangle {
        anchors.fill: parent
        color: Qt.alpha(Colours.palette.m3scrim, 0.5)

        MouseArea {
            anchors.fill: parent
            onClicked: root.resolve("cancel")
        }
    }

    Elevation {
        anchors.centerIn: parent
        width: Math.min(parent.width - Tokens.padding.extraLarge * 2, 500)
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
                        text: root.isDir ? (Tr.empty + Tr.tr("dlg_conflict_folder")) : (Tr.empty + Tr.tr("dlg_conflict_file"))
                        font: Tokens.font.title.medium
                    }

                    StyledText {
                        Layout.fillWidth: true
                        text: Tr.empty + Tr.arg1("dlg_conflict_body", root.dstPath.split("/").pop())
                        font: Tokens.font.body.small
                        color: Colours.palette.m3onSurfaceVariant
                        elide: Text.ElideMiddle
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    InfoRow {
                        visible: root.localCallback === null
                        first: true
                        icon: "upload"
                        iconColour: Colours.palette.m3primary
                        color: Colours.layer(Colours.palette.m3surfaceContainer, 1)
                        label: Tr.empty + Tr.tr("dlg_conflict_source")
                        subtext: root.srcMeta
                        value: root.srcPath
                    }

                    InfoRow {
                        first: root.localCallback !== null
                        last: true
                        icon: "inventory_2"
                        color: Colours.layer(Colours.palette.m3surfaceContainer, 1)
                        label: Tr.empty + Tr.tr("dlg_conflict_dest")
                        subtext: root.dstMeta
                        value: root.dstPath
                    }
                }

                StyledRect {
                    visible: root.localCallback === null
                    Layout.fillWidth: true
                    implicitHeight: 40
                    radius: Tokens.rounding.large
                    color: "transparent"

                    StateLayer {
                        radius: parent.radius
                        onClicked: root.applyAll = !root.applyAll
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 9
                        anchors.rightMargin: Tokens.padding.small
                        spacing: Tokens.spacing.small

                        StyledCheckbox {
                            id: applyAllCheck
                            onClicked: root.applyAll = !root.applyAll

                            Binding {
                                target: applyAllCheck
                                property: "checked"
                                value: root.applyAll
                            }
                        }

                        StyledText {
                            Layout.fillWidth: true
                            text: Tr.empty + Tr.tr("dlg_conflict_apply_all")
                            font: Tokens.font.body.small
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: Tokens.spacing.extraSmall
                    spacing: Tokens.spacing.small

                    TextButton {
                        text: Tr.empty + Tr.tr("btn_cancel")
                        type: TextButton.Text
                        isRound: true
                        horizontalPadding: Tokens.padding.medium
                        verticalPadding: Tokens.padding.small
                        onClicked: root.resolve("cancel")
                    }

                    Item {
                        Layout.fillWidth: true
                    }

                    TextButton {
                        visible: root.localCallback === null
                        text: Tr.empty + Tr.tr("btn_skip")
                        type: TextButton.Tonal
                        isRound: true
                        horizontalPadding: Tokens.padding.large
                        verticalPadding: Tokens.padding.small
                        onClicked: root.resolve("skip")
                    }

                    TextButton {
                        text: Tr.empty + Tr.tr("btn_keep_both")
                        type: TextButton.Tonal
                        isRound: true
                        horizontalPadding: Tokens.padding.large
                        verticalPadding: Tokens.padding.small
                        onClicked: root.resolve("keepBoth")
                    }

                    TextButton {
                        text: Tr.empty + Tr.tr("btn_replace")
                        type: TextButton.Tonal
                        isRound: true
                        horizontalPadding: Tokens.padding.large
                        verticalPadding: Tokens.padding.small
                        inactiveColour: Qt.alpha(Colours.palette.m3error, Colours.light ? 0.12 : 0.16)
                        inactiveOnColour: Colours.palette.m3error
                        onClicked: root.resolve("overwrite")
                    }
                }
            }
        }
    }
}
