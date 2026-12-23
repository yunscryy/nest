pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nest.Core
import Nest.Components

ColumnLayout {
    id: root

    property string currentPage: "home"
    property string subPage: ""
    property var navSections: []
    property var searchIndex: []

    signal selectSectionRequested(string sectionId, string subPageId)

    readonly property var searchResults: {
        const _lang = Tr.empty;
        const q = searchBar.text.trim().toLowerCase();
        if (q.length === 0)
            return [];
        const list = root.searchIndex || [];
        const out = [];
        for (let i = 0; i < list.length; ++i) {
            const it = list[i];
            const t = Tr.tr(it.titleKey);
            const s = Tr.tr(it.subKey);
            if (t.toLowerCase().indexOf(q) >= 0 || s.toLowerCase().indexOf(q) >= 0)
                out.push({ page: it.page, sub: it.sub, icon: it.icon, title: t, subtext: s });
        }
        return out;
    }

    function clearSearch(): void {
        searchBar.text = "";
    }

    spacing: Tokens.spacing.small

    // Compact Nest-style SearchBar
    SearchBar {
        id: searchBar

        Layout.fillWidth: true
        implicitHeight: Tokens.dp(38)
        autoHeight: false
        topPadding: 0
        bottomPadding: 0
        leftPadding: searchIcon.implicitWidth + searchIcon.anchors.leftMargin + Tokens.spacing.small
        rightPadding: clearIcon.width + clearIcon.anchors.rightMargin + Tokens.spacing.small
        font: Tokens.font.body.small

        placeholderText: Tr.empty + Tr.tr("settings_search_placeholder")
        bg.color: Colours.ui.addressBg
        bg.border.width: 1
        bg.border.color: activeFocus ? Colours.palette.m3primary : Colours.palette.m3outlineVariant
        searchIcon.fontStyle: Tokens.font.icon.medium
        searchIcon.anchors.leftMargin: Tokens.dp(10)
        clearIcon.font: Tokens.font.icon.small
        clearIcon.padding: Tokens.padding.extraSmall

        Behavior on bg.border.color {
            CAnim {}
        }
    }

    // Section list OR live search results
    Item {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.topMargin: -Tokens.padding.extraSmall
        Layout.bottomMargin: -Tokens.padding.small

        VerticalFadeFlickable {
            id: navList

            anchors.fill: parent
            visible: searchBar.text.trim().length === 0
            topMargin: Tokens.padding.small
            bottomMargin: Tokens.padding.small
            contentWidth: width
            contentHeight: navCol.implicitHeight

            TapHandler {
                onTapped: navList.focus = true
            }

            SmoothWheelHandler {
                flickable: navList
                stepPx: 120
            }

            ColumnLayout {
                id: navCol

                anchors.left: parent.left
                anchors.right: parent.right
                spacing: Tokens.spacing.extraSmall

                Repeater {
                    model: root.navSections

                    delegate: StyledRect {
                        id: navCard

                        required property int index
                        required property var modelData

                        readonly property bool isCurrent: root.currentPage === String(modelData.id)
                        readonly property int cat: Number(modelData.cat)
                        readonly property bool isCatStart: index === 0 || Number(root.navSections[index - 1].cat) !== cat
                        readonly property bool isCatEnd: index === root.navSections.length - 1 || Number(root.navSections[index + 1].cat) !== cat

                        Layout.fillWidth: true
                        Layout.topMargin: (index !== 0 && isCatStart) ? Tokens.spacing.small : 0
                        implicitHeight: Tokens.dp(50)

                        color: isCurrent
                            ? Colours.ui.sidebarCardSelectedBg
                            : Colours.ui.sidebarCardBg

                        topLeftRadius: stateLayer.pressed ? Tokens.rounding.medium
                            : isCurrent ? Tokens.rounding.extraLarge
                            : isCatStart ? Tokens.rounding.extraLarge : Tokens.rounding.extraSmall
                        topRightRadius: topLeftRadius
                        bottomLeftRadius: stateLayer.pressed ? Tokens.rounding.medium
                            : isCurrent ? Tokens.rounding.extraLarge
                            : isCatEnd ? Tokens.rounding.extraLarge : Tokens.rounding.extraSmall
                        bottomRightRadius: bottomLeftRadius

                        Behavior on topLeftRadius { Anim { type: Anim.DefaultEffects } }
                        Behavior on topRightRadius { Anim { type: Anim.DefaultEffects } }
                        Behavior on bottomLeftRadius { Anim { type: Anim.DefaultEffects } }
                        Behavior on bottomRightRadius { Anim { type: Anim.DefaultEffects } }
                        Behavior on color { CAnim {} }

                        StateLayer {
                            id: stateLayer

                            anchors.fill: parent
                            topLeftRadius: parent.topLeftRadius
                            topRightRadius: parent.topRightRadius
                            bottomLeftRadius: parent.bottomLeftRadius
                            bottomRightRadius: parent.bottomRightRadius
                            color: navCard.isCurrent ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface
                            onClicked: root.selectSectionRequested(String(navCard.modelData.id), "")
                        }

                        RowLayout {
                            id: navCardRow

                            anchors.fill: parent
                            anchors.leftMargin: Tokens.padding.small
                            anchors.rightMargin: Tokens.padding.medium
                            anchors.topMargin: Tokens.padding.extraSmall
                            anchors.bottomMargin: Tokens.padding.extraSmall
                            spacing: Tokens.spacing.medium

                            StyledRect {
                                Layout.alignment: Qt.AlignVCenter
                                implicitWidth: Tokens.dp(32)
                                implicitHeight: Tokens.dp(32)
                                radius: Tokens.rounding.full
                                color: navCard.isCurrent
                                    ? Colours.ui.sidebarIconSelectedBg
                                    : (navCard.cat === 0 ? Colours.ui.settingsCat0Bg : (navCard.cat === 1 ? Colours.ui.settingsCat1Bg : Colours.ui.settingsCat2Bg))

                                Behavior on color { CAnim {} }

                                MaterialIcon {
                                    anchors.centerIn: parent
                                    text: String(navCard.modelData.icon || "settings")
                                    color: navCard.isCurrent
                                        ? Colours.ui.sidebarIconSelectedFg
                                        : (navCard.cat === 0 ? Colours.ui.settingsCat0Fg : (navCard.cat === 1 ? Colours.ui.settingsCat1Fg : Colours.ui.settingsCat2Fg))
                                    fontStyle: Tokens.font.icon.builders.medium.weight(Font.Medium).build()
                                    grade: 25
                                    fill: 1
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.alignment: Qt.AlignVCenter
                                spacing: 0

                                StyledText {
                                    Layout.fillWidth: true
                                    text: Tr.empty + Tr.tr(String(navCard.modelData.titleKey))
                                    font: Tokens.font.body.small
                                    color: navCard.isCurrent ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface
                                    elide: Text.ElideRight
                                }

                                StyledText {
                                    Layout.fillWidth: true
                                    text: Tr.empty + Tr.tr(String(navCard.modelData.subKey))
                                    color: Colours.palette.m3onSurfaceVariant
                                    font: Tokens.font.label.small
                                    elide: Text.ElideRight
                                }
                            }
                        }
                    }
                }
            }
        }

        VerticalFadeFlickable {
            id: searchList

            anchors.fill: parent
            visible: searchBar.text.trim().length > 0
            topMargin: Tokens.padding.small
            bottomMargin: Tokens.padding.small
            contentWidth: width
            contentHeight: searchCol.implicitHeight

            SmoothWheelHandler {
                flickable: searchList
                stepPx: 120
            }

            ColumnLayout {
                id: searchCol

                anchors.left: parent.left
                anchors.right: parent.right
                spacing: Tokens.spacing.extraSmall

                Repeater {
                    model: root.searchResults

                    delegate: RowButton {
                        required property int index
                        required property var modelData

                        first: index === 0
                        last: index === root.searchResults.length - 1
                        icon: String(modelData.icon || "tune")
                        text: String(modelData.title || "")
                        subtext: String(modelData.subtext || "")
                        color: Colours.ui.sidebarCardBg
                        onClicked: {
                            root.selectSectionRequested(String(modelData.page), String(modelData.sub || ""));
                            searchBar.text = "";
                        }
                    }
                }

                StyledText {
                    visible: root.searchResults.length === 0
                    Layout.fillWidth: true
                    Layout.topMargin: Tokens.padding.extraLarge
                    horizontalAlignment: Text.AlignHCenter
                    text: Tr.empty + Tr.tr("settings_search_empty")
                    font: Tokens.font.body.small
                    color: Colours.palette.m3outline
                    wrapMode: Text.WordWrap
                }
            }
        }
    }
}
