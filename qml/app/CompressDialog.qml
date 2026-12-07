pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nest.Core
import Nest.Components

Item {
    id: root

    property bool open: false
    property var targetPaths: []
    property string destDir: ""
    property string selectedFormat: "zip"
    property bool showPassword: false
    property bool encryptNames: false
    property var formatsModel: []
    property var dynamicMenuItems: []

    readonly property var selectedFormatObj: {
        for (let i = 0; i < formatsModel.length; ++i) {
            if (formatsModel[i] && String(formatsModel[i].id || "") === selectedFormat)
                return formatsModel[i];
        }
        return null;
    }
    readonly property bool formatSupportsPassword: selectedFormatObj ? Boolean(selectedFormatObj.supportsPassword) : (selectedFormat === "zip")
    readonly property bool formatSupportsEncryptNames: selectedFormatObj ? Boolean(selectedFormatObj.supportsEncryptNames) : false

    signal compressAccepted(var sources, string destArchivePath, string formatId, string password, bool encryptNames)

    Component {
        id: fmtMenuItemComp

        MenuItem {}
    }

    function rebuildFormatMenu(): void {
        const prev = dynamicMenuItems || [];
        formatSelect.menuItems = [];
        formatSelect.active = null;
        for (let i = 0; i < prev.length; ++i) {
            if (prev[i])
                prev[i].destroy();
        }
        const created = [];
        let activeItem = null;
        for (let i = 0; i < formatsModel.length; ++i) {
            const f = formatsModel[i];
            const fmtId = String(f.id || "");
            const lbl = String(f.label || fmtId.toUpperCase());
            const item = fmtMenuItemComp.createObject(formatSelect, {
                value: fmtId,
                text: lbl,
                activeIcon: "folder_zip",
                icon: fmtId === selectedFormat ? "check" : ""
            });
            created.push(item);
            if (fmtId === selectedFormat)
                activeItem = item;
        }
        dynamicMenuItems = created;
        formatSelect.menuItems = created;
        formatSelect.active = activeItem || (created.length > 0 ? created[0] : null);
    }

    function stripKnownExt(name: string): string {
        const lower = name.toLowerCase();
        const compound = [".tar.gz", ".tar.zst", ".tar.xz", ".tar.bz2", ".tar.lz"];
        for (const ext of compound) {
            if (lower.endsWith(ext) && name.length > ext.length)
                return name.substring(0, name.length - ext.length);
        }
        const single = [".zip", ".7z", ".rar", ".tgz", ".txz", ".tzst"];
        for (const ext of single) {
            if (lower.endsWith(ext) && name.length > ext.length)
                return name.substring(0, name.length - ext.length);
        }
        return name;
    }

    function openForPaths(paths: var, parentDir: string): void {
        if (!paths || paths.length === 0 || !parentDir)
            return;
        targetPaths = paths;
        destDir = parentDir;
        const allFormats = AppController.archiveFormats() || [];
        const avail = [];
        for (let i = 0; i < allFormats.length; ++i) {
            if (allFormats[i] && Boolean(allFormats[i].available))
                avail.push(allFormats[i]);
        }
        formatsModel = avail;
        let defFmt = "";
        for (let i = 0; i < avail.length; ++i) {
            if (String(avail[i].id || "") === "zip") {
                defFmt = "zip";
                break;
            }
        }
        if (!defFmt && avail.length > 0)
            defFmt = String(avail[0].id || "zip");
        selectedFormat = defFmt || "zip";
        rebuildFormatMenu();
        showPassword = false;
        encryptNames = false;
        passField.text = "";

        let defName = "";
        if (paths.length === 1) {
            const p = String(paths[0]);
            const rawName = p.split("/").pop() || "archive";
            defName = AppController.archiveStemName(p) || rawName;
            if (defName === rawName) {
                const dot = rawName.lastIndexOf(".");
                if (dot > 0)
                    defName = rawName.substring(0, dot);
            }
        } else {
            const cleanDir = parentDir.replace(/\/+$/, "");
            defName = cleanDir.split("/").pop() || "archive";
        }
        nameField.text = defName || "archive";
        open = true;
        Qt.callLater(() => {
            nameField.forceActiveFocus();
            nameField.selectAll();
        });
    }

    function submit(): void {
        const raw = nameField.text.trim();
        if (raw.length === 0 || raw.indexOf("/") >= 0)
            return;
        const base = stripKnownExt(raw);
        if (base.length === 0)
            return;
        const ext = AppController.archiveFormatExtension(selectedFormat);
        const cleanDir = destDir.replace(/\/+$/, "") || "/";
        const dotExt = ext.length > 0 ? (ext.startsWith(".") ? ext : "." + ext) : "";
        const outPath = (cleanDir === "/" ? "/" : cleanDir + "/") + base + dotExt;
        const pw = formatSupportsPassword ? passField.text : "";
        const encNames = formatSupportsEncryptNames && pw.length > 0 && encryptNames;
        const srcs = targetPaths;
        const fmt = selectedFormat;
        open = false;
        compressAccepted(srcs, outPath, fmt, pw, encNames);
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
        color: Qt.alpha(Colours.palette.m3scrim, 0.45)

        MouseArea {
            anchors.fill: parent
            onClicked: root.open = false
        }
    }

    Elevation {
        anchors.centerIn: parent
        width: Math.min(parent.width - Tokens.padding.extraLarge * 2, Tokens.dp(460))
        height: col.implicitHeight + Tokens.padding.largeIncreased * 2
        radius: Tokens.rounding.extraLarge
        level: 4
        scale: root.open ? 1 : 0.94

        Behavior on scale {
            Anim {
                type: Anim.FastSpatial
            }
        }

        Behavior on height {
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

                StyledText {
                    Layout.fillWidth: true
                    text: Tr.empty + Tr.tr("dlg_compress_title")
                    font: Tokens.font.title.medium
                }

                StyledTextField {
                    id: nameField

                    Layout.fillWidth: true
                    Layout.topMargin: Tokens.dp(6)
                    implicitHeight: Tokens.dp(46)
                    placeholderText: Tr.empty + Tr.tr("dlg_compress_name")
                    onAccepted: root.submit()
                    Keys.onEscapePressed: root.open = false
                }

                // Conditional password field (+ encrypt file names toggle for 7z / rar)
                Item {
                    id: passSlot

                    readonly property bool shown: root.formatSupportsPassword
                    readonly property bool encNamesShown: shown && root.formatSupportsEncryptNames && passField.text.length > 0

                    Layout.fillWidth: true
                    Layout.preferredHeight: shown
                        ? (passFieldWrap.implicitHeight + Tokens.dp(8)
                           + (encNamesShown ? (encNamesWrap.implicitHeight + Tokens.dp(6)) : 0))
                        : 0
                    opacity: shown ? 1 : 0
                    visible: height > 0.5 || shown
                    clip: true

                    Behavior on Layout.preferredHeight {
                        Anim {
                            type: Anim.FastSpatial
                        }
                    }

                    Behavior on opacity {
                        Anim {
                            type: Anim.FastEffects
                        }
                    }

                    Item {
                        id: passFieldWrap

                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.topMargin: Tokens.dp(8)
                        implicitHeight: Tokens.dp(46)

                        StyledTextField {
                            id: passField

                            anchors.fill: parent
                            echoMode: root.showPassword ? TextInput.Normal : TextInput.Password
                            placeholderText: Tr.empty + Tr.tr("dlg_compress_password")
                            rightPadding: horizontalPadding + Tokens.dp(34)
                            onAccepted: root.submit()
                            Keys.onEscapePressed: root.open = false
                        }

                        IconButton {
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

                    Item {
                        id: encNamesWrap

                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: passFieldWrap.bottom
                        anchors.topMargin: Tokens.dp(6)
                        implicitHeight: encNamesToggle.implicitHeight
                        visible: passSlot.encNamesShown
                        opacity: passSlot.encNamesShown ? 1 : 0

                        Behavior on opacity {
                            Anim {
                                type: Anim.FastEffects
                            }
                        }

                        ToggleRow {
                            id: encNamesToggle

                            anchors.left: parent.left
                            anchors.right: parent.right
                            flat: true
                            text: Tr.empty + Tr.tr("dlg_compress_encrypt_names")
                            subtext: Tr.empty + Tr.tr("dlg_compress_encrypt_names_sub")
                            checked: root.encryptNames
                            onToggled: root.encryptNames = checked
                        }
                    }
                }

                SelectRow {
                    id: formatSelect

                    flat: true
                    menuOnTop: false
                    label: Tr.empty + Tr.tr("dlg_compress_format")
                    fallbackIcon: "folder_zip"
                    fallbackText: root.selectedFormat.toUpperCase()
                    onSelected: item => {
                        if (item && item.value !== undefined) {
                            root.selectedFormat = String(item.value);
                            for (let i = 0; i < root.dynamicMenuItems.length; ++i) {
                                const mi = root.dynamicMenuItems[i];
                                if (mi)
                                    mi.icon = (String(mi.value) === root.selectedFormat) ? "check" : "";
                            }
                        }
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
                        text: Tr.empty + Tr.tr("btn_compress")
                        type: TextButton.Filled
                        isRound: true
                        horizontalPadding: Tokens.padding.large
                        verticalPadding: Tokens.padding.small
                        disabled: nameField.text.trim().length === 0 || nameField.text.indexOf("/") >= 0
                        onClicked: root.submit()
                    }
                }
            }
        }
    }
}
