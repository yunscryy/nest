import QtQuick
import QtQuick.Templates
import Nest.Core

SpinBox {
    id: root

    property string suffix: ""
    property int repeatRate: 400
    property int repeatDecay: 50
    property int cLayer: 1

    function increase(): void {
        const nextVal = Math.min(to, value + stepSize);
        if (nextVal !== value) {
            value = nextVal;
            valueModified();
        }
    }

    function decrease(): void {
        const nextVal = Math.max(from, value - stepSize);
        if (nextVal !== value) {
            value = nextVal;
            valueModified();
        }
    }

    editable: true
    spacing: Tokens.spacing.small

    textFromValue: (v, locale) => Math.round(v) + root.suffix
    valueFromText: (t, locale) => {
        const cleaned = t.replace(/[^\d-]/g, "");
        const n = parseInt(cleaned, 10);
        if (isNaN(n))
            return root.value;
        const clamped = Math.max(root.from, Math.min(root.to, n));
        return root.stepSize > 0
            ? Math.round((clamped - root.from) / root.stepSize) * root.stepSize + root.from
            : clamped;
    }

    implicitWidth: contentItem.implicitWidth + leftPadding + rightPadding
    implicitHeight: Math.max(upButton.implicitHeight, downButton.implicitHeight, contentItem.implicitHeight) + topPadding + bottomPadding

    leftPadding: downButton.implicitWidth + Tokens.spacing.extraSmall / 2
    rightPadding: upButton.implicitWidth + Tokens.spacing.extraSmall / 2

    down.indicator: Item {
        visible: false
    }

    up.indicator: Item {
        visible: false
    }

    contentItem: TextFieldBase {
        text: root.textFromValue(root.value, root.locale)

        readOnly: !root.editable
        validator: root.validator
        inputMethodHints: Qt.ImhFormattedNumbersOnly

        leftPadding: Tokens.padding.medium
        rightPadding: Tokens.padding.medium

        implicitWidth: Tokens.dp(68)
        horizontalAlignment: TextField.AlignHCenter

        onAccepted: {
            const parsed = root.valueFromText(text, root.locale);
            if (parsed !== root.value) {
                root.value = parsed;
                root.valueModified();
            } else {
                text = root.textFromValue(root.value, root.locale);
            }
        }

        background: StyledRect {
            radius: Tokens.rounding.extraSmall
            color: Colours.layer(Colours.palette.m3surfaceContainerHighest, root.cLayer)
        }
    }

    IconButton {
        id: downButton

        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter

        topRightRadius: pressed ? Tokens.rounding.small : Tokens.rounding.extraSmall
        bottomRightRadius: pressed ? Tokens.rounding.small : Tokens.rounding.extraSmall

        icon: "remove"
        disabledColour: Qt.alpha(Colours.palette.m3surfaceContainerHighest, 0.4)
        color: disabled ? disabledColour : Colours.layer(Colours.palette.m3surfaceContainerHighest, root.cLayer)
        type: IconButton.Text
        padding: Tokens.padding.extraSmall
        isRound: true
        label.anchors.horizontalCenterOffset: pressed ? 0 : 2
        disabled: !root.enabled || root.value <= root.from
        onClicked: root.decrease()

        Behavior on topRightRadius {
            Anim {
                type: Anim.DefaultEffects
            }
        }

        Behavior on bottomRightRadius {
            Anim {
                type: Anim.DefaultEffects
            }
        }

        Behavior on label.anchors.horizontalCenterOffset {
            Anim {
                type: Anim.DefaultEffects
            }
        }
    }

    IconButton {
        id: upButton

        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter

        topLeftRadius: pressed ? Tokens.rounding.small : Tokens.rounding.extraSmall
        bottomLeftRadius: pressed ? Tokens.rounding.small : Tokens.rounding.extraSmall

        icon: "add"
        disabledColour: Qt.alpha(Colours.palette.m3surfaceContainerHighest, 0.4)
        color: disabled ? disabledColour : Colours.layer(Colours.palette.m3surfaceContainerHighest, root.cLayer)
        type: IconButton.Text
        padding: Tokens.padding.extraSmall
        isRound: true
        label.anchors.horizontalCenterOffset: pressed ? 0 : -2
        disabled: !root.enabled || root.value >= root.to
        onClicked: root.increase()

        Behavior on topLeftRadius {
            Anim {
                type: Anim.DefaultEffects
            }
        }

        Behavior on bottomLeftRadius {
            Anim {
                type: Anim.DefaultEffects
            }
        }

        Behavior on label.anchors.horizontalCenterOffset {
            Anim {
                type: Anim.DefaultEffects
            }
        }
    }

    Timer {
        id: repeatTimer

        running: upButton.pressed || downButton.pressed
        onRunningChanged: {
            if (!running)
                interval = root.repeatRate;
        }

        interval: root.repeatRate
        repeat: true
        triggeredOnStart: false
        onTriggered: {
            if (upButton.pressed)
                root.increase();
            else if (downButton.pressed)
                root.decrease();
            if (interval > root.repeatDecay)
                interval -= root.repeatDecay;
        }
    }
}
