import QtQuick
import QtQuick.Effects
import Nest.Core

RectangularShadow {
    property int level: 1
    property real dp: [0, 1, 3, 6, 8, 12][Math.max(0, Math.min(5, level))]

    color: Qt.alpha(Colours.palette.m3shadow, 0.7)
    blur: (dp * 5) ** 0.7
    spread: -dp * 0.3 + (dp * 0.1) ** 2
    offset.y: dp / 2

    Behavior on dp {
        Anim {
            type: Anim.SlowEffects
        }
    }
}
