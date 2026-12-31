import QtQuick
import QtTest
import "../qml" as Game

TestCase {
    name: "CameraSpring"

    Game.CameraSpring {
        id: spring
        enabled: true
        target: 37
    }

    function init() {
        spring.enabled = true
        spring.target = 37
        spring.complete()
    }

    function test_frameRate() {
        spring.target = 84
        verify(spring.running)
        for (let i = 0; i < 6; ++i)
            spring.advance(1 / 30)
        const at30 = spring.value
        verify(at30 > 78 && at30 < 84)

        init()
        spring.target = 84
        for (let i = 0; i < 24; ++i)
            spring.advance(1 / 120)
        fuzzyCompare(spring.value, at30, 0.00001)
        spring.advance(0.5)
        compare(spring.value, 84)
        verify(!spring.running)
    }

    function test_glide() {
        spring.coast(240, -22, 40)
        compare(spring.target, 40)
        spring.advance(0.04)
        verify(spring.value > 37 && spring.value < 40)
        spring.advance(0.5)
        compare(spring.value, 40)
        spring.coast(-150, -22, 86)
        verify(spring.target < 40)
        spring.complete()
        verify(!spring.running)
    }

    function test_reducedMotion() {
        spring.target = 60
        spring.advance(0.05)
        spring.enabled = false
        compare(spring.value, 60)
        spring.target = -22
        compare(spring.value, -22)
        verify(!spring.running)
    }
}
