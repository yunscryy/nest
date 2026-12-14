import QtQuick
import Nest.Core

StyledText {
    property real fill: 0
    property int grade: Colours.light ? 0 : -25
    property font fontStyle: Tokens.font.icon.small

    readonly property bool useFilledFont: fill >= 0.5
        && Tokens.font.icon.filledFamily.length > 0
        && Tokens.font.icon.filledFamily !== Tokens.font.icon.family

    renderType: Text.NativeRendering
    horizontalAlignment: Text.AlignHCenter
    verticalAlignment: Text.AlignVCenter
    font: useFilledFont
        ? Tokens.font.icon.size(fontStyle.pointSize).family(Tokens.font.icon.filledFamily).build()
        : Tokens.font.icon.size(fontStyle.pointSize).weight(fontStyle.weight).vaxes(fontStyle.variableAxes).fill(fill).grade(grade).build()
}
