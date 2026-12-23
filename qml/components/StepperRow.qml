pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nest.Core

ConnectedRect {
    id: root

    property alias label: label.text
    property string subtext
    property int value: 0
    property int from: 0
    property int to: 100
    property int stepSize: 1
    property string suffix: ""
    property bool showReset: false

    signal moved(real value)
    signal reset()

    readonly property real minTwoLineHeight: _titleMetrics.height + _subMetrics.height

    FontMetrics { id: _titleMetrics; font: Tokens.font.body.small }
    FontMetrics { id: _subMetrics; font: Tokens.font.label.small }

    Layout.fillWidth: true
    implicitHeight: Math.max(rowLayout.implicitHeight, minTwoLineHeight) + rowLayout.anchors.margins * 2

    RowLayout {
        id: rowLayout

        anchors.fill: parent
        anchors.margins: Tokens.padding.medium
        anchors.leftMargin: Tokens.padding.large
        anchors.rightMargin: Tokens.padding.large
        spacing: Tokens.spacing.medium

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0

            RowLayout {
                Layout.fillWidth: true
                spacing: Tokens.spacing.extraSmall

                StyledText {
                    id: label

                    font: Tokens.font.body.small
                    elide: Text.ElideRight
                }

                IconButton {
                    icon: "restart_alt"
                    type: IconButton.Text
                    font: Tokens.font.icon.small
                    visible: root.showReset
                    onClicked: root.reset()
                }

                Item {
                    Layout.fillWidth: true
                }
            }

            StyledText {
                Layout.fillWidth: true
                visible: root.subtext.length > 0
                text: root.subtext
                color: Colours.palette.m3outline
                font: Tokens.font.label.small
                elide: Text.ElideRight
            }
        }

        StyledSpinBox {
            id: spinBox

            from: root.from
            to: root.to
            stepSize: root.stepSize
            suffix: root.suffix
            cLayer: 2
            onValueModified: root.moved(spinBox.value)

            Binding {
                target: spinBox
                property: "value"
                value: root.value
            }
        }
    }
}
