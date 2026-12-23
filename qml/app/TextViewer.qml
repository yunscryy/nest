pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import Nest.Core
import Nest.Components

Item {
    id: root

    property bool open: false
    property bool standalone: false
    property bool hideBackButton: false
    property bool closeTabMode: false
    property real topLeftReserve: 0
    property real topRightReserve: 0
    property real topHeaderTopMargin: Tokens.padding.medium

    property string filePath: ""
    property string fileName: ""
    property string originalText: ""
    property bool editing: false
    property bool readOnlyFile: false
    property bool searchOpen: false
    property string loadError: ""
    property var matchOffsets: []
    property int currentMatchIndex: -1
    property bool loadingDoc: false
    property bool docModified: false

    readonly property bool isDirty: editing && docModified
    readonly property bool useMonospace: {
        const dot = fileName.lastIndexOf(".");
        if (dot < 0)
            return false;
        const ext = fileName.substring(dot + 1).toLowerCase();
        return !["txt", "rst"].includes(ext);
    }

    signal closeRequested()
    signal openInExplorerRequested(string currentPath)
    signal confirmDialogRequested(string heading, string body, string acceptLabel, bool destructive, var callback)
    signal contextMenuRequested(real winX, real winY, var items, int openSubmenuIndex)
    signal toastRequested(string message)
    signal errorRequested(string message)

    function loadDocumentContent(text: string): void {
        loadingDoc = true;
        textEdit.textFormat = TextEdit.PlainText;
        textEdit.text = text;
        docModified = false;
        loadingDoc = false;
    }

    function openFile(path: string): void {
        if (!path)
            return;
        const res = AppController.readTextFile(path);
        filePath = path;
        fileName = path.split("/").pop() || path;
        searchOpen = false;
        findInput.text = "";
        matchOffsets = [];
        currentMatchIndex = -1;
        editing = false;
        if (res.ok) {
            loadError = "";
            readOnlyFile = Boolean(res.readOnly);
            originalText = String(res.content || "");
            loadDocumentContent(originalText);
        } else {
            loadError = String(res.error || Tr.tr("text_load_error"));
            readOnlyFile = true;
            originalText = "";
            loadDocumentContent("");
        }
        textFlick.contentY = -textFlick.topMargin;
        open = true;
    }

    function forceClose(): void {
        open = false;
        editing = false;
        docModified = false;
        searchOpen = false;
        findInput.text = "";
        matchOffsets = [];
        currentMatchIndex = -1;
        filePath = "";
        fileName = "";
        originalText = "";
        loadError = "";
        loadingDoc = true;
        textEdit.textFormat = TextEdit.PlainText;
        textEdit.clear();
        textEdit.text = "";
        loadingDoc = false;
        AppController.trimMemory();
    }

    function captureState(): var {
        if (!open || !filePath)
            return null;
        return {
            kind: "text",
            filePath: filePath,
            fileName: fileName,
            originalText: originalText,
            currentContent: textEdit.text,
            editing: editing,
            docModified: docModified,
            readOnlyFile: readOnlyFile,
            loadError: loadError,
            searchOpen: searchOpen,
            searchQuery: findInput.text,
            scrollY: textFlick.contentY
        };
    }

    function suspend(): void {
        open = false;
    }

    function restoreState(st: var): void {
        if (!st || st.kind !== "text" || !st.filePath)
            return;
        const same = open && filePath === st.filePath;
        if (!same) {
            filePath = st.filePath;
            fileName = st.fileName || (st.filePath.split("/").pop() || st.filePath);
            originalText = String(st.originalText || "");
            readOnlyFile = Boolean(st.readOnlyFile);
            loadError = String(st.loadError || "");
            loadingDoc = true;
            textEdit.textFormat = TextEdit.PlainText;
            if (loadError.length === 0) {
                const body = st.docModified ? String(st.currentContent || "") : originalText;
                textEdit.text = body;
            } else {
                textEdit.text = "";
            }
            docModified = Boolean(st.docModified);
            editing = Boolean(st.editing);
            loadingDoc = false;
            textEdit.cursorPosition = 0;
            searchOpen = Boolean(st.searchOpen);
            findInput.text = String(st.searchQuery || "");
            if (searchOpen && findInput.text.length > 0)
                updateSearchMatches(true);
            else {
                matchOffsets = [];
                currentMatchIndex = -1;
            }
            open = true;
            const targetY = st.scrollY !== undefined ? Number(st.scrollY) : -textFlick.topMargin;
            Qt.callLater(() => {
                const minY = textFlick.originY - textFlick.topMargin;
                const maxY = Math.max(minY, textFlick.originY + textFlick.contentHeight + textFlick.bottomMargin - textFlick.height);
                textFlick.contentY = Math.max(minY, Math.min(maxY, targetY));
            });
        } else {
            open = true;
        }
    }

    property bool _enteringEdit: false

    function startEditing(): void {
        if (!open || (readOnlyFile && !AppController.hasPkexec) || loadError.length > 0)
            return;
        const savedY = textFlick.contentY;
        _enteringEdit = true;
        editing = true;
        Qt.callLater(() => {
            const topPos = textEdit.positionAt(8, Math.max(0, savedY + 12));
            if (topPos >= 0 && textEdit.cursorPosition !== topPos && textEdit.selectedText.length === 0) {
                const curRect = textEdit.cursorRectangle;
                const viewTop = savedY - textFlick.topMargin;
                const viewBottom = savedY + textFlick.height;
                if (curRect.y < viewTop || curRect.y > viewBottom)
                    textEdit.cursorPosition = topPos;
            }
            textEdit.forceActiveFocus();
            textFlick.contentY = savedY;
            Qt.callLater(() => {
                textFlick.contentY = savedY;
                root._enteringEdit = false;
            });
        });
    }

    function openContextMenuAt(winX: real, winY: real): void {
        const hasSel = textEdit.selectedText.length > 0;
        const items = [];

        if (root.editing) {
            items.push({ icon: "undo", text: Tr.tr("ctx_undo"), shortcut: "Ctrl+Z", disabled: !textEdit.canUndo, action: () => textEdit.undo() });
            items.push({ icon: "redo", text: Tr.tr("ctx_redo"), shortcut: "Ctrl+Shift+Z", disabled: !textEdit.canRedo, action: () => textEdit.redo() });
            items.push({ separator: true });
            items.push({ icon: "content_cut", text: Tr.tr("ctx_cut"), shortcut: "Ctrl+X", disabled: !hasSel, action: () => textEdit.cut() });
        }
        items.push({ icon: "content_copy", text: Tr.tr("ctx_copy"), shortcut: "Ctrl+C", disabled: !hasSel, action: () => textEdit.copy() });
        if (root.editing) {
            items.push({ icon: "content_paste", text: Tr.tr("ctx_paste"), shortcut: "Ctrl+V", disabled: !textEdit.canPaste, action: () => textEdit.paste() });
        }
        items.push({ separator: true });
        items.push({ icon: "select_all", text: Tr.tr("ctx_select_all"), shortcut: "Ctrl+A", disabled: textEdit.length === 0, action: () => textEdit.selectAll() });
        root.contextMenuRequested(winX, winY, items, -1);
    }

    function openSearch(): void {
        if (!open || loadError.length > 0)
            return;
        searchOpen = true;
        Qt.callLater(() => {
            findInput.forceActiveFocus();
            findInput.selectAll();
        });
        updateSearchMatches(true);
    }

    function closeSearch(): void {
        searchOpen = false;
        findInput.text = "";
        matchOffsets = [];
        currentMatchIndex = -1;
        if (editing)
            textEdit.forceActiveFocus();
    }

    function toggleSearch(): void {
        if (searchOpen)
            closeSearch();
        else
            openSearch();
    }

    function updateSearchMatches(jumpToFirst: bool): void {
        const q = findInput.text;
        if (!searchOpen || q.length === 0) {
            matchOffsets = [];
            currentMatchIndex = -1;
            return;
        }
        const hay = textEdit.text.toLowerCase();
        const needle = q.toLowerCase();
        const hits = [];
        let pos = 0;
        while (pos <= hay.length - needle.length) {
            const idx = hay.indexOf(needle, pos);
            if (idx < 0)
                break;
            hits.push(idx);
            pos = idx + Math.max(1, needle.length);
        }
        matchOffsets = hits;
        if (hits.length === 0) {
            currentMatchIndex = -1;
            return;
        }
        if (jumpToFirst || currentMatchIndex < 0 || currentMatchIndex >= hits.length)
            currentMatchIndex = 0;
        selectCurrentMatch();
    }

    function selectCurrentMatch(): void {
        if (currentMatchIndex < 0 || currentMatchIndex >= matchOffsets.length)
            return;
        const start = matchOffsets[currentMatchIndex];
        const len = findInput.text.length;
        textEdit.select(start, start + len);
        ensureCursorVisible();
    }

    function nextMatch(): void {
        if (matchOffsets.length === 0)
            return;
        currentMatchIndex = (currentMatchIndex + 1) % matchOffsets.length;
        selectCurrentMatch();
    }

    function prevMatch(): void {
        if (matchOffsets.length === 0)
            return;
        currentMatchIndex = (currentMatchIndex - 1 + matchOffsets.length) % matchOffsets.length;
        selectCurrentMatch();
    }

    function ensureCursorVisible(): void {
        const r = textEdit.cursorRectangle;
        const viewTop = textFlick.contentY + textFlick.topMargin;
        const viewH = Math.max(40, textFlick.height - textFlick.topMargin - textFlick.bottomMargin);
        const targetPad = Math.min(48, viewH * 0.2);
        const ryTop = r.y;
        const ryBot = r.y + r.height;
        const minY = textFlick.originY - textFlick.topMargin;
        const maxY = Math.max(minY, textFlick.originY + textFlick.contentHeight + textFlick.bottomMargin - textFlick.height);
        if (ryTop < viewTop + targetPad)
            textFlick.contentY = Math.max(minY, Math.min(maxY, ryTop - targetPad - textFlick.topMargin));
        else if (ryBot > viewTop + viewH - targetPad)
            textFlick.contentY = Math.max(minY, Math.min(maxY, ryBot - viewH + targetPad - textFlick.topMargin));
    }

    function saveFile(): bool {
        if (!open || !editing || (readOnlyFile && !AppController.hasPkexec) || loadError.length > 0)
            return false;
        const payload = textEdit.text;
        const res = AppController.writeTextFile(filePath, payload);
        if (res.ok) {
            originalText = payload;
            docModified = false;
            toastRequested(Tr.tr("text_saved_toast"));
            return true;
        }
        if (res.cancelled)
            return false;
        errorRequested(String(res.error || Tr.tr("text_save_error")));
        return false;
    }

    function requestDiscardChanges(): void {
        if (!editing)
            return;
        if (!isDirty) {
            editing = false;
            return;
        }
        confirmDialogRequested(
            Tr.tr("dlg_discard_title"),
            Tr.arg1("dlg_discard_body", fileName),
            Tr.tr("dlg_discard_btn"),
            true,
            () => {
                loadDocumentContent(originalText);
                editing = false;
            }
        );
    }

    function requestClose(afterCloseCb: var): void {
        if (!open) {
            if (afterCloseCb)
                afterCloseCb();
            return;
        }
        if (!isDirty) {
            forceClose();
            if (afterCloseCb)
                afterCloseCb();
            return;
        }
        confirmDialogRequested(
            Tr.tr("dlg_unsaved_title"),
            Tr.arg1("dlg_unsaved_exit_body", fileName),
            Tr.tr("dlg_unsaved_exit_btn"),
            true,
            () => {
                forceClose();
                if (afterCloseCb)
                    afterCloseCb();
            }
        );
    }

    clip: true

    // Header row matching MediaViewer proportions
    Item {
        id: topHeader

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.topMargin: root.topHeaderTopMargin
        height: Tokens.dp(36)
        z: 20

        MouseArea {
            anchors.fill: parent
            z: -1
            visible: root.standalone && !AppController.nativeTilingWm
            enabled: root.standalone && !AppController.nativeTilingWm
            acceptedButtons: Qt.LeftButton
            onPressed: {
                const w = root.Window.window;
                if (w)
                    w.startSystemMove();
            }
            onDoubleClicked: {
                const w = root.Window.window;
                if (!w)
                    return;
                if (w.visibility === Window.Maximized)
                    w.showNormal();
                else
                    w.showMaximized();
            }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: root.topLeftReserve > 0
                ? Math.max(Tokens.padding.medium, root.topLeftReserve - Tokens.padding.medium + Tokens.padding.small)
                : Tokens.padding.medium
            anchors.rightMargin: root.topRightReserve > 0
                ? Math.max(Tokens.padding.medium, root.topRightReserve - Tokens.padding.medium + Tokens.padding.small)
                : Tokens.padding.medium
            spacing: Tokens.spacing.small

            IconButton {
                visible: !root.standalone && !root.hideBackButton
                icon: root.closeTabMode ? "close" : "arrow_back"
                type: IconButton.Text
                isRound: true
                implicitWidth: Tokens.dp(36)
                implicitHeight: Tokens.dp(36)
                padding: 0
                font: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                label.grade: 25
                onClicked: root.requestClose(() => root.closeRequested())
            }

            StyledText {
                Layout.fillWidth: true
                text: root.fileName
                font: Tokens.font.title.small
                color: Colours.palette.m3onSurface
                elide: Text.ElideMiddle
            }

            Item {
                id: statusBadgeWrap

                readonly property bool shown: root.isDirty || root.readOnlyFile
                readonly property string liveText: Tr.empty + (root.isDirty
                    ? Tr.tr("text_modified")
                    : (AppController.hasPkexec ? Tr.tr("text_admin_edit") : Tr.tr("text_readonly")))
                property string _lastText: ""
                onLiveTextChanged: {
                    if (shown)
                        _lastText = liveText;
                }
                onShownChanged: {
                    if (shown)
                        _lastText = liveText;
                }

                Layout.alignment: Qt.AlignVCenter
                implicitHeight: Tokens.dp(24)
                implicitWidth: shown ? (statusBadgeTxt.implicitWidth + Tokens.padding.medium * 1.4) : 0
                visible: opacity > 0.01
                opacity: shown ? 1 : 0
                scale: shown ? 1 : 0.9
                clip: true

                Behavior on opacity {
                    enabled: Tokens.animationsEnabled
                    NumberAnimation { duration: Math.round(160 * Tokens.anim.durations.scale); easing.type: Easing.OutCubic }
                }
                Behavior on scale {
                    enabled: Tokens.animationsEnabled
                    NumberAnimation { duration: Math.round(180 * Tokens.anim.durations.scale); easing.type: Easing.OutCubic }
                }
                Behavior on implicitWidth {
                    enabled: Tokens.animationsEnabled
                    NumberAnimation { duration: Math.round(200 * Tokens.anim.durations.scale); easing.type: Easing.OutCubic }
                }

                StyledRect {
                    anchors.fill: parent
                    radius: Tokens.rounding.full
                    color: root.isDirty
                        ? Colours.ui.dirtyBadgeBg
                        : Colours.ui.contentCardBg

                    Behavior on color { CAnim {} }

                    StyledText {
                        id: statusBadgeTxt

                        anchors.centerIn: parent
                        text: statusBadgeWrap.shown ? statusBadgeWrap.liveText : statusBadgeWrap._lastText
                        font: Tokens.font.label.small
                        color: root.isDirty
                            ? Colours.ui.dirtyBadgeFg
                            : Colours.palette.m3onSurfaceVariant
                    }
                }
            }
        }
    }

    // M3E Document Stage
    StyledRect {
        id: editorCard

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: topHeader.bottom
        anchors.bottom: parent.bottom
        anchors.topMargin: Tokens.padding.medium
        anchors.leftMargin: Tokens.padding.medium
        anchors.rightMargin: Tokens.padding.medium
        anchors.bottomMargin: Tokens.padding.medium
        radius: Tokens.rounding.large
        color: Colours.ui.contentCardBg
        border.width: root.editing ? 1.5 : 1
        border.color: root.editing
            ? Colours.palette.m3primary
            : Qt.alpha(Colours.palette.m3outlineVariant, 0.22)
        clip: true

        Behavior on border.color {
            CAnim {}
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Expandable Inline Find Bar
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: root.searchOpen ? Tokens.dp(52) : 0
                clip: true
                visible: height > 0.5 || root.searchOpen

                Behavior on Layout.preferredHeight {
                    Anim {
                        type: Anim.FastSpatial
                    }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Tokens.padding.medium
                    anchors.rightMargin: Tokens.padding.small
                    spacing: Tokens.spacing.small

                    SearchBar {
                        id: findInput

                        Layout.fillWidth: true
                        implicitHeight: Tokens.dp(36)
                        font: Tokens.font.body.small
                        placeholderText: Tr.empty + Tr.tr("text_search_placeholder")
                        bg.color: Colours.tPalette.m3surfaceContainer
                        onTextChanged: root.updateSearchMatches(true)
                        Keys.onReturnPressed: root.nextMatch()
                        Keys.onEnterPressed: root.nextMatch()
                        Keys.onEscapePressed: root.closeSearch()
                    }

                    StyledText {
                        visible: findInput.text.length > 0
                        text: root.matchOffsets.length > 0
                            ? ((root.currentMatchIndex + 1) + " / " + root.matchOffsets.length)
                            : "0 / 0"
                        font: Tokens.font.label.small
                        color: root.matchOffsets.length > 0 ? Colours.palette.m3onSurfaceVariant : Colours.palette.m3error
                    }

                    IconButton {
                        icon: "keyboard_arrow_up"
                        type: IconButton.Text
                        isRound: true
                        padding: Tokens.dp(4)
                        disabled: root.matchOffsets.length === 0
                        onClicked: root.prevMatch()
                    }

                    IconButton {
                        icon: "keyboard_arrow_down"
                        type: IconButton.Text
                        isRound: true
                        padding: Tokens.dp(4)
                        disabled: root.matchOffsets.length === 0
                        onClicked: root.nextMatch()
                    }

                    IconButton {
                        icon: "close"
                        type: IconButton.Text
                        isRound: true
                        padding: Tokens.dp(4)
                        onClicked: root.closeSearch()
                    }
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: Qt.alpha(Colours.palette.m3outlineVariant, 0.25)
                }
            }

            // Document Content Area
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                VerticalFadeFlickable {
                    id: textFlick

                    anchors.fill: parent
                    visible: root.loadError.length === 0
                    topMargin: Tokens.padding.medium
                    bottomMargin: Tokens.padding.medium
                    contentWidth: width
                    contentHeight: Math.max(height - topMargin - bottomMargin, textEdit.implicitHeight + Tokens.padding.medium)
                    boundsBehavior: Flickable.StopAtBounds

                    SmoothWheelHandler {
                        flickable: textFlick
                        stepPx: 145
                    }

                    StyledScrollBar.vertical: StyledScrollBar {
                        flickable: textFlick
                    }

                    TextEdit {
                        id: textEdit

                        width: textFlick.width - Tokens.padding.large * 2
                        x: Tokens.padding.large
                        readOnly: !root.editing
                        selectByMouse: true
                        persistentSelection: true
                        wrapMode: TextEdit.Wrap
                        font: root.useMonospace ? Tokens.font.mono.medium : Tokens.font.body.medium
                        color: Colours.palette.m3onSurface
                        selectionColor: Qt.alpha(Colours.palette.m3primary, 0.35)
                        selectedTextColor: Colours.palette.m3onSurface
                        onLinkActivated: link => Qt.openUrlExternally(link)
                        onTextChanged: {
                            if (!root.loadingDoc)
                                root.docModified = (textEdit.text !== root.originalText);
                            if (root.searchOpen)
                                root.updateSearchMatches(false);
                        }
                        onCursorRectangleChanged: {
                            if (root.editing && !root._enteringEdit)
                                root.ensureCursorVisible();
                        }
                    }

                    // Right-click context menu handler without disturbing left-button text selection
                    MouseArea {
                        id: rightClickArea

                        anchors.fill: parent
                        acceptedButtons: Qt.RightButton
                        cursorShape: root.editing ? Qt.IBeamCursor : Qt.ArrowCursor
                        onPressed: mouse => {
                            mouse.accepted = true;
                            const pt = rightClickArea.mapToItem(null, mouse.x, mouse.y);
                            root.openContextMenuAt(pt.x, pt.y);
                        }
                    }
                }

                // Error State
                ColumnLayout {
                    anchors.centerIn: parent
                    visible: root.loadError.length > 0
                    spacing: Tokens.spacing.small

                    MaterialIcon {
                        Layout.alignment: Qt.AlignHCenter
                        text: "error_outline"
                        color: Colours.palette.m3outline
                        fontStyle: Tokens.font.icon.extraLarge
                    }

                    StyledText {
                        Layout.alignment: Qt.AlignHCenter
                        text: root.loadError
                        font: Tokens.font.body.medium
                        color: Colours.palette.m3outline
                    }
                }
            }
        }
    }
}
