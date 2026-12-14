pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nest.Core
import Nest.Components

Item {
    id: root

    property string currentDir: ""
    property bool searchOpen: false
    property bool hasActiveSession: true
    property int exitCode: 0
    property real topLeftReserve: 0
    property real topRightReserve: 0
    property real topHeaderTopMargin: 0

    signal closeRequested()
    signal contextMenuRequested(real winX, real winY, var items)

    function openInDir(dirPath: string): void {
        const targetDir = (dirPath && dirPath.length > 0) ? dirPath : AppController.homePath();
        currentDir = targetDir;
        hasActiveSession = true;
        exitCode = 0;
        searchOpen = false;
        findInput.text = "";
        termView.search("");
        if (termView.running)
            termView.stop();
        hasActiveSession = termView.start(targetDir);
        Qt.callLater(() => termView.forceActiveFocus());
    }

    function closeTerminal(): void {
        searchOpen = false;
        findInput.text = "";
        termView.search("");
        termView.stop();
        currentDir = "";
    }

    function handleEscape(): bool {
        if (searchOpen) {
            closeSearch();
            return true;
        }
        return false;
    }

    function openSearch(): void {
        searchOpen = true;
        Qt.callLater(() => {
            findInput.forceActiveFocus();
            findInput.selectAll();
        });
    }

    function closeSearch(): void {
        searchOpen = false;
        findInput.text = "";
        termView.search("");
        Qt.callLater(() => termView.forceActiveFocus());
    }

    function toggleSearch(): void {
        if (searchOpen)
            closeSearch();
        else
            openSearch();
    }

    function buildContextItems(): var {
        const items = [];
        if (termView.hasSelection) {
            items.push({
                icon: "content_copy",
                text: Tr.tr("terminal_ctx_copy"),
                shortcut: "Ctrl+Shift+C",
                action: () => termView.copySelection()
            });
        }
        items.push({
            icon: "content_paste",
            text: Tr.tr("terminal_ctx_paste"),
            shortcut: "Ctrl+Shift+V",
            action: () => termView.pasteClipboard()
        });
        items.push({ separator: true });
        items.push({
            icon: "search",
            text: Tr.tr("terminal_ctx_find"),
            shortcut: "Ctrl+Shift+F",
            action: () => root.openSearch()
        });
        items.push({
            icon: "delete_sweep",
            text: Tr.tr("terminal_ctx_clear"),
            shortcut: "Ctrl+L",
            action: () => termView.clear()
        });
        return items;
    }

    clip: true

    // Clean Header matching TextViewer.qml
    Item {
        id: topHeader

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.topMargin: root.topHeaderTopMargin
        height: Tokens.dp(46)
        z: 20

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
                icon: "arrow_back"
                type: IconButton.Text
                isRound: true
                padding: Tokens.padding.small
                font: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                label.grade: 25
                onClicked: root.closeRequested()
            }

            StyledText {
                Layout.fillWidth: true
                text: Tr.empty + Tr.tr("terminal_title")
                font: Tokens.font.title.small
                color: Colours.palette.m3onSurface
                elide: Text.ElideRight
            }
        }
    }

    // M3E Terminal Stage Surface (inline in place of folder view)
    StyledRect {
        id: terminalCard

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: topHeader.bottom
        anchors.bottom: parent.bottom
        anchors.topMargin: Tokens.spacing.extraSmall
        anchors.leftMargin: Tokens.padding.medium
        anchors.rightMargin: Tokens.padding.medium
        anchors.bottomMargin: Tokens.padding.medium
        radius: Tokens.rounding.extraLarge
        color: Colours.tPalette.m3surfaceContainer
        clip: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Expandable Inline Find Bar
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: root.searchOpen ? Tokens.dp(50) : 0
                clip: true
                visible: height > 0.5 || root.searchOpen

                Behavior on Layout.preferredHeight {
                    Anim {
                        type: Anim.FastSpatial
                    }
                }

                Rectangle {
                    anchors.fill: parent
                    color: Colours.tPalette.m3surfaceContainerHigh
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
                        placeholderText: Tr.empty + Tr.tr("terminal_find_placeholder")
                        bg.color: Colours.tPalette.m3surfaceContainer
                        onTextChanged: termView.search(text)
                        Keys.onReturnPressed: termView.nextMatch()
                        Keys.onEnterPressed: termView.nextMatch()
                        Keys.onEscapePressed: root.closeSearch()
                    }

                    StyledText {
                        visible: findInput.text.length > 0
                        text: termView.searchMatchCount > 0
                            ? ((termView.searchCurrentIndex + 1) + " / " + termView.searchMatchCount)
                            : "0 / 0"
                        font: Tokens.font.label.small
                        color: termView.searchMatchCount > 0 ? Colours.palette.m3onSurfaceVariant : Colours.palette.m3error
                    }

                    IconButton {
                        icon: "keyboard_arrow_up"
                        type: IconButton.Text
                        isRound: true
                        padding: Tokens.dp(4)
                        disabled: termView.searchMatchCount === 0
                        onClicked: termView.prevMatch()
                    }

                    IconButton {
                        icon: "keyboard_arrow_down"
                        type: IconButton.Text
                        isRound: true
                        padding: Tokens.dp(4)
                        disabled: termView.searchMatchCount === 0
                        onClicked: termView.nextMatch()
                    }

                    IconButton {
                        icon: "close"
                        type: IconButton.Text
                        isRound: true
                        padding: Tokens.dp(4)
                        onClicked: root.closeSearch()
                    }
                }
            }

            // Terminal Canvas + Scrollback Indicator + Exit Pill
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                NestTerminalView {
                    id: termView

                    anchors.fill: parent
                    contentPadding: Math.round(Tokens.padding.large)
                    fontFamily: Tokens.font.mono.medium.family
                    fontSize: Math.max(9, Math.round(12 * Tokens.uiScale))
                    cursorStyle: "beam"
                    paletteMode: "auto"
                    bgColor: Colours.tPalette.m3surfaceContainer
                    fgColor: Colours.palette.m3onSurface
                    accentColor: Colours.palette.m3primary
                    selectionColor: Qt.alpha(Colours.palette.m3primary, 0.34)
                    matchColor: Qt.alpha(Colours.palette.m3tertiary, 0.28)
                    activeMatchColor: Qt.alpha(Colours.palette.m3tertiary, 0.62)

                    onCurrentDirChanged: root.currentDir = termView.currentDir
                    onSearchToggleRequested: root.toggleSearch()
                    onOpenUrlRequested: url => AppController.openUrlExternal(url)
                    onContextMenuRequested: (wx, wy) => root.contextMenuRequested(wx, wy, root.buildContextItems())
                    onExited: code => {
                        root.hasActiveSession = false;
                        root.exitCode = code;
                    }
                }

                Rectangle {
                    visible: termView.maxScrollOffset > 0
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    anchors.rightMargin: 6
                    anchors.topMargin: 10
                    anchors.bottomMargin: 10
                    width: 4
                    radius: 2
                    color: "transparent"

                    Rectangle {
                        readonly property real ratio: Math.min(1, 24.0 / (24.0 + termView.maxScrollOffset))
                        readonly property real thumbH: Math.max(24, parent.height * ratio)
                        readonly property real travel: Math.max(0, parent.height - thumbH)
                        readonly property real frac: termView.maxScrollOffset > 0
                            ? (1.0 - termView.scrollOffset / termView.maxScrollOffset) : 1.0

                        width: 4
                        height: thumbH
                        y: travel * frac
                        radius: 2
                        color: Qt.alpha(Colours.palette.m3onSurfaceVariant, 0.45)
                    }
                }

                StyledRect {
                    visible: termView.scrollOffset > 0
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.margins: Tokens.padding.medium
                    implicitWidth: scrollBotRow.implicitWidth + Tokens.padding.medium * 2
                    implicitHeight: Tokens.dp(32)
                    radius: Tokens.rounding.full
                    color: Colours.palette.m3primaryContainer

                    RowLayout {
                        id: scrollBotRow

                        anchors.centerIn: parent
                        spacing: Tokens.spacing.extraSmall

                        MaterialIcon {
                            text: "arrow_downward"
                            fontStyle: Tokens.font.icon.small
                            color: Colours.palette.m3onPrimaryContainer
                        }

                        StyledText {
                            text: String(termView.scrollOffset)
                            font: Tokens.font.label.small
                            color: Colours.palette.m3onPrimaryContainer
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: termView.scrollToBottom()
                    }
                }

                StyledRect {
                    visible: !root.hasActiveSession
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: Tokens.padding.medium
                    implicitWidth: exitRow.implicitWidth + Tokens.padding.large * 2
                    implicitHeight: Tokens.dp(42)
                    radius: Tokens.rounding.full
                    color: Colours.tPalette.m3surfaceContainerHigh

                    RowLayout {
                        id: exitRow

                        anchors.centerIn: parent
                        spacing: Tokens.spacing.small

                        StyledText {
                            text: Tr.empty + Tr.tr("terminal_session_exited") + " (" + root.exitCode + ")"
                            font: Tokens.font.body.small
                            color: Colours.palette.m3onSurface
                        }

                        IconTextButton {
                            text: Tr.empty + Tr.tr("terminal_restart")
                            icon: "refresh"
                            type: IconTextButton.Filled
                            isRound: true
                            onClicked: {
                                root.hasActiveSession = true;
                                termView.restart();
                                termView.forceActiveFocus();
                            }
                        }
                    }
                }
            }
        }
    }
}
