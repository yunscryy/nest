pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nest.Core

ConnectedRect {
    id: root

    property alias icon: iconLabel.text
    property alias text: label.text
    property alias subtext: subLabel.text
    property string trailingIcon
    property alias disabled: stateLayer.disabled
    property string iconUrl
    property bool compact: false

    readonly property alias iconLabel: iconLabel
    readonly property alias label: label
    readonly property alias subLabel: subLabel

    signal clicked(event: MouseEvent)

    readonly property real minTwoLineHeight: _titleMetrics.height + _subMetrics.height

    FontMetrics { id: _titleMetrics; font: Tokens.font.body.small }
    FontMetrics { id: _subMetrics; font: Tokens.font.label.small }

    Layout.fillWidth: true
    implicitHeight: (root.compact ? row.implicitHeight : Math.max(row.implicitHeight, minTwoLineHeight)) + Tokens.padding.medium * 2

    StateLayer {
        id: stateLayer

        onClicked: e => root.clicked(e)
    }

    RowLayout {
        id: row

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.margins: Tokens.padding.large

        spacing: Tokens.spacing.medium
        opacity: root.disabled ? 0.5 : 1

        Behavior on opacity {
            Anim {}
        }

        Image {
            visible: root.iconUrl.length > 0
            source: root.iconUrl
            sourceSize.width: 24
            sourceSize.height: 24
            Layout.preferredWidth: 24
            Layout.preferredHeight: 24
            fillMode: Image.PreserveAspectFit
        }

        MaterialIcon {
            id: iconLabel

            visible: root.iconUrl.length === 0 && text.length > 0
            color: Colours.palette.m3onSurfaceVariant
            fontStyle: root.compact ? Tokens.font.icon.small : Tokens.font.icon.medium
            fill: 1
        }

        Column {
            id: column

            Layout.fillWidth: true
            spacing: 0

            StyledText {
                id: label

                anchors.left: parent.left
                anchors.right: parent.right

                font: Tokens.font.body.small
                elide: Text.ElideRight
            }

            StyledText {
                id: subLabel

                anchors.left: parent.left
                anchors.right: parent.right

                visible: text.length > 0
                color: Colours.palette.m3outline
                font: Tokens.font.label.small
                elide: Text.ElideRight
            }
        }

        Loader {
            asynchronous: true
            active: root.trailingIcon.length > 0
            visible: active

            sourceComponent: MaterialIcon {
                text: root.trailingIcon
                color: Colours.palette.m3onSurfaceVariant
                fontStyle: root.compact ? Tokens.font.icon.small : Tokens.font.icon.medium
            }
        }
    }
}
