pragma ComponentBehavior: Bound
import QtQuick
import QtQuick3D

// Natural unstained weathered cedar table + foreground setting props.
// Distant Mesopotamian architecture and atmosphere are rendered via 360-degree Nano Banana
// equirectangular panoramas in SceneEnvironment.lightProbe/SkyBox for photorealism and IBL.
// environmentSetting: 0 = Courtyard, 1 = River Terrace, 2 = Dusk Workshop, 3 = Lamplit Room, 4 = Museum
Node {
    id: envRoot

    required property int environmentSetting
    required property bool reducedMotion

    readonly property bool isDusk: environmentSetting === 2
    readonly property bool isLamplit: environmentSetting === 3
    readonly property bool isMuseum: environmentSetting === 4

    PrincipledMaterial {
        id: matWeatheredTable
        baseColor: envRoot.isMuseum ? "#6e655c" : "#f7ecde"
        baseColorMap: Texture {
            source: "qrc:/textures/Table_albedo.png"
            scaleU: 1.4
            scaleV: 1.15
            generateMipmaps: true
            mipFilter: Texture.Linear
        }
        normalMap: Texture {
            source: "qrc:/textures/Table_normal.png"
            scaleU: 1.4
            scaleV: 1.15
            generateMipmaps: true
            mipFilter: Texture.Linear
        }
        normalStrength: envRoot.isMuseum ? 0.30 : 0.88
        roughnessMap: Texture {
            source: "qrc:/textures/Table_roughness.png"
            scaleU: 1.4
            scaleV: 1.15
            generateMipmaps: true
            mipFilter: Texture.Linear
        }
        roughness: 1.0
        specularAmount: 0.28
    }

    PrincipledMaterial {
        id: matTimberFrame
        baseColor: "#bfa381"
        baseColorMap: Texture {
            source: "qrc:/textures/Table_albedo.png"
            scaleU: 2.0
            scaleV: 2.0
            generateMipmaps: true
            mipFilter: Texture.Linear
        }
        roughness: 0.80
    }

    PrincipledMaterial {
        id: matTerracotta
        baseColor: "#a85c3a"
        roughness: 0.78
    }

    PrincipledMaterial {
        id: matCopper
        baseColor: "#b87444"
        metalness: 0.82
        roughness: 0.36
    }

    // --- Natural Unstained Weathered Cedar Tabletop (castsShadows: false prevents table shadow acne!) ---
    Node {
        id: weatheredTable

        // Main planked slab with top surface flush at Y = 0.0 mm.
        Model {
            source: "#Cube"
            position: Qt.vector3d(0, -18, 0)
            scale: envRoot.isMuseum ? Qt.vector3d(14.0, 0.36, 10.0) : Qt.vector3d(8.6, 0.36, 5.6)
            castsShadows: false
            receivesShadows: true
            materials: [matWeatheredTable]
        }

        // Recessed timber apron beneath the planks.
        Model {
            visible: !envRoot.isMuseum
            source: "#Cube"
            position: Qt.vector3d(0, -54, 0)
            scale: Qt.vector3d(7.7, 0.40, 4.7)
            castsShadows: false
            receivesShadows: false
            materials: [matTimberFrame]
        }

        // Four hand-hewn cedar legs (kept out of shadow casters so the tabletop shadow frustum stays tight).
        Repeater3D {
            model: envRoot.isMuseum ? [] : [
                { x: -345, z: -195 },
                { x: 345, z: -195 },
                { x: -345, z: 195 },
                { x: 345, z: 195 }
            ]
            delegate: Model {
                required property var modelData
                source: "#Cube"
                position: Qt.vector3d(modelData.x, -365, modelData.z)
                scale: Qt.vector3d(0.56, 6.4, 0.56)
                castsShadows: false
                receivesShadows: false
                materials: [matTimberFrame]
            }
        }
    }

    // --- Workshop at Dusk: Uncut Shell Blanks, Raw Lapis & Copper Burin on the Table Corner ---
    Node {
        visible: envRoot.isDusk
        position: Qt.vector3d(-255, 0, -145)

        Model {
            source: "#Cube"
            position: Qt.vector3d(0, 2.2, 0)
            eulerRotation.y: 18
            scale: Qt.vector3d(0.38, 0.045, 0.30)
            castsShadows: true
            materials: PrincipledMaterial {
                baseColorMap: Texture { source: "qrc:/textures/Rivershell_worn.png" }
                normalMap: Texture { source: "qrc:/textures/Rivershell_normal.png" }
                normalStrength: 0.6
                roughness: 0.36
            }
        }
        Model {
            source: "#Cube"
            position: Qt.vector3d(28, 1.8, 18)
            eulerRotation.y: -26
            scale: Qt.vector3d(0.24, 0.036, 0.22)
            castsShadows: true
            materials: PrincipledMaterial {
                baseColorMap: Texture { source: "qrc:/textures/Rivershell_worn.png" }
                roughness: 0.38
            }
        }
        Model {
            source: "#Sphere"
            position: Qt.vector3d(-34, 6.5, 22)
            scale: Qt.vector3d(0.18, 0.13, 0.15)
            castsShadows: true
            materials: PrincipledMaterial {
                baseColorMap: Texture { source: "qrc:/textures/Lapis_worn.png" }
                normalMap: Texture { source: "qrc:/textures/Lapis_normal.png" }
                normalStrength: 0.6
                roughness: 0.32
            }
        }
        Model {
            source: "#Cylinder"
            position: Qt.vector3d(16, 2.4, -26)
            eulerRotation: Qt.vector3d(0, 32, 90)
            scale: Qt.vector3d(0.035, 1.05, 0.035)
            castsShadows: true
            materials: [matCopper]
        }
    }

    // --- Lamplit Room: Sculpted Terracotta Saucer Oil Lamp & Flickering Warm Pool Light ---
    Node {
        visible: envRoot.isLamplit
        position: Qt.vector3d(-245, 0, -135)

        Model {
            source: "#Cylinder"
            position: Qt.vector3d(0, 7, 0)
            scale: Qt.vector3d(0.46, 0.14, 0.40)
            castsShadows: true
            materials: [matTerracotta]
        }
        Model {
            source: "#Sphere"
            position: Qt.vector3d(16, 15, 6)
            scale: Qt.vector3d(0.09, 0.16, 0.09)
            materials: PrincipledMaterial {
                baseColor: "#ffcf73"
                emissiveFactor: Qt.vector3d(3.2, 1.85, 0.55)
                lighting: PrincipledMaterial.NoLighting
            }
        }

        PointLight {
            position: Qt.vector3d(16, 48, 8)
            color: "#ffa64d"
            brightness: 15.0
            constantFade: 1.0
            linearFade: 0.004
            quadraticFade: 0.000018
            castsShadow: false

            SequentialAnimation on brightness {
                running: envRoot.isLamplit && !envRoot.reducedMotion
                loops: Animation.Infinite
                NumberAnimation { from: 14.2; to: 16.4; duration: 420; easing.type: Easing.InOutSine }
                NumberAnimation { from: 16.4; to: 13.6; duration: 310; easing.type: Easing.InOutSine }
                NumberAnimation { from: 13.6; to: 15.8; duration: 540; easing.type: Easing.InOutSine }
                NumberAnimation { from: 15.8; to: 14.2; duration: 380; easing.type: Easing.InOutSine }
            }
        }
    }
}
