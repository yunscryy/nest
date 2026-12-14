pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nest.Core
import Nest.Components

Item {
    id: root

    property bool open: false
    property bool detailsExpanded: false
    property bool permissionsExpanded: false
    property bool hashesExpanded: false

    PropertiesHelper {
        id: props
    }

    function openForPaths(paths: var): void {
        detailsExpanded = false;
        permissionsExpanded = false;
        hashesExpanded = false;
        verifyHashField.text = "";
        props.inspect(paths);
        open = true;
    }

    function close(): void {
        props.cancel();
        open = false;
    }

    anchors.fill: parent
    z: 910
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
            onClicked: root.close()
        }
    }

    Elevation {
        id: cardRoot

        readonly property real maxH: Math.max(Tokens.dp(280), root.height - Tokens.padding.extraLarge * 2)
        readonly property real naturalH: headerRow.implicitHeight + scrollBody.contentHeight + footerRow.implicitHeight
            + scrollBody.topMargin + scrollBody.bottomMargin + Tokens.padding.largeIncreased * 2 + Tokens.spacing.medium * 2 + Tokens.dp(28)
        readonly property real uniformBitW: Math.max(Tokens.dp(60),
            Math.ceil(Math.max(tmRead.advanceWidth, tmWrite.advanceWidth, tmExec.advanceWidth)) + Tokens.padding.large)

        TextMetrics { id: tmRead; font: Tokens.font.label.small; text: Tr.empty + Tr.tr("dlg_props_perm_read") }
        TextMetrics { id: tmWrite; font: Tokens.font.label.small; text: Tr.empty + Tr.tr("dlg_props_perm_write") }
        TextMetrics { id: tmExec; font: Tokens.font.label.small; text: Tr.empty + Tr.tr("dlg_props_perm_exec") }

        anchors.centerIn: parent
        width: Math.min(parent.width - Tokens.padding.extraLarge * 2, Tokens.dp(500))
        height: Math.min(maxH, naturalH)

        Behavior on height {
            Anim {
                type: Anim.FastSpatial
            }
        }
        radius: Tokens.rounding.extraLarge
        level: 4
        scale: root.open ? 1 : 0.94

        Behavior on scale {
            Anim {
                type: Anim.FastSpatial
            }
        }

        function metaIcon(k: string): string {
            if (k === "meta_dimensions") return "aspect_ratio";
            if (k === "meta_camera") return "photo_camera";
            if (k === "meta_taken") return "event";
            if (k === "meta_exposure" || k === "meta_iso" || k === "meta_focal") return "tune";
            if (k === "meta_duration" || k === "meta_fps") return "timer";
            if (k === "meta_video_codec" || k === "meta_audio_codec" || k === "meta_bitrate" || k === "meta_sample_rate" || k === "meta_channels") return "graphic_eq";
            if (k === "meta_artist") return "person";
            if (k === "meta_album") return "album";
            if (k === "meta_title" || k === "meta_genre" || k === "meta_year") return "music_note";
            if (k.startsWith("meta_archive_") || k === "meta_uncompressed_size") return "folder_zip";
            if (k === "meta_pages" || k.startsWith("meta_pdf_")) return "picture_as_pdf";
            if (k.startsWith("meta_elf_")) return "memory";
            if (k.startsWith("meta_desktop_")) return "apps";
            return "description";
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

                RowLayout {
                    id: headerRow

                    Layout.fillWidth: true
                    spacing: Tokens.spacing.medium

                    Image {
                        Layout.preferredWidth: 44
                        Layout.preferredHeight: 44
                        asynchronous: true
                        smooth: true
                        fillMode: Image.PreserveAspectFit
                        sourceSize.width: 64
                        sourceSize.height: 64
                        source: "image://nest-icon/" + encodeURIComponent(props.iconName)
                            + "?v=" + AppController.iconThemeRevision
                            + (AppController.isNestIconThemeActive
                                ? "&a=" + encodeURIComponent(Colours.palette.m3primary.toString())
                                : "")
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1

                        StyledText {
                            Layout.fillWidth: true
                            text: props.title
                            font: Tokens.font.title.medium
                            elide: Text.ElideMiddle
                        }

                        StyledText {
                            Layout.fillWidth: true
                            text: props.typeLabel
                            font: Tokens.font.body.small
                            color: Colours.palette.m3onSurfaceVariant
                            elide: Text.ElideRight
                        }
                    }
                }

                VerticalFadeFlickable {
                    id: scrollBody

                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentHeight: bodyCol.implicitHeight
                    topMargin: Tokens.dp(4)
                    bottomMargin: Tokens.dp(12)

                    SmoothWheelHandler {
                        flickable: scrollBody
                        stepPx: 110
                    }

                    StyledScrollBar.vertical: StyledScrollBar {
                        flickable: scrollBody
                    }

                    ColumnLayout {
                        id: bodyCol

                        anchors.left: parent.left
                        anchors.right: parent.right
                        spacing: Tokens.spacing.small

                        // Section 1: Сведения (always visible)
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            InfoRow {
                                    first: true
                                    icon: "folder"
                                    color: Colours.layer(Colours.palette.m3surfaceContainer, 1)
                                    label: Tr.empty + Tr.tr("dlg_props_location")
                                    value: props.location
                                }

                                InfoRow {
                                    icon: "storage"
                                    color: Colours.layer(Colours.palette.m3surfaceContainer, 1)
                                    label: Tr.empty + Tr.tr("dlg_props_size")
                                    value: props.sizeLabel
                                    last: !props.singleFile && props.metadataRows.length === 0
                                }

                                InfoRow {
                                    visible: props.singleFile
                                    icon: "schedule"
                                    color: Colours.layer(Colours.palette.m3surfaceContainer, 1)
                                    label: Tr.empty + Tr.tr("dlg_props_modified")
                                    value: props.modifiedLabel
                                }

                                InfoRow {
                                    visible: props.singleFile && props.isSymlink
                                    icon: "link"
                                    color: Colours.layer(Colours.palette.m3surfaceContainer, 1)
                                    label: Tr.empty + Tr.tr("dlg_props_target")
                                    value: props.symlinkTarget
                                }

                                InfoRow {
                                    visible: props.singleFile && props.ownerName.length > 0
                                    icon: "person"
                                    color: Colours.layer(Colours.palette.m3surfaceContainer, 1)
                                    label: Tr.empty + Tr.tr("dlg_props_owner_group")
                                    value: props.ownerName + " : " + props.groupName
                                }

                                InfoRow {
                                    visible: props.singleFile
                                    last: true
                                    icon: "lock"
                                    color: Colours.layer(Colours.palette.m3surfaceContainer, 1)
                                    label: Tr.empty + Tr.tr("dlg_props_perms")
                                    value: props.octalPermissions.length > 0
                                        ? (props.permissionsLabel + " (" + props.octalPermissions + ")")
                                        : props.permissionsLabel
                                }
                        }

                        // Collapsible Section: Дополнительно (Extended metadata)
                        ColumnLayout {
                            visible: props.singleFile && props.metadataRows.length > 0
                            Layout.fillWidth: true
                            spacing: 2

                            SectionToggleButton {
                                icon: "info"
                                title: Tr.empty + Tr.tr("dlg_props_more_title")
                                expanded: root.detailsExpanded
                                onToggled: root.detailsExpanded = !root.detailsExpanded
                            }

                            ColumnLayout {
                                visible: root.detailsExpanded
                                Layout.fillWidth: true
                                Layout.topMargin: Tokens.spacing.extraSmall
                                spacing: 2

                                Repeater {
                                    id: metaRep

                                    model: props.singleFile ? props.metadataRows : []

                                    InfoRow {
                                        required property var modelData
                                        required property int index

                                        first: index === 0
                                        last: index === metaRep.count - 1
                                        icon: (modelData.icon && String(modelData.icon).length > 0)
                                            ? String(modelData.icon)
                                            : cardRoot.metaIcon(String(modelData.key || ""))
                                        color: Colours.layer(Colours.palette.m3surfaceContainer, 1)
                                        label: String(modelData.label || "")
                                        value: String(modelData.value || "")
                                    }
                                }
                            }
                        }

                        // Collapsible Section 2: Разрешения (Permissions)
                        ColumnLayout {
                            visible: props.singleFile && (props.canToggleExecutable || (!props.isSymlink && props.octalPermissions.length > 0))
                            Layout.fillWidth: true
                            spacing: 2

                            SectionToggleButton {
                                icon: "admin_panel_settings"
                                title: Tr.empty + Tr.tr("dlg_props_permissions_title")
                                expanded: root.permissionsExpanded
                                onToggled: root.permissionsExpanded = !root.permissionsExpanded
                            }

                            ColumnLayout {
                                visible: root.permissionsExpanded
                                Layout.fillWidth: true
                                Layout.topMargin: Tokens.spacing.extraSmall
                                spacing: 2

                                ToggleRow {
                                    visible: props.singleFile && props.canToggleExecutable
                                    first: true
                                    last: !(!props.isSymlink && props.octalPermissions.length > 0)
                                    bg.color: Colours.layer(Colours.palette.m3surfaceContainer, 1)
                                    text: Tr.empty + Tr.tr("dlg_props_exec")
                                    subtext: Tr.empty + Tr.tr("dlg_props_exec_sub")
                                    checked: props.executable
                                    onToggled: props.setExecutable(checked)
                                }

                                Repeater {
                                    model: (!props.isSymlink && props.octalPermissions.length > 0) ? [
                                        { labelKey: "dlg_props_perm_owner", rBit: 0o400, wBit: 0o200, xBit: 0o100 },
                                        { labelKey: "dlg_props_perm_group", rBit: 0o040, wBit: 0o020, xBit: 0o010 },
                                        { labelKey: "dlg_props_perm_others", rBit: 0o004, wBit: 0o002, xBit: 0o001 }
                                    ] : []

                                    StyledRect {
                                        id: permRowCard

                                        required property var modelData
                                        required property int index

                                        readonly property bool isFirst: !props.canToggleExecutable && index === 0
                                        readonly property bool isLast: index === 2

                                        Layout.fillWidth: true
                                        implicitHeight: Tokens.dp(44)
                                        color: Colours.layer(Colours.palette.m3surfaceContainer, 1)
                                        enabled: props.canEditPermissions
                                        opacity: props.canEditPermissions ? 1.0 : 0.6

                                        topLeftRadius: isFirst ? Tokens.rounding.large : Tokens.rounding.extraSmall
                                        topRightRadius: isFirst ? Tokens.rounding.large : Tokens.rounding.extraSmall
                                        bottomLeftRadius: isLast ? Tokens.rounding.large : Tokens.rounding.extraSmall
                                        bottomRightRadius: isLast ? Tokens.rounding.large : Tokens.rounding.extraSmall

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: Tokens.padding.medium
                                            anchors.rightMargin: Tokens.padding.small
                                            spacing: Tokens.spacing.small

                                            StyledText {
                                                Layout.fillWidth: true
                                                text: Tr.empty + Tr.tr(permRowCard.modelData.labelKey)
                                                font: Tokens.font.body.medium
                                                color: Colours.palette.m3onSurface
                                                elide: Text.ElideRight
                                            }

                                            Row {
                                                Layout.alignment: Qt.AlignVCenter
                                                spacing: 2

                                                Repeater {
                                                    model: [
                                                        { labelKey: "dlg_props_perm_read", bit: permRowCard.modelData.rBit },
                                                        { labelKey: "dlg_props_perm_write", bit: permRowCard.modelData.wBit },
                                                        { labelKey: "dlg_props_perm_exec", bit: permRowCard.modelData.xBit }
                                                    ]

                                                    StyledRect {
                                                        id: bitPill

                                                        required property var modelData
                                                        required property int index

                                                        readonly property bool activeBit: (props.unixMode & modelData.bit) !== 0
                                                        readonly property bool pFirst: index === 0
                                                        readonly property bool pLast: index === 2

                                                        width: cardRoot.uniformBitW
                                                        height: Tokens.dp(30)
                                                        color: activeBit
                                                            ? Colours.palette.m3primaryContainer
                                                            : Colours.layer(Colours.palette.m3surfaceContainerHighest, 1)

                                                        topLeftRadius: pFirst ? Tokens.rounding.full : Tokens.rounding.extraSmall
                                                        bottomLeftRadius: pFirst ? Tokens.rounding.full : Tokens.rounding.extraSmall
                                                        topRightRadius: pLast ? Tokens.rounding.full : Tokens.rounding.extraSmall
                                                        bottomRightRadius: pLast ? Tokens.rounding.full : Tokens.rounding.extraSmall

                                                        StateLayer {
                                                            anchors.fill: parent
                                                            topLeftRadius: parent.topLeftRadius
                                                            topRightRadius: parent.topRightRadius
                                                            bottomLeftRadius: parent.bottomLeftRadius
                                                            bottomRightRadius: parent.bottomRightRadius
                                                            disabled: !props.canEditPermissions
                                                            onClicked: props.setPermissionBit(bitPill.modelData.bit, !bitPill.activeBit)
                                                        }

                                                        StyledText {
                                                            anchors.centerIn: parent
                                                            text: Tr.empty + Tr.tr(bitPill.modelData.labelKey)
                                                            font: Tokens.font.label.small
                                                            color: bitPill.activeBit
                                                                ? Colours.palette.m3onPrimaryContainer
                                                                : Colours.palette.m3onSurfaceVariant
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Collapsible Section 3: Checksums (SHA-256 & MD5 + Verification)
                        ColumnLayout {
                            visible: props.singleFile && !props.isDir && !props.isSymlink
                            Layout.fillWidth: true
                            spacing: 2

                            SectionToggleButton {
                                icon: "fingerprint"
                                title: Tr.empty + Tr.tr("prop_checksums_title")
                                expanded: root.hashesExpanded
                                onToggled: root.hashesExpanded = !root.hashesExpanded
                            }

                            ColumnLayout {
                                visible: root.hashesExpanded
                                Layout.fillWidth: true
                                Layout.topMargin: Tokens.spacing.extraSmall
                                spacing: Tokens.spacing.small

                                IconTextButton {
                                    visible: !props.hashesCalculated && !props.hashesLoading
                                    Layout.fillWidth: true
                                    icon: "fingerprint"
                                    text: Tr.empty + Tr.tr("prop_calc_checksums")
                                    type: IconTextButton.Tonal
                                    isRound: true
                                    onClicked: props.calculateHashes()
                                }

                                StyledRect {
                                    visible: props.hashesLoading
                                    Layout.fillWidth: true
                                    implicitHeight: Tokens.dp(42)
                                    radius: Tokens.rounding.large
                                    color: Colours.layer(Colours.palette.m3surfaceContainer, 1)

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: Tokens.padding.medium
                                        anchors.rightMargin: Tokens.padding.medium
                                        spacing: Tokens.spacing.small

                                        CircularIndicator {
                                            running: props.hashesLoading
                                            implicitSize: 18
                                            strokeWidth: 2
                                        }

                                        StyledText {
                                            Layout.fillWidth: true
                                            text: Tr.empty + Tr.tr("prop_calculating_hashes")
                                            font: Tokens.font.body.small
                                            color: Colours.palette.m3onSurfaceVariant
                                        }
                                    }
                                }

                                ColumnLayout {
                                    visible: props.hashesCalculated
                                    Layout.fillWidth: true
                                    spacing: 2

                                    Repeater {
                                        model: props.hashesCalculated ? [
                                            { label: "SHA-256", val: props.sha256Hash },
                                            { label: "MD5", val: props.md5Hash }
                                        ] : []

                                        StyledRect {
                                            id: hashCard

                                            required property var modelData
                                            required property int index

                                            Layout.fillWidth: true
                                            implicitHeight: Tokens.dp(50)
                                            color: Colours.layer(Colours.palette.m3surfaceContainer, 1)
                                            topLeftRadius: index === 0 ? Tokens.rounding.large : Tokens.rounding.extraSmall
                                            topRightRadius: index === 0 ? Tokens.rounding.large : Tokens.rounding.extraSmall
                                            bottomLeftRadius: index === 1 ? Tokens.rounding.large : Tokens.rounding.extraSmall
                                            bottomRightRadius: index === 1 ? Tokens.rounding.large : Tokens.rounding.extraSmall

                                            RowLayout {
                                                anchors.fill: parent
                                                anchors.leftMargin: Tokens.padding.medium
                                                anchors.rightMargin: Tokens.padding.extraSmall
                                                spacing: Tokens.spacing.small

                                                ColumnLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 1

                                                    StyledText {
                                                        text: String(hashCard.modelData.label || "")
                                                        font: Tokens.font.label.small
                                                        color: Colours.palette.m3onSurfaceVariant
                                                    }

                                                    StyledText {
                                                        Layout.fillWidth: true
                                                        text: String(hashCard.modelData.val || "")
                                                        font.family: Tokens.font.family.mono
                                                        font.pixelSize: Tokens.font.body.small.pixelSize
                                                        color: Colours.palette.m3onSurface
                                                        elide: Text.ElideMiddle
                                                    }
                                                }

                                                IconButton {
                                                    icon: "content_copy"
                                                    type: IconButton.Text
                                                    isRound: true
                                                    onClicked: AppController.copyTextToClipboard(String(hashCard.modelData.val || ""))
                                                }
                                            }
                                        }
                                    }
                                }

                                StyledTextField {
                                    id: verifyHashField

                                    visible: props.hashesCalculated
                                    Layout.fillWidth: true
                                    implicitHeight: Tokens.dp(42)
                                    placeholderText: Tr.empty + Tr.tr("prop_verify_hash_placeholder")
                                }

                                RowLayout {
                                    readonly property string cleanedInput: verifyHashField.text.trim().toLowerCase()
                                    readonly property bool hasInput: cleanedInput.length > 0 && props.hashesCalculated
                                    readonly property bool isMatch: hasInput && (cleanedInput === props.sha256Hash.toLowerCase()
                                        || cleanedInput === props.md5Hash.toLowerCase())

                                    visible: hasInput
                                    Layout.fillWidth: true
                                    spacing: Tokens.spacing.extraSmall

                                    MaterialIcon {
                                        text: parent.isMatch ? "check_circle" : "cancel"
                                        fill: 1
                                        fontStyle: Tokens.font.icon.small
                                        color: parent.isMatch ? Colours.palette.m3primary : Colours.palette.m3error
                                    }

                                    StyledText {
                                        Layout.fillWidth: true
                                        text: Tr.empty + (parent.isMatch ? Tr.tr("prop_hash_match") : Tr.tr("prop_hash_mismatch"))
                                        font: Tokens.font.label.medium
                                        color: parent.isMatch ? Colours.palette.m3primary : Colours.palette.m3error
                                    }
                                }
                            }
                        }
                    }
                }

                RowLayout {
                    id: footerRow

                    Layout.fillWidth: true
                    Layout.topMargin: Tokens.spacing.extraSmall

                    CircularIndicator {
                        running: props.calculating || props.metadataLoading
                        visible: props.calculating || props.metadataLoading
                        implicitSize: 22
                        strokeWidth: 2.5
                    }

                    Item {
                        Layout.fillWidth: true
                    }

                    TextButton {
                        text: Tr.empty + Tr.tr("btn_close")
                        type: TextButton.Filled
                        isRound: true
                        horizontalPadding: Tokens.padding.large
                        verticalPadding: Tokens.padding.small
                        onClicked: root.close()
                    }
                }
            }
        }
    }

    component SectionToggleButton: StyledRect {
        id: secBtn

        required property string icon
        required property string title
        property bool expanded: false

        signal toggled()

        Layout.fillWidth: true
        implicitHeight: Tokens.dp(46)
        radius: Tokens.rounding.large
        color: expanded
            ? Colours.palette.m3secondaryContainer
            : Colours.layer(Colours.palette.m3surfaceContainer, 1)

        StateLayer {
            radius: parent.radius
            color: secBtn.expanded ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface
            onClicked: secBtn.toggled()
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Tokens.padding.medium
            anchors.rightMargin: Tokens.padding.medium
            spacing: Tokens.spacing.medium

            MaterialIcon {
                text: secBtn.icon
                fill: 1
                fontStyle: Tokens.font.icon.medium
                color: secBtn.expanded ? Colours.palette.m3primary : Colours.palette.m3onSurfaceVariant
            }

            StyledText {
                Layout.fillWidth: true
                text: secBtn.title
                font: Tokens.font.label.large
                color: secBtn.expanded ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface
                elide: Text.ElideRight
            }

            MaterialIcon {
                text: "expand_more"
                fontStyle: Tokens.font.icon.medium
                color: secBtn.expanded ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurfaceVariant
                rotation: secBtn.expanded ? 180 : 0

                Behavior on rotation {
                    Anim {
                        type: Anim.FastSpatial
                    }
                }
            }
        }
    }
}
