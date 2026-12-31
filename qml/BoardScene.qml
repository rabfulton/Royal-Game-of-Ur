pragma ComponentBehavior: Bound
import QtQuick
import QtQuick3D
import RoyalGameOfUr

Item {
    id: sceneRoot

    required property MatchController match
    // "table", "overhead", "inspect"
    property string cameraPreset: "table"
    property bool openingIntroActive: true

    // Free orbit/zoom state (also adjustable by right-drag / scroll in table view).
    // 34 deg default table pitch reveals the Mesopotamian courtyard & Ziggurat behind the board!
    property real orbitYaw: 8.0
    property real orbitPitch: 34.0
    property real orbitDistance: 365.0
    property vector3d orbitFocus: Qt.vector3d(2, 10, 10)

    function setPreset(preset) {
        openingIntroActive = false
        cameraPreset = preset
        if (preset === "table") {
            orbitYaw = 8.0
            orbitPitch = 34.0
            orbitDistance = 365.0
            orbitFocus = Qt.vector3d(2, 10, 10)
        } else if (preset === "overhead") {
            orbitYaw = 0.0
            orbitPitch = 84.0
            orbitDistance = 408.0
            orbitFocus = Qt.vector3d(2, 14, 10)
        } else if (preset === "inspect") {
            orbitYaw = 18.0
            orbitPitch = 14.0
            orbitDistance = 240.0
            orbitFocus = Qt.vector3d(-10, 16, 4)
        }
    }

    function skipOpening() {
        openingIntroActive = false
    }

    // Two-player optional 180-degree board turn.
    readonly property real flipYawOffset: (!match.inTitleScreen && !match.vsComputer
                                           && match.flipBoardTwoPlayer && match.activeSide === 0)
                                          ? 180.0 : 0.0

    // =========================================================================
    // TITLE-SCREEN CINEMATIC SHOWCASE REEL
    // Five curated slow-gliding shots of the board, inlays, dice, and courtyard,
    // framed to the right of the title menu card with soft documentary fades.
    // =========================================================================
    readonly property bool titleReelActive: match.inTitleScreen && !match.reducedMotion
    property real titleReelTime: 0.0
    readonly property real titleShotDuration: 7.5
    readonly property int titleShotCount: 5

    // Smoothly evaluate the current curated showcase shot (position, target, fov, fade).
    readonly property var titleShotState: {
        const total = titleShotDuration * titleShotCount
        const wrapped = ((titleReelTime % total) + total) % total
        const idx = Math.floor(wrapped / titleShotDuration)
        const u = (wrapped - idx * titleShotDuration) / titleShotDuration
        // Subtle ease-in/out velocity curve so each glide breathes gently.
        const s = 0.12 * u + 0.88 * (u * u * (3.0 - 2.0 * u))

        // Gentle 0.55s dark cinema dip at shot boundaries (0 = clear, 0.72 = dip).
        const fadeEdge = 0.08
        let dip = 0.0
        if (u < fadeEdge)
            dip = (1.0 - u / fadeEdge) * 0.78
        else if (u > 1.0 - fadeEdge)
            dip = ((u - (1.0 - fadeEdge)) / fadeEdge) * 0.78

        // Five distinct museum-documentary camera moves (framed right of the left menu card!):
        let p0, p1, t0, t1, fov
        if (idx === 0) {
            // 1. Courtyard Hero Sweep: board & counters gleaming with Ziggurat & palms behind!
            p0 = Qt.vector3d(125, 118, 330); p1 = Qt.vector3d(18, 150, 315)
            t0 = Qt.vector3d(-38, 18, 6);    t1 = Qt.vector3d(-44, 14, 4)
            fov = 36.0
        } else if (idx === 1) {
            // 2. Macro Shell & Lapis Inlay Flyover: raking light across the carved rosettes & eyes!
            p0 = Qt.vector3d(-155, 86, 128); p1 = Qt.vector3d(42, 76, 112)
            t0 = Qt.vector3d(-115, 22, -6);  t1 = Qt.vector3d(28, 22, -2)
            fov = 29.0
        } else if (idx === 2) {
            // 3. Chevron Frieze & Tetrahedral Dice Low Dolly: table-height past the side mosaic!
            p0 = Qt.vector3d(-112, 34, 178); p1 = Qt.vector3d(68, 42, 172)
            t0 = Qt.vector3d(-42, 12, 48);   t1 = Qt.vector3d(16, 14, 44)
            fov = 28.0
        } else if (idx === 3) {
            // 4. Bridge & Central Rosette Orbit: gliding around the narrow waist & five-dot counters!
            const ang = (-28 + 56 * s) * Math.PI / 180.0
            const rad = 210.0
            p0 = Qt.vector3d(-12 + rad * Math.sin(ang), 108 - 18 * s, 4 + rad * Math.cos(ang))
            p1 = p0
            t0 = Qt.vector3d(-24, 18, 2);    t1 = t0
            fov = 32.0
        } else {
            // 5. Grand Elevated Crane: sweeping over the entire 30.1 cm set & weathered cedar table!
            p0 = Qt.vector3d(-130, 215, 265); p1 = Qt.vector3d(95, 245, 250)
            t0 = Qt.vector3d(-36, 12, 8);     t1 = Qt.vector3d(-42, 10, 6)
            fov = 36.0
        }

        const pos = Qt.vector3d(
            p0.x + (p1.x - p0.x) * s,
            p0.y + (p1.y - p0.y) * s,
            p0.z + (p1.z - p0.z) * s)
        const tgt = Qt.vector3d(
            t0.x + (t1.x - t0.x) * s,
            t0.y + (t1.y - t0.y) * s,
            t0.z + (t1.z - t0.z) * s)
        return { pos: pos, tgt: tgt, fov: fov, dip: dip }
    }

    // Compute desired user camera position and look-at target.
    // Pitching below 5.5 deg keeps the camera comfortably above the wood while tilting the view UP
    // so you can freely gaze across the courtyard, palms, Great Ziggurat, and Mesopotamian sky!
    readonly property vector3d userCameraTarget: {
        const lookUpDeg = Math.max(0.0, 5.5 - orbitPitch)
        const lookUpOffset = orbitDistance * Math.tan(lookUpDeg * Math.PI / 180.0)
        return Qt.vector3d(orbitFocus.x, orbitFocus.y + lookUpOffset, orbitFocus.z)
    }

    readonly property vector3d userCameraPos: {
        const yawRad = (orbitYaw + flipYawOffset) * Math.PI / 180.0
        const camElevDeg = Math.max(5.5, Math.min(86.0, orbitPitch))
        const pitchRad = camElevDeg * Math.PI / 180.0
        const horiz = orbitDistance * Math.cos(pitchRad)
        const y = Math.max(22.0, orbitFocus.y + orbitDistance * Math.sin(pitchRad))
        const x = orbitFocus.x + horiz * Math.sin(yawRad)
        const z = orbitFocus.z + horiz * Math.cos(yawRad)
        return Qt.vector3d(x, y, z)
    }

    // VSync-locked frame driver for buttery-smooth 60/120/144 Hz dice physics, golf-broadcast camera,
    // AND the slow-gliding title screen showcase reel!
    FrameAnimation {
        running: sceneRoot.match.isRolling || sceneRoot.titleReelActive
        onTriggered: {
            if (sceneRoot.match.isRolling)
                sceneRoot.match.stepDiceFrame(frameTime)
            if (sceneRoot.titleReelActive)
                sceneRoot.titleReelTime += Math.min(frameTime, 0.05)
        }
    }

    // Smoothly interpolated user camera (only active during table/overhead/inspect play).
    property vector3d smoothedUserPos: userCameraPos
    property vector3d smoothedUserTarget: userCameraTarget

    Behavior on smoothedUserPos {
        enabled: !sceneRoot.match.reducedMotion && !dragHandler.dragging
                 && !sceneRoot.match.cinematicCameraActive && !sceneRoot.titleReelActive
        Vector3dAnimation { duration: 540; easing.type: Easing.OutCubic }
    }
    Behavior on smoothedUserTarget {
        enabled: !sceneRoot.match.reducedMotion && !dragHandler.dragging
                 && !sceneRoot.match.cinematicCameraActive && !sceneRoot.titleReelActive
        Vector3dAnimation { duration: 500; easing.type: Easing.OutCubic }
    }

    // Keep MatchController anchored to the player's exact current camera so cinematic dice shots
    // dive seamlessly from — and glide seamlessly back to — this exact viewpoint!
    function syncUserAnchor() {
        if (!match.cinematicCameraActive)
            match.updateUserCameraAnchor(smoothedUserPos, smoothedUserTarget, 38.0)
    }
    onSmoothedUserPosChanged: syncUserAnchor()
    onSmoothedUserTargetChanged: syncUserAnchor()
    Component.onCompleted: syncUserAnchor()

    // Live camera outputs: zero competing QML Behavior during cinematic or title showcase shots!
    readonly property vector3d finalCamPos: match.cinematicCameraActive
                                            ? match.cinematicCamPos
                                            : (titleReelActive ? titleShotState.pos : smoothedUserPos)
    readonly property vector3d finalCamTarget: match.cinematicCameraActive
                                               ? match.cinematicCamTarget
                                               : (titleReelActive ? titleShotState.tgt : smoothedUserTarget)
    readonly property real finalCamFov: match.cinematicCameraActive
                                        ? match.cinematicCamFov
                                        : (titleReelActive ? titleShotState.fov : 38.0)

    // Material helper with bump/normal relief, roughness map, and selectable Well-Played patina.
    component Inlay: PrincipledMaterial {
        id: inlay
        required property string stone
        property bool hasWornVariant: false
        property real bumpDepth: 0.85
        property real baseRoughness: 1.0

        baseColorMap: Texture {
            source: (inlay.hasWornVariant && sceneRoot.match.weatheredBoard)
                    ? ("qrc:/textures/" + inlay.stone + "_worn.png")
                    : ("qrc:/models/" + inlay.stone + ".png")
            generateMipmaps: true
            mipFilter: Texture.Linear
        }
        normalMap: Texture {
            source: "qrc:/textures/" + inlay.stone + "_normal.png"
            generateMipmaps: true
            mipFilter: Texture.Linear
        }
        normalStrength: inlay.bumpDepth
        roughnessMap: Texture {
            source: "qrc:/textures/" + inlay.stone + "_roughness.png"
            generateMipmaps: true
            mipFilter: Texture.Linear
        }
        roughness: inlay.baseRoughness
        specularAmount: sceneRoot.match.weatheredBoard ? 0.50 : 0.62
    }

    Texture {
        id: skyCourtyardTex
        source: "qrc:/textures/Backdrop_courtyard.jpg"
        mipFilter: Texture.None
        magFilter: Texture.Linear
        minFilter: Texture.Linear
    }
    Texture {
        id: skyTerraceTex
        source: "qrc:/textures/Backdrop_river_terrace.jpg"
        mipFilter: Texture.None
        magFilter: Texture.Linear
        minFilter: Texture.Linear
    }
    Texture {
        id: skyDuskTex
        source: "qrc:/textures/Backdrop_dusk.jpg"
        mipFilter: Texture.None
        magFilter: Texture.Linear
        minFilter: Texture.Linear
    }
    Texture {
        id: skyLamplitTex
        source: "qrc:/textures/Backdrop_lamplit.jpg"
        mipFilter: Texture.None
        magFilter: Texture.Linear
        minFilter: Texture.Linear
    }

    View3D {
        id: view3d
        anchors.fill: parent
        camera: mainCamera

        environment: SceneEnvironment {
            // Use lightProbe purely for silky PBR IBL reflections while our custom SkyDome mesh
            // renders the visible 4K panorama at full native pixel sharpness (zero cubemap downsampling!).
            backgroundMode: SceneEnvironment.Color
            clearColor: "#1b1816"
            lightProbe: {
                switch (sceneRoot.match.environmentSetting) {
                case 0: return skyCourtyardTex
                case 1: return skyTerraceTex
                case 2: return skyDuskTex
                case 3: return skyLamplitTex
                default: return null
                }
            }
            probeOrientation: Qt.vector3d(0, 180, 0)
            probeExposure: {
                switch (sceneRoot.match.environmentSetting) {
                case 0: return 0.86
                case 1: return 0.90
                case 2: return 0.68
                case 3: return 0.56
                default: return 1.0
                }
            }
            antialiasingMode: SceneEnvironment.MSAA
            antialiasingQuality: SceneEnvironment.High
            tonemapMode: SceneEnvironment.TonemapModeAces
        }

        PerspectiveCamera {
            id: mainCamera
            fieldOfView: sceneRoot.finalCamFov
            clipNear: 10
            clipFar: 4000
            position: sceneRoot.finalCamPos

            function syncLook() {
                lookAt(sceneRoot.finalCamTarget)
            }
            Component.onCompleted: syncLook()
            onPositionChanged: syncLook()
            Connections {
                target: sceneRoot
                function onFinalCamTargetChanged() { mainCamera.syncLook() }
            }
        }

        // Primary key light — raking 3/4 back-side golden sunlight shines ACROSS the board toward
        // the camera so the shell, lapis, limestone, and cedar normal maps catch specular relief
        // immediately from the default Table View (and matches the sun position in the panoramas!).
        DirectionalLight {
            eulerRotation: {
                switch (sceneRoot.match.environmentSetting) {
                case 1: return Qt.vector3d(-25, 140, 0)   // River Terrace sun raking from back-right
                case 2: return Qt.vector3d(-17, -148, 0)  // Dusk low dramatic raking sunset from back-left
                case 3: return Qt.vector3d(-28, -135, 0)  // Lamplit warm directional glow from lamp corner
                case 4: return Qt.vector3d(-44, -140, 0)  // Museum studio key light showing plaque relief
                default: return Qt.vector3d(-23, -142, 0) // Courtyard golden afternoon sun from back-left
                }
            }
            brightness: {
                switch (sceneRoot.match.environmentSetting) {
                case 0: return 1.58
                case 1: return 1.62
                case 2: return 1.72
                case 3: return 0.78
                default: return 1.32
                }
            }
            color: {
                switch (sceneRoot.match.environmentSetting) {
                case 1: return "#ffe0aa"
                case 2: return "#ff9b47"
                case 3: return "#ff9436"
                case 4: return "#fff1db"
                default: return "#ffd699"
                }
            }
            ambientColor: {
                switch (sceneRoot.match.environmentSetting) {
                case 1: return "#6e5940"
                case 2: return "#4a332b"
                case 3: return "#291b11"
                case 4: return "#5e574f"
                default: return "#6b543c"
                }
            }
            castsShadow: true
            shadowMapQuality: Light.ShadowMapQualityVeryHigh
            shadowFactor: sceneRoot.match.environmentSetting === 3 ? 78 : 72
            shadowMapFar: 540
            shadowBias: 1.0
            shadowFilter: 6
        }

        // Warm sandstone courtyard bounce fill (softens shadows without cooling the scene)
        DirectionalLight {
            eulerRotation: Qt.vector3d(-28, 38, 0)
            color: sceneRoot.match.environmentSetting === 2 ? "#c98b6b"
                   : (sceneRoot.match.environmentSetting === 3 ? "#8c5b38"
                      : (sceneRoot.match.environmentSetting === 4 ? "#e6dfd5" : "#f2d6b3"))
            brightness: sceneRoot.match.environmentSetting === 3 ? 0.22 : 0.36
        }

        // Low warm grazing accent to pick up the opposite bevels of carved plaques and counters
        DirectionalLight {
            eulerRotation: Qt.vector3d(-14, 132, 0)
            color: sceneRoot.match.environmentSetting === 4 ? "#f5ebd8" : "#ffbe73"
            brightness: sceneRoot.match.environmentSetting === 3 ? 0.24 : 0.34
        }

        // Shared geometries and PBR inlay materials (crisp relief on board inlays, steady low shimmer on dice).
        SetGeometry { id: boardGeo; asset: "Board" }
        SetGeometry { id: dieGeo; asset: "Die" }
        SetGeometry { id: counterGeo; asset: "Counter" }
        SetGeometry { id: skyDomeGeo; asset: "SkyDome" }

        // Crisp full-resolution 360-degree panorama dome centered on the camera (no cubemap blockiness!).
        Model {
            visible: sceneRoot.match.environmentSetting < 4
            geometry: skyDomeGeo
            position: mainCamera.position
            castsShadows: false
            receivesShadows: false
            materials: PrincipledMaterial {
                lighting: PrincipledMaterial.NoLighting
                cullMode: PrincipledMaterial.NoCulling
                baseColorMap: {
                    switch (sceneRoot.match.environmentSetting) {
                    case 0: return skyCourtyardTex
                    case 1: return skyTerraceTex
                    case 2: return skyDuskTex
                    case 3: return skyLamplitTex
                    default: return null
                    }
                }
            }
        }

        Inlay { id: matTimber; stone: "Oiledtimber"; hasWornVariant: true; bumpDepth: 1.25 }
        Inlay { id: matShell; stone: "Rivershell"; hasWornVariant: true; bumpDepth: 1.15 }
        Inlay { id: matLapis; stone: "Lapis"; hasWornVariant: true; bumpDepth: 1.30 }
        Inlay { id: matRed; stone: "Redlimestone"; hasWornVariant: true; bumpDepth: 1.30 }
        Inlay { id: matTip; stone: "Paletips"; hasWornVariant: false; bumpDepth: 0.42 }
        Inlay { id: matShale; stone: "Darkstone"; hasWornVariant: false; bumpDepth: 0.52 }

        PrincipledMaterial { id: matBitumen; baseColor: "#241917"; roughness: 0.68 }
        PrincipledMaterial { id: matInk; baseColor: "#211615"; roughness: 0.70 }

        // Highlight materials for board readability.
        PrincipledMaterial {
            id: matSelectableRing
            baseColor: "#e6be6c"
            emissiveFactor: Qt.vector3d(0.45, 0.34, 0.12)
            roughness: 0.35
            opacity: 0.85
        }
        PrincipledMaterial {
            id: matSelectedRing
            baseColor: "#63b3ff"
            emissiveFactor: Qt.vector3d(0.22, 0.52, 0.85)
            roughness: 0.25
        }
        PrincipledMaterial {
            id: matHintRing
            baseColor: "#7be3a8"
            emissiveFactor: Qt.vector3d(0.22, 0.65, 0.42)
            roughness: 0.25
        }
        PrincipledMaterial {
            id: matDestNormal
            baseColor: "#f2c86b"
            emissiveFactor: Qt.vector3d(0.65, 0.48, 0.16)
            roughness: 0.25
            opacity: 0.90
        }
        PrincipledMaterial {
            id: matDestCapture
            baseColor: "#e85d44"
            emissiveFactor: Qt.vector3d(0.75, 0.22, 0.14)
            roughness: 0.25
            opacity: 0.92
        }
        PrincipledMaterial {
            id: matDestRosette
            baseColor: "#74c8ff"
            emissiveFactor: Qt.vector3d(0.28, 0.60, 0.85)
            roughness: 0.20
            opacity: 0.94
        }
        PrincipledMaterial {
            id: matPathDot
            baseColor: "#f5d792"
            emissiveFactor: Qt.vector3d(0.50, 0.38, 0.14)
            roughness: 0.30
            opacity: 0.80
        }
        PrincipledMaterial {
            id: matInvisibleHit
            baseColor: "#000000"
            opacity: 0.001
            lighting: PrincipledMaterial.NoLighting
        }

        // Feathered sunlit 8-lobed rosette aura for scoring dice (no hard polygon edges!).
        PrincipledMaterial {
            id: matDieAura
            baseColorMap: Texture {
                source: "qrc:/textures/DieGlow.png"
                generateMipmaps: true
                mipFilter: Texture.Linear
            }
            emissiveMap: Texture {
                source: "qrc:/textures/DieGlow.png"
            }
            emissiveFactor: Qt.vector3d(1.05, 0.86, 0.44)
            lighting: PrincipledMaterial.NoLighting
            alphaMode: PrincipledMaterial.Blend
            cullMode: PrincipledMaterial.NoCulling
        }

        // Delicate ivory-gold sunlit glint perched at the upturned marked tip.
        PrincipledMaterial {
            id: matTipGleam
            baseColor: "#fff4d6"
            emissiveFactor: Qt.vector3d(2.4, 1.85, 0.92)
            lighting: PrincipledMaterial.NoLighting
            alphaMode: PrincipledMaterial.Blend
        }

        // Soft ambient-occlusion contact shadow grounding every bevelled counter onto plaque & wood.
        PrincipledMaterial {
            id: matContactShadow
            baseColorMap: Texture {
                source: "qrc:/textures/ContactShadow.png"
                generateMipmaps: true
                mipFilter: Texture.Linear
            }
            lighting: PrincipledMaterial.NoLighting
            alphaMode: PrincipledMaterial.Blend
            cullMode: PrincipledMaterial.NoCulling
        }

        // Weathered ancient cedar table + foreground setting props.
        MesopotamiaBackdrop {
            environmentSetting: sceneRoot.match.environmentSetting
            reducedMotion: sceneRoot.match.reducedMotion
        }

        // The reconstructed British Museum Ur board (1928,1009.378) with bump-mapped inlays.
        Model {
            geometry: boardGeo
            castsShadows: true
            receivesShadows: true
            materials: [matTimber, matBitumen, matShell, matLapis, matRed, matInk]
        }

        // Invisible pick pads on all 20 plaques so players can click any square directly.
        Repeater3D {
            model: sceneRoot.match.boardSquares
            delegate: Model {
                required property var modelData
                objectName: "square:" + modelData.column + ":" + modelData.row
                source: "#Cube"
                pickable: true
                castsShadows: false
                receivesShadows: false
                position: Qt.vector3d(modelData.x, modelData.y + 0.4, modelData.z)
                scale: Qt.vector3d(0.32, 0.008, 0.30)
                materials: [matInvisibleHit]
            }
        }

        // Optional route stepping-stone preview dots leading from selected counter to destination.
        Repeater3D {
            model: sceneRoot.match.showRouteHints ? sceneRoot.match.previewPath : []
            delegate: Model {
                required property var modelData
                source: "#Sphere"
                castsShadows: false
                receivesShadows: false
                visible: !modelData.isDestination
                position: Qt.vector3d(modelData.x, modelData.y + 1.4, modelData.z)
                scale: Qt.vector3d(0.055, 0.018, 0.055)
                materials: [matPathDot]
            }
        }

        // Pulsing destination landing halo (on board square OR off-board exit beacon).
        Node {
            id: destBeacon
            visible: sceneRoot.match.selectedFrom >= 0 && sceneRoot.match.previewTo >= 1
            position: sceneRoot.match.previewDestPos

            property real pulseScale: 1.0
            SequentialAnimation on pulseScale {
                running: destBeacon.visible && !sceneRoot.match.reducedMotion
                loops: Animation.Infinite
                NumberAnimation { from: 0.94; to: 1.08; duration: 680; easing.type: Easing.InOutSine }
                NumberAnimation { from: 1.08; to: 0.94; duration: 680; easing.type: Easing.InOutSine }
            }

            Model {
                objectName: sceneRoot.match.previewIsExit
                            ? ("exit:" + sceneRoot.match.activeSide)
                            : "dest"
                source: "#Cylinder"
                pickable: true
                castsShadows: false
                receivesShadows: false
                y: 0.55
                scale: Qt.vector3d(0.28 * destBeacon.pulseScale, 0.008, 0.28 * destBeacon.pulseScale)
                materials: [
                    sceneRoot.match.previewIsCapture ? matDestCapture
                    : (sceneRoot.match.previewIsRosette ? matDestRosette : matDestNormal)
                ]
            }
        }

        // All 14 sculpted Ur counters (7 Light Shell + 7 Dark Shale), smoothly animated.
        Repeater3D {
            model: sceneRoot.match.counters
            delegate: Node {
                id: pieceNode
                required property int pieceId
                required property int side
                required property int step
                required property real posX
                required property real posY
                required property real posZ
                required property bool selectable
                required property bool selected
                required property bool hinted

                property real animX: posX
                property real animY: posY
                property real animZ: posZ
                property real hopLift: 0.0

                x: animX
                y: animY + hopLift
                z: animZ

                Behavior on animX {
                    enabled: !sceneRoot.match.reducedMotion
                    NumberAnimation { duration: 380; easing.type: Easing.InOutCubic }
                }
                Behavior on animZ {
                    enabled: !sceneRoot.match.reducedMotion
                    NumberAnimation { duration: 380; easing.type: Easing.InOutCubic }
                }
                Behavior on animY {
                    enabled: !sceneRoot.match.reducedMotion
                    NumberAnimation { duration: 250; easing.type: Easing.OutCubic }
                }

                onStepChanged: {
                    if (!sceneRoot.match.reducedMotion)
                        hopAnim.restart()
                }
                SequentialAnimation {
                    id: hopAnim
                    NumberAnimation {
                        target: pieceNode; property: "hopLift"
                        from: 0.0; to: 18.0; duration: 190; easing.type: Easing.OutQuad
                    }
                    NumberAnimation {
                        target: pieceNode; property: "hopLift"
                        from: 18.0; to: 0.0; duration: 190; easing.type: Easing.InQuad
                    }
                }

                // Soft ambient-occlusion contact shadow right beneath the bevelled counter rim
                // (stays grounded on the board/table and softly diffuses when the counter hops!).
                Model {
                    source: "#Rectangle"
                    position: Qt.vector3d(2.0, -pieceNode.hopLift - (pieceNode.selected ? 3.0 : 0.0) + 0.22, 2.2)
                    eulerRotation.x: -90
                    scale: Qt.vector3d(0.32 + pieceNode.hopLift * 0.006,
                                       0.32 + pieceNode.hopLift * 0.006,
                                       1.0)
                    opacity: Math.max(0.22, 0.92 - pieceNode.hopLift * 0.032)
                    castsShadows: false
                    receivesShadows: false
                    materials: [matContactShadow]
                }

                Model {
                    visible: pieceNode.selectable || pieceNode.selected || pieceNode.hinted
                    source: "#Cylinder"
                    castsShadows: false
                    receivesShadows: false
                    y: pieceNode.selected ? -2.7 : 0.35
                    scale: pieceNode.selected
                           ? Qt.vector3d(0.255, 0.006, 0.255)
                           : Qt.vector3d(0.242, 0.005, 0.242)
                    materials: [
                        pieceNode.selected ? matSelectedRing
                        : (pieceNode.hinted ? matHintRing : matSelectableRing)
                    ]
                }

                Model {
                    objectName: "counter:" + pieceNode.pieceId
                    geometry: counterGeo
                    pickable: true
                    castsShadows: true
                    receivesShadows: false
                    materials: pieceNode.side === 1 ? [matShell, matLapis] : [matShale, matTip]
                }
            }
        }

        // The four independently posed & weighty physically tumbled tetrahedral dice.
        Repeater3D {
            model: sceneRoot.match.dicePoses
            delegate: Node {
                id: dieNode
                required property var modelData
                position: modelData.position

                readonly property bool showScoreEffect: sceneRoot.match.diceSettled
                                                        && dieNode.modelData.marked
                                                        && !sceneRoot.match.inTitleScreen
                                                        && (!sceneRoot.match.isRolling
                                                            || sceneRoot.match.diceAnimProgress
                                                               >= 0.72 + dieNode.modelData.index * 0.025)

                property real auraReveal: showScoreEffect ? 1.0 : 0.0
                Behavior on auraReveal {
                    enabled: !sceneRoot.match.reducedMotion
                    NumberAnimation { duration: 280; easing.type: Easing.OutCubic }
                }

                property real auraBreath: 1.0
                SequentialAnimation on auraBreath {
                    running: dieNode.showScoreEffect && !sceneRoot.match.reducedMotion
                    loops: Animation.Infinite
                    NumberAnimation { from: 0.96; to: 1.08; duration: 1100; easing.type: Easing.InOutSine }
                    NumberAnimation { from: 1.08; to: 0.96; duration: 1100; easing.type: Easing.InOutSine }
                }

                property real auraSpin: 0.0
                NumberAnimation on auraSpin {
                    running: dieNode.showScoreEffect && !sceneRoot.match.reducedMotion
                    loops: Animation.Infinite
                    from: 0; to: 360; duration: 16000
                }

                // Soft feathered 8-lobed golden rosette caustic gliding across the wood grain.
                Model {
                    visible: dieNode.auraReveal > 0.01
                    source: "#Rectangle"
                    position: Qt.vector3d(0, -3.62, 0)
                    eulerRotation: Qt.vector3d(-90, dieNode.auraSpin, 0)
                    scale: Qt.vector3d(0.32 * dieNode.auraReveal * dieNode.auraBreath,
                                       0.32 * dieNode.auraReveal * dieNode.auraBreath,
                                       1.0)
                    opacity: 0.88 * dieNode.auraReveal
                    castsShadows: false
                    receivesShadows: false
                    materials: [matDieAura]
                }

                // Delicate sunlit starlight bead hovering right above the upturned pale tip!
                Node {
                    visible: dieNode.auraReveal > 0.01
                    position: Qt.vector3d(0, 11.4, 0)
                    scale: Qt.vector3d(dieNode.auraReveal * dieNode.auraBreath,
                                       dieNode.auraReveal * dieNode.auraBreath,
                                       dieNode.auraReveal * dieNode.auraBreath)

                    Model {
                        source: "#Sphere"
                        scale: Qt.vector3d(0.022, 0.022, 0.022)
                        opacity: 0.92 * dieNode.auraReveal
                        castsShadows: false
                        receivesShadows: false
                        materials: [matTipGleam]
                    }
                    // Soft translucent star-flare crosshairs catching the eye cleanly from low & overhead angles
                    Model {
                        source: "#Sphere"
                        scale: Qt.vector3d(0.072, 0.008, 0.008)
                        eulerRotation.y: dieNode.auraSpin * 1.5
                        opacity: 0.55 * dieNode.auraReveal
                        castsShadows: false
                        receivesShadows: false
                        materials: [matTipGleam]
                    }
                    Model {
                        source: "#Sphere"
                        scale: Qt.vector3d(0.008, 0.008, 0.072)
                        eulerRotation.y: dieNode.auraSpin * 1.5
                        opacity: 0.55 * dieNode.auraReveal
                        castsShadows: false
                        receivesShadows: false
                        materials: [matTipGleam]
                    }
                }

                Model {
                    objectName: "dice"
                    geometry: dieGeo
                    pickable: true
                    castsShadows: true
                    receivesShadows: false
                    rotation: dieNode.modelData.rotation
                    materials: [matTip, matShale]
                }
            }
        }
    }

    // Subtle soft dark-walnut cinema dip between title-screen showcase shots (behind TitleOverlay).
    Rectangle {
        anchors.fill: parent
        color: "#140e0a"
        visible: sceneRoot.titleReelActive && sceneRoot.titleShotState.dip > 0.005
        opacity: sceneRoot.titleReelActive ? sceneRoot.titleShotState.dip : 0.0
    }

    // Pointer input: click-to-pick counters/squares/dice, right-drag (or left-drag in Inspect) to orbit, wheel to zoom.
    MouseArea {
        id: dragHandler
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        hoverEnabled: false

        property bool dragging: false
        property bool movedDuringPress: false
        property real pressX: 0
        property real pressY: 0
        property real lastX: 0
        property real lastY: 0

        onPressed: function(mouse) {
            pressX = mouse.x
            pressY = mouse.y
            lastX = mouse.x
            lastY = mouse.y
            movedDuringPress = false
            dragging = (mouse.button === Qt.RightButton || sceneRoot.cameraPreset === "inspect")
            if (sceneRoot.openingIntroActive)
                sceneRoot.openingIntroActive = false
        }

        onPositionChanged: function(mouse) {
            var dx = mouse.x - lastX
            var dy = mouse.y - lastY
            lastX = mouse.x
            lastY = mouse.y

            if (Math.abs(mouse.x - pressX) + Math.abs(mouse.y - pressY) > 6)
                movedDuringPress = true

            if (dragging && !sceneRoot.match.cinematicCameraActive) {
                sceneRoot.orbitYaw -= dx * 0.36
                sceneRoot.orbitPitch = Math.max(-22.0, Math.min(86.0, sceneRoot.orbitPitch + dy * 0.32))
            }
        }

        onReleased: function(mouse) {
            dragging = false
            if (mouse.button !== Qt.LeftButton || movedDuringPress)
                return

            if (sceneRoot.match.isRolling) {
                sceneRoot.match.skipDiceAnimation()
                return
            }

            if (sceneRoot.match.inTitleScreen)
                return

            var hit = view3d.pick(mouse.x, mouse.y)
            if (!hit || !hit.objectHit) {
                sceneRoot.match.clearSelection()
                return
            }

            var tag = hit.objectHit.objectName
            if (tag.startsWith("counter:")) {
                sceneRoot.match.selectCounterById(parseInt(tag.slice(8), 10))
            } else if (tag === "dest") {
                sceneRoot.match.confirmSelectedMove()
            } else if (tag.startsWith("exit:")) {
                sceneRoot.match.clickExitBeacon(parseInt(tag.slice(5), 10))
            } else if (tag.startsWith("square:")) {
                const parts = tag.split(":")
                sceneRoot.match.clickSquare(parseInt(parts[1], 10), parseInt(parts[2], 10))
            } else if (tag === "dice") {
                if (sceneRoot.match.canRoll)
                    sceneRoot.match.rollDice()
            } else {
                sceneRoot.match.clearSelection()
            }
        }

        onWheel: function(wheel) {
            if (sceneRoot.match.cinematicCameraActive)
                return
            sceneRoot.openingIntroActive = false
            const factor = wheel.angleDelta.y > 0 ? 0.88 : 1.14
            sceneRoot.orbitDistance = Math.max(70.0, Math.min(1450.0, sceneRoot.orbitDistance * factor))
        }
    }
}
