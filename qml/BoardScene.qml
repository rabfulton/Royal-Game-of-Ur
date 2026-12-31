pragma ComponentBehavior: Bound
import QtQuick
import QtQuick3D
import QtQuick3D.Helpers
import RoyalGameOfUr
import "EnvironmentPresets.js" as Environments

Item {
    id: sceneRoot

    required property MatchController match
    readonly property var environmentPreset: Environments.settings[match.environmentSetting]
    property int graphicsQuality: 1
    readonly property bool lowQuality: graphicsQuality === 0
    readonly property bool highQuality: graphicsQuality === 2
    readonly property alias renderStats: view3d.renderStats
    // "table", "overhead", "inspect"
    property string cameraPreset: "table"
    property bool openingIntroActive: true

    // Fit the two reserve rows between the HUD bars, using the extra room on larger displays.
    // A 38 degree vertical field of view needs about 400 mm of distance for the
    // 274 mm across the two outer rims. Leave 88 px above and below for the HUD.
    readonly property real tableDistance: Math.max(373, 625 * height / Math.max(1, width))
    readonly property real overheadDistance: 12 + 400 / (1 - 176 / Math.max(600, height))
    CameraSpring { id: yaw; target: 4; enabled: sceneRoot.animateCamera }
    CameraSpring { id: pitch; target: 37; enabled: sceneRoot.animateCamera }
    CameraSpring {
        id: distance
        target: Math.max(70, Math.min(1450, sceneRoot.zoom * sceneRoot.presetDistance))
        enabled: sceneRoot.animateCamera
        frequency: 24
    }
    property real zoom: 1
    readonly property real presetDistance: cameraPreset === "table" ? tableDistance
                                        : cameraPreset === "overhead" ? overheadDistance : 240
    property vector3d orbitFocus: cameraPreset === "table" ? Qt.vector3d(2, 10, 33)
                                : cameraPreset === "overhead" ? Qt.vector3d(2, 14, 9)
                                : Qt.vector3d(-10, 16, 4)

    function setPreset(preset) {
        openingIntroActive = false
        cameraPreset = preset
        zoom = 1
        const heading = preset === "table" ? 4 : preset === "overhead" ? 0 : 18
        yaw.target = heading + 360 * Math.round((yaw.value - heading) / 360)
        pitch.target = preset === "table" ? 37 : preset === "overhead" ? 84 : 14
    }

    function skipOpening() {
        openingIntroActive = false
    }

    // Rotate the focus with the camera so the near reserve keeps its clearance on both sides.
    property real flipYawOffset: !match.inTitleScreen && !match.vsComputer
                                 && match.flipBoardTwoPlayer && match.activeSide === 0 ? 180 : 0
    readonly property vector3d viewFocus: {
        const angle = flipYawOffset * Math.PI / 180
        return Qt.vector3d(orbitFocus.x * Math.cos(angle) + orbitFocus.z * Math.sin(angle),
                           orbitFocus.y, orbitFocus.z * Math.cos(angle) - orbitFocus.x * Math.sin(angle))
    }

    // Interpolate the orbit parameters to keep the camera clear of the board during a half-turn.
    readonly property bool animateCamera: !match.reducedMotion && !dragHandler.dragging
                                           && !match.cinematicCameraActive && !titleReelActive
    function finishCameraMotion() {
        for (const animation of [turn, yaw, pitch, distance, focusMove]) {
            if (animation.running)
                animation.complete()
        }
    }
    readonly property bool settling: yaw.running || pitch.running || distance.running
    readonly property bool cameraMoving: turn.running || settling || focusMove.running
    onAnimateCameraChanged: {
        if (!animateCamera && cameraMoving)
            finishCameraMotion()
    }

    Behavior on flipYawOffset {
        enabled: sceneRoot.animateCamera
        NumberAnimation { id: turn; duration: 900; easing.type: Easing.InOutCubic }
    }
    Behavior on orbitFocus {
        enabled: sceneRoot.animateCamera
        Vector3dAnimation { id: focusMove; duration: 520; easing.type: Easing.OutCubic }
    }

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
        const lookUpDeg = Math.max(0.0, 5.5 - pitch.value)
        const lookUpOffset = distance.value * Math.tan(lookUpDeg * Math.PI / 180.0)
        return Qt.vector3d(viewFocus.x, viewFocus.y + lookUpOffset, viewFocus.z)
    }

    readonly property vector3d userCameraPos: {
        const yawRad = (yaw.value + flipYawOffset) * Math.PI / 180.0
        const camElevDeg = Math.max(5.5, Math.min(86.0, pitch.value))
        const pitchRad = camElevDeg * Math.PI / 180.0
        const horiz = distance.value * Math.cos(pitchRad)
        const y = Math.max(22.0, viewFocus.y + distance.value * Math.sin(pitchRad))
        const x = viewFocus.x + horiz * Math.sin(yawRad)
        const z = viewFocus.z + horiz * Math.cos(yawRad)
        return Qt.vector3d(x, y, z)
    }

    // Only advance active tracks. An idle table needs no frame clock.
    FrameAnimation {
        running: sceneRoot.match.isRolling || sceneRoot.match.moveAnimating || sceneRoot.titleReelActive
                 || sceneRoot.settling
        onTriggered: {
            if (sceneRoot.settling) {
                yaw.advance(frameTime)
                pitch.advance(frameTime)
                distance.advance(frameTime)
            }
            if (sceneRoot.match.isRolling)
                sceneRoot.match.stepDiceFrame(frameTime)
            else if (sceneRoot.match.moveAnimating)
                sceneRoot.match.stepMoveFrame(frameTime)
            if (sceneRoot.titleReelActive)
                sceneRoot.titleReelTime += Math.min(frameTime, 0.05)
        }
    }

    // Start each throw at the current orbit position, including after a skipped transition.
    function syncUserAnchor() {
        if (!match.cinematicCameraActive)
            match.updateUserCameraAnchor(userCameraPos, userCameraTarget, 38.0)
    }
    onUserCameraPosChanged: syncUserAnchor()
    onUserCameraTargetChanged: syncUserAnchor()
    Connections {
        target: sceneRoot.match
        function onRollingChanged() { sceneRoot.syncUserAnchor() }
    }
    Component.onCompleted: syncUserAnchor()

    readonly property vector3d finalCamPos: match.cinematicCameraActive
                                            ? match.cinematicCamPos
                                            : (titleReelActive ? titleShotState.pos : userCameraPos)
    readonly property vector3d finalCamTarget: match.cinematicCameraActive
                                               ? match.cinematicCamTarget
                                               : (titleReelActive ? titleShotState.tgt : userCameraTarget)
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

    component Decal: Model {
        id: decal
        required property string motif
        property color tint: "white"
        property real diameter: 34
        source: "#Rectangle"
        castsShadows: false
        receivesShadows: false
        eulerRotation.x: -90
        scale: Qt.vector3d(diameter / 100, diameter / 100, 1)
        materials: PrincipledMaterial {
            baseColor: decal.tint
            baseColorMap: Texture {
                source: "qrc:/textures/Move" + decal.motif + ".png"
                generateMipmaps: true
                mipFilter: Texture.Linear
            }
            lighting: PrincipledMaterial.NoLighting
            alphaMode: PrincipledMaterial.Blend
        }
    }

    component CounterDisc: Model {
        required property var targetMove
        required property int stepNumber
        readonly property bool playable: targetMove.position !== undefined
    }

    Texture {
        id: panorama
        source: sceneRoot.environmentPreset.panorama ? "qrc:/textures/Backdrop_" + sceneRoot.environmentPreset.panorama + ".jpg" : ""
        mipFilter: Texture.None
        magFilter: Texture.Linear
        minFilter: Texture.Linear
    }

    View3D {
        id: view3d
        anchors.fill: parent
        camera: mainCamera

        environment: ExtendedSceneEnvironment {
            backgroundMode: SceneEnvironment.Color
            clearColor: "#1b1816"
            lightProbe: Texture {
                source: "qrc:/probes/" + (sceneRoot.environmentPreset.panorama || "museum") + ".hdr"
            }
            probeExposure: sceneRoot.environmentPreset.probeExposure
            antialiasingMode: SceneEnvironment.MSAA
            antialiasingQuality: sceneRoot.lowQuality ? SceneEnvironment.Medium : SceneEnvironment.High
            specularAAEnabled: true
            aoEnabled: !sceneRoot.lowQuality
            aoDistance: 12
            aoStrength: 46
            aoBias: 0.35
            aoSoftness: 50
            aoSampleRate: sceneRoot.highQuality ? 3 : 2
            aoDither: true

            exposure: sceneRoot.environmentPreset.exposure
            whitePoint: sceneRoot.environmentPreset.whitePoint
            colorAdjustmentsEnabled: true
            adjustmentSaturation: sceneRoot.environmentPreset.saturation
            vignetteEnabled: !sceneRoot.lowQuality
            vignetteColor: "#180f0a"
            vignetteStrength: 16.0
            vignetteRadius: 0.095

            glowEnabled: sceneRoot.highQuality
            glowHDRMinimumValue: 2.0
            glowIntensity: 0.14
            glowBlendMode: ExtendedSceneEnvironment.Screen

            // Keep the playing surface sharp through normal turns and overhead views.
            depthOfFieldEnabled: sceneRoot.highQuality && (sceneRoot.titleReelActive
                                 || sceneRoot.match.cinematicCameraActive
                                 || sceneRoot.cameraPreset === "inspect")
            depthOfFieldFocusDistance: sceneRoot.finalCamPos.minus(sceneRoot.finalCamTarget).length()
            depthOfFieldFocusRange: sceneRoot.match.cinematicCameraActive ? 85 : 155
            depthOfFieldBlurAmount: 2.5
            tonemapMode: SceneEnvironment.TonemapModeAces
        }

        PerspectiveCamera {
            id: mainCamera
            fieldOfView: sceneRoot.finalCamFov
            clipNear: 10
            clipFar: 4000
            position: sceneRoot.finalCamPos.plus(sceneRoot.match.captureOffset)

            function syncLook() {
                lookAt(sceneRoot.finalCamTarget.plus(sceneRoot.match.captureOffset))
            }
            Component.onCompleted: syncLook()
            onPositionChanged: syncLook()
            Connections {
                target: sceneRoot
                function onFinalCamTargetChanged() { mainCamera.syncLook() }
            }
        }

        DirectionalLight {
            eulerRotation: sceneRoot.environmentPreset.keyRotation
            brightness: sceneRoot.environmentPreset.keyPower
            color: sceneRoot.environmentPreset.keyColor
            castsShadow: true
            shadowMapQuality: sceneRoot.lowQuality ? Light.ShadowMapQualityMedium
                              : (sceneRoot.highQuality ? Light.ShadowMapQualityVeryHigh : Light.ShadowMapQualityHigh)
            softShadowQuality: sceneRoot.lowQuality ? Light.PCF4 : (sceneRoot.highQuality ? Light.PCF16 : Light.PCF8)
            pcfFactor: 0.65
            shadowFactor: sceneRoot.environmentPreset.shadow
            shadowMapFar: 540
            shadowBias: 0.3
        }

        // Diffuse bounce and grazing light on the inlay bevels.
        DirectionalLight {
            eulerRotation: Qt.vector3d(-28, 38, 0)
            color: sceneRoot.environmentPreset.fillColor
            brightness: sceneRoot.environmentPreset.fillPower
        }

        DirectionalLight {
            eulerRotation: Qt.vector3d(-14, 132, 0)
            color: sceneRoot.environmentPreset.rimColor
            brightness: sceneRoot.environmentPreset.rimPower
        }

        // Shared geometries and PBR inlay materials (crisp relief on board inlays, steady low shimmer on dice).
        SetGeometry { id: boardGeo; asset: "Board" }
        SetGeometry { id: dieGeo; asset: "Die" }
        SetGeometry { id: counterGeo; asset: "Counter" }
        SetGeometry { id: skyDomeGeo; asset: "SkyDome" }

        // Crisp full-resolution 360-degree panorama dome centered on the camera (no cubemap blockiness!).
        Model {
            visible: !!sceneRoot.environmentPreset.panorama
            geometry: skyDomeGeo
            position: mainCamera.position
            castsShadows: false
            receivesShadows: false
            materials: PrincipledMaterial {
                lighting: PrincipledMaterial.NoLighting
                cullMode: PrincipledMaterial.NoCulling
                baseColorMap: panorama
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
            preset: sceneRoot.environmentPreset
            reducedMotion: sceneRoot.match.reducedMotion
        }

        // The reconstructed British Museum Ur board (1928,1009.378) with bump-mapped inlays.
        Model {
            geometry: boardGeo
            castsShadows: true
            receivesShadows: true
            materials: [matTimber, matBitumen, matShell, matLapis, matRed, matInk]
        }

        // Keep the light in the scene. Changing the shader's light set on contact can
        // invalidate Qt Quick 3D's depth pass while it is rendering the board.
        SpotLight {
            id: glint
            property vector3d centre
            property real progress: 0
            position: Qt.vector3d(centre.x + 28 * (progress - 0.5), centre.y + 38, centre.z)
            eulerRotation.x: -90
            color: "#ffdfa4"
            coneAngle: 24
            innerConeAngle: 10
            brightness: sweep.running && !sceneRoot.match.reducedMotion && !sceneRoot.match.inTitleScreen
                        ? 1.6 * Math.sin(Math.PI * progress) : 0

            NumberAnimation on progress {
                id: sweep
                running: false
                from: 0; to: 1; duration: 330
            }
            Connections {
                target: sceneRoot.match
                function onRosettePulseChanged() {
                    const path = sceneRoot.match.lastMovePath
                    const at = path[path.length - 1]
                    glint.centre = Qt.vector3d(at.x, at.y, at.z)
                    sweep.restart()
                }
            }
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

        Repeater3D {
            model: sceneRoot.match.showRouteHints ? sceneRoot.match.previewPath : []
            delegate: Decal {
                id: dot
                required property int index
                required property var modelData
                visible: !modelData.isDestination
                motif: "Dot"
                diameter: 12
                property real reveal: 0
                readonly property real amount: sceneRoot.match.reducedMotion ? 1 : reveal
                opacity: amount
                position: Qt.vector3d(modelData.x, modelData.y + 0.45 + (1 - amount) * 3, modelData.z)
                SequentialAnimation on reveal {
                    running: dot.visible && !sceneRoot.match.reducedMotion
                    PauseAnimation { duration: dot.index * 30 }
                    NumberAnimation { from: 0; to: 1; duration: 145; easing.type: Easing.OutCubic }
                }
            }
        }

        // A committed selection takes priority. Only that marker can confirm a move.
        Node {
            id: beacon
            readonly property bool chosen: sceneRoot.match.selectedFrom >= 0 && sceneRoot.match.previewTo >= 1
            readonly property var preview: dragHandler.playableDisc?.targetMove
            readonly property bool bearingOff: chosen ? sceneRoot.match.previewIsExit : !!preview?.exit
            readonly property bool capture: chosen ? sceneRoot.match.previewIsCapture : !!preview?.capture
            readonly property bool rosette: chosen ? sceneRoot.match.previewIsRosette : !!preview?.rosette
            visible: chosen || !!preview
            position: chosen ? sceneRoot.match.previewDestPos : (preview?.position ?? Qt.vector3d(0, 0, 0))
            eulerRotation.y: bearingOff && sceneRoot.match.activeSide === 0 ? 180 : 0

            property real shimmer: 1
            SequentialAnimation on shimmer {
                running: beacon.chosen && !sceneRoot.match.reducedMotion
                loops: Animation.Infinite
                NumberAnimation { from: 1; to: 0.78; duration: 780; easing.type: Easing.InOutSine }
                NumberAnimation { from: 0.78; to: 1; duration: 780; easing.type: Easing.InOutSine }
            }

            Decal {
                objectName: beacon.bearingOff ? "exit:" + sceneRoot.match.activeSide : "dest"
                motif: beacon.bearingOff ? "Exit" : beacon.capture ? "Capture" : beacon.rosette ? "Rosette" : "Ring"
                pickable: beacon.chosen
                opacity: !beacon.chosen ? 0.58 : sceneRoot.match.reducedMotion ? 1 : beacon.shimmer
                y: 0.55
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
                required property var moveTarget
                required property bool selected
                required property bool hinted

                required property vector3d poseRotation
                required property real poseScaleY
                required property real groundY
                readonly property real hopLift: Math.max(0, posY - groundY)

                position: Qt.vector3d(posX, posY, posZ)

                // Keep the shadow flat and on the supporting surface as the disc tilts.
                Model {
                    source: "#Rectangle"
                    position: Qt.vector3d(2.0, -pieceNode.hopLift + 0.22, 2.2)
                    eulerRotation.x: -90
                    scale: Qt.vector3d(0.32 + pieceNode.hopLift * 0.006,
                                       0.32 + pieceNode.hopLift * 0.006,
                                       1.0)
                    opacity: Math.max(0, 1 - pieceNode.hopLift / 18) * (sceneRoot.lowQuality ? 0.92 : 0.48)
                    castsShadows: false
                    receivesShadows: false
                    materials: [matContactShadow]
                }

                readonly property bool hovered: dragHandler.playableDisc === disc && !selected
                property real hoverLift: hovered && !sceneRoot.match.reducedMotion ? 1.5 : 0
                Behavior on hoverLift {
                    enabled: !sceneRoot.match.reducedMotion && !pieceNode.selected && disc.playable
                    NumberAnimation { duration: 120; easing.type: Easing.OutCubic }
                }

                Decal {
                    visible: disc.playable
                    motif: "Pool"
                    y: 0.38 - pieceNode.hopLift
                    tint: pieceNode.hinted ? "#64ffb3" : pieceNode.selected ? "#5bbaff"
                          : pieceNode.hovered ? "#fff2a4" : "#ffbc44"
                    diameter: pieceNode.hovered || pieceNode.selected ? 37 : 34
                    opacity: pieceNode.hovered || pieceNode.selected ? 1 : 0.8
                }

                CounterDisc {
                    id: disc
                    targetMove: pieceNode.moveTarget
                    stepNumber: pieceNode.step
                    y: pieceNode.hoverLift
                    objectName: "counter:" + pieceNode.pieceId
                    geometry: counterGeo
                    eulerRotation: pieceNode.poseRotation
                    scale: Qt.vector3d(1, pieceNode.poseScaleY, 1)
                    pickable: true
                    castsShadows: true
                    receivesShadows: false
                    materials: pieceNode.side === 1 ? [matShell, matLapis] : [matShale, matTip]
                }
            }
        }

        // Follow the bevel of the lifted disc without changing its pick surface.
        Decal {
            readonly property CounterDisc disc: dragHandler.playableDisc
            visible: !!disc && disc.stepNumber !== sceneRoot.match.selectedFrom
            position: disc ? disc.scenePosition.plus(Qt.vector3d(0, 4.86, 0)) : Qt.vector3d(0, 0, 0)
            motif: "Pool"
            diameter: 29
            tint: "#fff0ad"
            opacity: 0.52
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

                // A die has a small footprint, especially in the low cinematic camera.
                Model {
                    source: "#Rectangle"
                    y: 0.12 - dieNode.y
                    eulerRotation.x: -90
                    scale: Qt.vector3d(0.25, 0.25, 1)
                    opacity: Math.max(0, 0.9 - dieNode.y * 0.05)
                    castsShadows: false
                    receivesShadows: false
                    materials: [matContactShadow]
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
        hoverEnabled: true
        cursorShape: dragging ? Qt.ClosedHandCursor : canClick ? Qt.PointingHandCursor : Qt.ArrowCursor

        readonly property bool canHover: enabled && containsMouse && !dragging && !sceneRoot.cameraMoving
                                         && !sceneRoot.match.inTitleScreen && sceneRoot.match.humanTurn
                                         && !sceneRoot.match.moveAnimating && !sceneRoot.match.isRolling
        property Model hoverHit: null
        readonly property CounterDisc hoveredDisc: hoverHit as CounterDisc
        readonly property CounterDisc playableDisc: hoveredDisc?.playable ? hoveredDisc : null
        readonly property bool canClick: !!playableDisc || hoverHit?.objectName === "dest"
                                        || (sceneRoot.match.previewIsCapture
                                            && hoveredDisc?.stepNumber === sceneRoot.match.previewTo)
                                        || !!hoverHit?.objectName.startsWith("exit:")
                                        || (hoverHit?.objectName === "dice" && sceneRoot.match.canRoll)
        property bool pickPending: false

        // Coalesce events into one ray cast and sleep while the pointer is still.
        function requestPick() {
            pickPending = canHover
            if (!canHover)
                hoverHit = null
        }
        onCanHoverChanged: requestPick()
        onWidthChanged: requestPick()
        onHeightChanged: requestPick()
        FrameAnimation {
            running: dragHandler.pickPending
            onTriggered: {
                dragHandler.pickPending = false
                dragHandler.hoverHit = view3d.pick(dragHandler.mouseX, dragHandler.mouseY).objectHit
            }
        }
        Connections {
            target: sceneRoot.match
            function onStateChanged() { dragHandler.requestPick() }
            function onSelectionChanged() { dragHandler.requestPick() }
        }
        Connections {
            target: sceneRoot
            function onUserCameraPosChanged() { dragHandler.requestPick() }
            function onUserCameraTargetChanged() { dragHandler.requestPick() }
        }
        onCanceled: dragging = false

        property bool dragging: false
        property bool movedDuringPress: false
        property real pressX: 0
        property real pressY: 0
        property real lastX: 0
        property real lastY: 0
        property double lastSample: 0
        property real yawSpeed: 0
        property real pitchSpeed: 0

        onPressed: function(mouse) {
            pressX = mouse.x
            pressY = mouse.y
            lastX = mouse.x
            lastY = mouse.y
            movedDuringPress = false
            if (mouse.button === Qt.RightButton || sceneRoot.cameraPreset === "inspect") {
                // Grab the current orientation even halfway through a previous glide.
                yaw.target = yaw.value
                pitch.target = pitch.value
                yawSpeed = pitchSpeed = 0
                lastSample = Date.now()
                dragging = true
            }
            if (sceneRoot.openingIntroActive)
                sceneRoot.openingIntroActive = false
        }

        onPositionChanged: function(mouse) {
            if (!pressed) {
                requestPick()
                return
            }
            var dx = mouse.x - lastX
            var dy = mouse.y - lastY
            lastX = mouse.x
            lastY = mouse.y

            if (Math.abs(mouse.x - pressX) + Math.abs(mouse.y - pressY) > 6)
                movedDuringPress = true

            if (dragging && !sceneRoot.match.cinematicCameraActive) {
                const now = Date.now()
                const dt = Math.max(1, now - lastSample) / 1000
                lastSample = now
                const weight = 1 - Math.exp(-dt / 0.045)
                yawSpeed += weight * (-dx * 0.36 / dt - yawSpeed)
                pitchSpeed += weight * (dy * 0.32 / dt - pitchSpeed)
                yaw.target -= dx * 0.36
                pitch.target = Math.max(-22, Math.min(86, pitch.target + dy * 0.32))
            }
        }

        onReleased: function(mouse) {
            const glide = dragging && movedDuringPress && Date.now() - lastSample < 80
            dragging = false
            if (glide && sceneRoot.animateCamera) {
                yaw.coast(Math.max(-240, Math.min(240, yawSpeed)), -Infinity, Infinity)
                pitch.coast(Math.max(-150, Math.min(150, pitchSpeed)), -22, 86)
            }
            requestPick()
            if (mouse.button !== Qt.LeftButton || movedDuringPress)
                return

            if (sceneRoot.match.isRolling) {
                sceneRoot.match.skipDiceAnimation()
                return
            }

            if (sceneRoot.match.moveAnimating) {
                sceneRoot.match.skipMoveAnimation()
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
            const next = sceneRoot.zoom * factor * sceneRoot.presetDistance
            sceneRoot.zoom = Math.max(70, Math.min(1450, next)) / sceneRoot.presetDistance
        }
    }
}
