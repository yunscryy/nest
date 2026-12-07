import QtQuick
import Nest.Core

LoadingShape {
    id: root

    property list<int> shapes: containsIcon
        ? [LoadingShape.SoftBurst, LoadingShape.Cookie9Sided, LoadingShape.Pill, LoadingShape.Sunny, LoadingShape.Cookie4Sided, LoadingShape.Oval]
        : [LoadingShape.SoftBurst, LoadingShape.Cookie9Sided, LoadingShape.Pentagon, LoadingShape.Pill, LoadingShape.Sunny, LoadingShape.Cookie4Sided, LoadingShape.Oval]

    property int shapeIndex: 0
    property real cRotation: 0
    property real lRotation: 0
    property real thisLRotation: 0
    property bool containsIcon: false

    property bool animated: true
    property int morphAnimRotation: 60
    property real morphScale: 0.14
    property alias rotateAnimDuration: rotateAnim.duration

    property real stiffness: 180
    property real dampingRatio: 0.6
    property real visibilityThreshold: 0.075

    readonly property real springDuration: {
        const wn = Math.sqrt(stiffness);
        const r = -dampingRatio * wn;
        const c = 1 / Math.sqrt(1 - dampingRatio * dampingRatio);
        return Math.log(visibilityThreshold / c) / r;
    }
    readonly property real springMaxVelocity: {
        const wn = Math.sqrt(stiffness);
        const z = dampingRatio;
        const factor = Math.exp(-z * Math.acos(z) / Math.sqrt(1 - z * z));
        return wn * factor;
    }
    property bool springSettled: true
    property real _elapsedSec: 0

    function spring(t: real): var {
        const wn = Math.sqrt(stiffness);
        const za = dampingRatio * wn;

        const wd = wn * Math.sqrt(1 - dampingRatio * dampingRatio);
        const r = za / wd;
        const pos = 1 - Math.exp(-za * t) * (Math.cos(wd * t) + r * Math.sin(wd * t));
        const vel = Math.exp(-za * t) * (wn * wn / wd) * Math.sin(wd * t);

        return [pos, vel];
    }

    property real implicitSize: 38
    implicitWidth: implicitSize
    implicitHeight: implicitSize
    color: Colours.palette.m3primary
    toShape: shapes[0]
    rotation: root.cRotation + root.lRotation + root.thisLRotation

    FrameAnimation {
        running: root.animated && !root.springSettled

        onTriggered: {
            root._elapsedSec += frameTime;
            const t = root._elapsedSec;
            if (t >= root.springDuration) {
                root.morphProgress = 1;
                root.thisLRotation = root.morphAnimRotation;
                root.scale = 1;
                root.springSettled = true;
            } else {
                const res = root.spring(t);
                const pos = res[0];
                const vel = res[1];
                root.morphProgress = Math.min(1, pos);
                root.thisLRotation = pos * root.morphAnimRotation;
                root.scale = 1 + vel * root.morphScale / root.springMaxVelocity;
            }
        }
    }

    Timer {
        interval: 650
        repeat: true
        triggeredOnStart: true
        running: root.animated

        onTriggered: {
            root.fromShape = root.toShape;
            root.shapeIndex = (root.shapeIndex + 1) % root.shapes.length;
            root.toShape = root.shapes[root.shapeIndex];
            root.morphProgress = 0;
            root.lRotation = (root.lRotation + root.thisLRotation) % 360;
            root.thisLRotation = 0;
            root._elapsedSec = 0;
            root.springSettled = false;
        }
    }

    RotationAnimation on cRotation {
        id: rotateAnim

        running: root.animated
        from: 0
        to: 360
        easing.type: Easing.Linear
        loops: Animation.Infinite
        duration: 4666
    }

    Behavior on color {
        CAnim {}
    }
}
