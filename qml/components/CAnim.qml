import QtQuick
import Nest.Core

ColorAnimation {
    duration: Tokens.animationsEnabled ? Tokens.anim.durations.expressiveSlowEffects : 0
    easing: Tokens.anim.expressiveSlowEffects
}
