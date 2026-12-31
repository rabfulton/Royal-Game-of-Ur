import QtQuick

// Exact solution of a critically damped spring, independent of render rate.
QtObject {
    required property real target
    required property bool enabled
    property real frequency: 21
    property real value: target
    property real velocity: 0
    readonly property bool running: value !== target || velocity !== 0

    Component.onCompleted: complete()
    onEnabledChanged: {
        if (!enabled)
            complete()
    }
    onTargetChanged: {
        if (!enabled)
            complete()
    }

    function complete() {
        velocity = 0
        value = target
    }

    function advance(seconds: real) {
        if (!running)
            return
        const error = value - target
        const slope = velocity + frequency * error
        const decay = Math.exp(-frequency * seconds)
        const offset = (error + slope * seconds) * decay
        // Stop at the target even when a second input reverses the direction.
        if (Math.abs(offset) < 0.015 || offset * error <= 0) {
            complete()
            return
        }
        velocity = (velocity - frequency * slope * seconds) * decay
        value = target + offset
    }

    // Start with the release velocity and let it decay to rest at the new target.
    function coast(speed: real, minimum: real, maximum: real) {
        target = Math.max(minimum, Math.min(maximum, value + speed / frequency))
        velocity = (target - value) * frequency
    }
}
