pragma ComponentBehavior: Bound
import QtQuick
import QtQuick3D
import RoyalGameOfUr

// Table and foreground props. BoardScene renders the distant panorama.
Node {
    id: envRoot

    required property var preset
    required property bool reducedMotion
    property bool highRelief: true
    property bool lowQuality: false
    property real lightExposure: 1.0

    readonly property bool isCourtyard: preset.panorama === "courtyard"
    readonly property bool isDusk: preset.panorama === "dusk"
    readonly property bool isLamplit: preset.panorama === "lamplit"
    readonly property bool isMuseum: !preset.panorama

    Texture {
        id: tableAlbedoTex
        source: "qrc:/textures/Table_albedo.png"
        generateMipmaps: true
        mipFilter: Texture.Linear
    }
    Texture {
        id: tableNormalTex
        source: "qrc:/textures/Table_normal.png"
        generateMipmaps: true
        mipFilter: Texture.Linear
    }
    Texture {
        id: tableRoughnessTex
        source: "qrc:/textures/Table_roughness.png"
        generateMipmaps: true
        mipFilter: Texture.Linear
    }
    Texture {
        id: tableHeightTex
        source: envRoot.highRelief ? "qrc:/textures/Table_height.png" : ""
        generateMipmaps: true
        mipFilter: Texture.Linear
    }

    PrincipledMaterial {
        id: matWeatheredTable
        baseColor: envRoot.preset.tableTint
        baseColorMap: tableAlbedoTex
        normalMap: tableNormalTex
        normalStrength: envRoot.preset.tableRelief
        roughnessMap: tableRoughnessTex
        roughness: 1.0
        heightMap: envRoot.highRelief ? tableHeightTex : null
        heightAmount: envRoot.highRelief ? 0.0022 : 0.0
        minHeightMapSamples: 6
        maxHeightMapSamples: 16
        specularAmount: 0.34
    }

    PrincipledMaterial {
        id: matTimberFrame
        baseColor: "#bfa381"
        baseColorMap: tableAlbedoTex
        normalMap: tableNormalTex
        normalStrength: envRoot.preset.tableRelief * 0.72
        roughnessMap: tableRoughnessTex
        roughness: 1.0
        specularAmount: 0.28
    }

    component Surface: PrincipledMaterial {
        id: parentMaterial
        required property string image
        baseColorMap: Texture {
            source: "qrc:/textures/" + parentMaterial.image + ".png"
            generateMipmaps: true
            mipFilter: Texture.Linear
        }
        roughness: 0.78
    }

    Surface {
        id: matTerracotta
        image: "Clay"
        baseColor: "#df9b6e"
        normalMap: Texture {
            source: "qrc:/textures/Clay_normal.png"
            generateMipmaps: true
            mipFilter: Texture.Linear
        }
        normalStrength: 0.58
    }
    Surface { id: slip; image: "Clay"; baseColor: "#813f2d" }
    Surface { id: cord; image: "Clay"; baseColor: "#dfc393" }
    Surface { id: handle; image: "Table_albedo"; baseColor: "#b67c50"; roughness: 0.54 }

    PrincipledMaterial {
        id: matCopper
        baseColor: "#b87444"
        metalness: 0.82
        roughness: 0.36
    }

    PrincipledMaterial {
        id: endGrain
        baseColor: envRoot.preset.tableTint
        baseColorMap: Texture {
            source: "qrc:/textures/Endgrain.png"
            generateMipmaps: true
            mipFilter: Texture.Linear
        }
        roughness: 0.78
    }

    Model {
        visible: !envRoot.isMuseum
        castsShadows: false
        geometry: SetGeometry { asset: "Table" }
        materials: [endGrain, matWeatheredTable, matTimberFrame]
    }

    Model {
        visible: envRoot.isMuseum
        castsShadows: false
        geometry: SetGeometry { asset: "Plinth" }
        materials: [
            PrincipledMaterial { baseColor: "#625e59"; roughness: 0.86 },
            PrincipledMaterial { baseColor: "#ad855b"; metalness: 0.7; roughness: 0.44 }
        ]
    }

    Surface { id: amber; image: "Clay"; baseColor: "#ae5626"; roughness: 0.39 }
    Surface { id: dateSkin; image: "Clay"; baseColor: "#732a18"; roughness: 0.33 }
    PrincipledMaterial { id: oil; baseColor: "#67350f"; roughness: 0.13 }
    PrincipledMaterial { id: charcoal; baseColor: "#302423" }

    Node {
        visible: envRoot.isCourtyard
        position: Qt.vector3d(219, 0, -186)
        eulerRotation.y: -6
        Model {
            castsShadows: envRoot.highRelief
            geometry: SetGeometry { asset: "Mat" }
            materials: [
                Surface { image: "Clay"; baseColor: "#bea065" },
                Surface { image: "Clay"; baseColor: "#d8ba7a" },
                Surface { image: "Clay"; baseColor: "#795831" }
            ]
        }
        Model {
            castsShadows: !envRoot.lowQuality
            geometry: SetGeometry { asset: "Cup" }
            position: Qt.vector3d(30, 4, -11)
            materials: [matTerracotta, slip]
        }
        Model {
            castsShadows: !envRoot.lowQuality
            geometry: SetGeometry { asset: "DateBowl" }
            position: Qt.vector3d(-44, 4, 14)
            materials: [matTerracotta, slip, amber, cord, dateSkin]
        }
    }

    Node {
        visible: envRoot.isDusk
        position: Qt.vector3d(-245, 0, -132)
        Model {
            castsShadows: !envRoot.lowQuality
            geometry: SetGeometry { asset: "BowDrill" }
            position: Qt.vector3d(8, 0, -59)
            eulerRotation.y: -7
            materials: [handle, cord, matCopper]
        }
        Model {
            castsShadows: envRoot.highRelief
            geometry: SetGeometry { asset: "ShellBlanks" }
            materials: Surface { image: "Rivershell_worn"; roughness: 0.38 }
        }
        Model {
            castsShadows: !envRoot.lowQuality
            geometry: SetGeometry { asset: "RawLapis" }
            position: Qt.vector3d(-45, 0, 14)
            materials: Surface { image: "Lapis_worn"; roughness: 0.44 }
        }
        Model {
            castsShadows: !envRoot.lowQuality
            geometry: SetGeometry { asset: "Burin" }
            position: Qt.vector3d(-4, 0, 57)
            eulerRotation.y: -14
            materials: [handle, matCopper]
        }
    }

    Node {
        visible: envRoot.isLamplit
        position: Qt.vector3d(-231, 0, -116)
        Model {
            castsShadows: envRoot.highRelief
            geometry: SetGeometry { asset: "Cloth" }
            position: Qt.vector3d(-98, 0, -44)
            eulerRotation.y: 19
            materials: [
                Surface { image: "Linen"; baseColor: "#dcc5a6"; cullMode: PrincipledMaterial.NoCulling },
                Surface { image: "Linen"; baseColor: "#673c34"; cullMode: PrincipledMaterial.NoCulling }
            ]
        }
        Model {
            castsShadows: !envRoot.lowQuality
            geometry: SetGeometry { asset: "Jar" }
            position: Qt.vector3d(-78, 3, -46)
            materials: [matTerracotta, slip]
        }
        Model {
            castsShadows: !envRoot.lowQuality
            geometry: SetGeometry { asset: "Lamp" }
            materials: [matTerracotta, oil, cord, charcoal]
        }
        Model {
            geometry: SetGeometry { asset: "Flame" }
            position: Qt.vector3d(34, 24, 0)
            scale.y: envRoot.reducedMotion ? 1 : lamp.flicker
            eulerRotation.z: envRoot.reducedMotion ? 0 : Math.sin(lamp.time * 6.3) * 4
            castsShadows: false
            materials: PrincipledMaterial {
                lighting: PrincipledMaterial.NoLighting
                baseColorMap: Texture {
                    id: flameGradient
                    source: "qrc:/textures/Flame.png"
                    tilingModeVertical: Texture.ClampToEdge
                }
                emissiveMap: flameGradient
                emissiveFactor: Qt.vector3d(3.4, 2.4, 1.35)
            }
        }

        PointLight {
            id: lamp
            position: Qt.vector3d(34, 40, 0)
            property real time: 0
            readonly property real flicker: 1 + 0.047 * Math.sin(time * 9.3)
                                             + 0.025 * Math.sin(time * 16.7 + 1.2)
                                             + 0.014 * Math.sin(time * 25.4)
            color: envRoot.preset.lampColor ?? "white"
            brightness: (envRoot.preset.lampPower ?? 0) * envRoot.lightExposure
                        * (envRoot.reducedMotion ? 1 : flicker)
            quadraticFade: envRoot.preset.lampFalloff ?? 0
            castsShadow: true
            shadowMapFar: 900
            shadowMapQuality: envRoot.lowQuality ? Light.ShadowMapQualityLow : Light.ShadowMapQualityMedium
            shadowFactor: 72
            shadowBias: 0.7
            softShadowQuality: envRoot.lowQuality ? Light.Hard : Light.PCF4
            pcfFactor: 0.6

            FrameAnimation {
                running: envRoot.isLamplit && !envRoot.reducedMotion
                onTriggered: lamp.time += Math.min(frameTime, 0.08)
            }
        }
    }
}
