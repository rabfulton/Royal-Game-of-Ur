# Graphics, Environment and Motion Plan

A staged plan to improve how the Royal Game of Ur **looks** (light, materials, surroundings), how it **feels** (feedback, weight, readability) and how it **moves** (counters, dice and camera). It builds on the direction in [DESIGN.md](DESIGN.md): a quiet, sunlit table where the board is always the hero and the surroundings recede during play.

---

## 1. Where things stand

### Next priority — world space & living environment

Build out world-space mid-ground layers and subtle ambient motion behind the table (Phase 3): parallax mudbrick wall and swaying reed screen (using the unused `Mudbrick_*` and `Reed_*` textures kept in `assets/textures/`), plus subtle dust motes drifting slowly through the sunbeam.

### Implemented

- The table surface was upgraded to a 2K (`2048×2048`) four-plank atlas matching `Table.glb`'s four modelled planks (~10× higher texel density), with crisp wood fibers, open pores, latewood relief, signed-distance physical scratches, seasoning checks and dice dings driven by a Scharr normal map, roughness map, and Qt Quick 3D Parallax Occlusion Mapping (`Table_height.png`, enabled on Medium and High quality).
- User settings persist across launches via `QSettings` (environment, graphics quality, board finish, `Dice Camera` with `Every Roll` / `First Roll` / `Off` to disable cinematic camera following on dice rolls, music/effects volume, route hints, fast counter moves, reduced motion, two-player seat rotation, and AI difficulty).
- Each player has their own set of four dice resting on their side of the board (`+Z` for Light Shell, `-Z` for Dark Shale). Each side casts from their own near-left edge through the open corridor between their reserve and finished stacks, only the most recent roller's dice display scoring glints, and the close-up camera frames whichever side is rolling from either seat (with camera rotation on or off).
- Local two-player games rotate the view to the active player by default, and rolling mid-rotation completes cleanly onto the incoming seat even if skipped immediately. Players can disable rotation, and computer games keep the human viewpoint throughout the computer's turn (including dice rolls).
- Counters follow the board route. Camera presets use a spring-driven orbit. Dice animation advances with rendered frames.
- Environment presets use HDR lighting, quality-dependent ambient occlusion and scene-wide shadows. Shadow coverage extends to the camera’s far clipping plane. The old counter shadow decals are gone.
- A modelled plank table, date bowl, cup, mat, workshop tools and other furnishings replace placeholder shapes. See [models and references](docs/models.md).
- Release packaging workflow ([release-packages.yml](.github/workflows/release-packages.yml)) and MIT + GPL-3.0-only licensing (`LICENSE`, `THIRD_PARTY_LICENSES.md`, `LICENSES/GPL-3.0-only.txt`) are in place.
- Unused textures currently kept in `assets/textures/` for the upcoming world-space pass: `Mudbrick_albedo.png`, `Mudbrick_normal.png`, `Reed_albedo.png`, `Reed_normal.png`, `Sky_courtyard.png` and `Sky_dusk.png`.

All six test suites, QML lint and the graphics smoke test passed. The two-player camera was checked at 1920×1080 and 2560×1440, including reduced motion and the fixed-view option.

### Original assessment before implementation

The foundation is good. There is a reconstructed board in a GLB, PBR inlay materials with normal and roughness maps, a worn finish, four 4K panorama backdrops, a keyframed dice tumble with a cinematic camera and synced audio, and a title showcase reel. Most of the remaining gaps are in rendering polish, the environment around the table and how pieces move.

| Area | Current state | Gap |
| --- | --- | --- |
| Post-processing | Plain `SceneEnvironment`, MSAA and ACES ([BoardScene.qml](qml/BoardScene.qml#L262-L292)) | No AO, bloom, depth of field, vignette, colour grade or exposure control. Specular aliasing on shell is likely. |
| Image-based lighting | The light probe is the backdrop **JPEG** (LDR) | LDR probes give flat reflections and no bright sun lobe. Shell and lapis lack sparkle. |
| Lights | One shadowed key light, two unshadowed fill lights and a hard-coded `ambientColor` per setting, all in `switch` blocks | Hard to tune. The ambient term flattens the image. There are no per-setting presets. |
| Contact grounding | A fake contact shadow quad under each counter, a dice aura quad | They work, but SSAO would ground the board, counters and dice together. |
| Table and props | `#Cube`, `#Sphere` and `#Cylinder` primitives ([MesopotamiaBackdrop.qml](qml/MesopotamiaBackdrop.qml)) | The table edge is a hard box. Props read as placeholders, for example a cube for a shell blank. |
| Backdrop | A camera-locked sky dome showing a 4096×2048 panorama | There is no parallax and no movement. At 4K it gives about 11 px per degree, so it looks soft at a 28–38° FOV. The Museum setting is just a clear colour. |
| Unused assets | `Mudbrick_*`, `Reed_*`, `Sky_courtyard.png` and `Sky_dusk.png` ship but are never referenced | DESIGN.md calls for a moving reed screen and sunlit mudbrick, but neither is built. |
| Counter motion | A straight-line lerp from origin to destination (380 ms) plus one 18 mm hop ([BoardScene.qml](qml/BoardScene.qml#L590-L626)) | Counters cut corners instead of following the route. Every move has the same timing whatever its length. A captured counter slides home at the same moment the attacker arrives. There is no anticipation, settle or impact. |
| Dice motion | Analytic keyframes (two bounces, settle, rock) in [dice_physics.cpp](src/presentation/dice_physics.cpp) | It reads as convincing but could be more varied. Both a `QTimer` (16 ms) and a QML `FrameAnimation` can drive it, so frame pacing needs checking. |
| Camera | Cartesian `Vector3dAnimation` between presets | Interpolating positions cuts a chord through the orbit, so the camera dips toward the board on big yaw changes. There is no idle movement or focus change. |
| Feedback | Flat emissive cylinders for selectable, selected, hint and destination states | They look game-like rather than crafted. There is no hover state (`hoverEnabled: false`). |
| Opening and finale | `openingIntroActive` is just a flag. Victory is a HUD modal. | The drawer, counter set-out and a closing moment from DESIGN.md are missing. |

---

## 2. Guiding principles

1. **The board is the hero.** Every change must keep all 20 squares readable from the table view in every setting. Surroundings get softer, darker or blurrier during play.
2. **Physical, not decorative.** Prefer real light, shadow and material response to glows and overlays. Effects should look as if they belong on a table, not on a screen.
3. **Weight and intention.** Pieces are small heavy objects made of stone and shell. Motion has anticipation, a follow-through and a settle, and its timing scales with distance.
4. **Respect the player's time.** Every animation can be skipped. Repeated actions such as bonus rolls and AI turns get faster versions. Reduced motion is honoured everywhere.
5. **Measure before and after.** Each phase ends with comparison screenshots and a frame-time check.

---

## 3. The roadmap

```mermaid
flowchart LR
  P0["Phase 0: Baseline and tooling"] --> P1["Phase 1: Light and render"]
  P1 --> P2["Phase 2: Materials and assets"]
  P0 --> P4["Phase 4: Movement"]
  P2 --> P3["Phase 3: Living environment"]
  P4 --> P5["Phase 5: Feel and feedback"]
  P3 --> P6["Phase 6: Opening and finale"]
  P5 --> P6
  P6 --> P7["Phase 7: Quality tiers and polish"]
```

Phases 1–3 (look) and 4–5 (movement and feel) can run in parallel after Phase 0.

---

### Phase 0: Baseline and tooling (small)

You can't improve what you can't compare.

- **Screenshot harness:** add a `--capture <setting> <preset> <out.png>` command-line mode to `main.cpp`, or a debug key, that renders fixed camera presets for each of the five settings into `screenshots/`. Use it to produce before and after sets for every phase.
- **Frame-time overlay:** add a debug toggle such as F3 that shows FPS and frame time using `View3D.renderStats`.
- **Lighting presets in one place:** move the scattered `switch (environmentSetting)` blocks (key light, fills, probe exposure, table tint) into one `EnvironmentPreset` object per setting, either a QML singleton or a JS table. Every later phase depends on easy tuning.
- **Frame pacing audit:** check whether `m_diceTimer` and `FrameAnimation.stepDiceFrame` both advance the dice. Drive the dice from `FrameAnimation` only, using real frame time.
- **Asset audit:** decide whether to use or delete the unreferenced `Mudbrick_*`, `Reed_*` and `Sky_*.png` textures.

**Done when:** one command produces a 5×3 screenshot grid, frame time is visible and lighting values live in one file.

---

### Phase 1: Light and render pipeline (the biggest visual win)

Qt 6.8 is already required, so `QtQuick3D.Helpers.ExtendedSceneEnvironment` and the new shadow features are available.

1. **Switch to `ExtendedSceneEnvironment`:**
   - `aoEnabled` (SSAO) with a small `aoDistance` scaled to millimetres, which grounds the plaques, counters and dice. You can then retire or tone down `ContactShadow.png`.
   - `glowEnabled` with a high HDR threshold, so only the sun glint on shell and the oil lamp flame bloom. Keep it subtle.
   - `vignetteEnabled` (gentle) to pull the eye to the board.
   - `colorAdjustmentsEnabled` or `lutEnabled` with one LUT per setting: a warm afternoon for the Courtyard, an amber and teal split for Dusk, deep warm blacks for Lamplit, neutral for the Museum.
   - `depthOfFieldEnabled`, but **only** in the title reel, the dice cinematic and the inspect camera. Focus it on the target so the backdrop melts away. Leave it off in normal table play for readability.
   - `specularAAEnabled` to stop the shell and lapis normal maps from sparkling and crawling.
   - Expose `exposure` and `whitePoint` per preset instead of adjusting light brightness.
2. **HDR light probes:** generate small HDR (`.hdr` or `.ktx`) probes per setting, separate from the visible JPEG backdrops. They can be 1K, since only the lighting needs them. They need a real sun hotspot that matches the key light direction. Shell, polished lapis and the oiled timber will then show proper highlights.
3. **Shadows:** use the Qt 6.8 soft-shadow options (`softShadowQuality`, `pcfFactor`) for a sun-like penumbra that is sharp at contact and soft further away. Fit `shadowMapFar` tightly to the table so the shadow resolution goes where it matters. Consider letting the board cast a long raking shadow across the table at Dusk.
4. **Drop the flat ambient:** remove most of the `ambientColor` and let the IBL and fill lights do the work. Keep one subtle bounce fill per setting.
5. **Optional, later:** bake a lightmap for the static table and board (`bakeMode`, `Lightmapper`) for soft GI under the board edges.

**Done when:** before and after screenshots show grounded contact shadows, visible highlights on shell and lapis, a distinct colour mood per setting and no loss of square readability. Frame time stays within budget (see Phase 7).

---

### Phase 2: Materials and crafted assets

1. **Material tuning:**
   - Shell: lower roughness, use `clearcoatAmount` for the polished nacre sheen, and add a very faint warm subsurface tint through emissive or a tinted specular.
   - Lapis: use a roughness-map variation so the pyrite flecks catch light, which may need a small "fleck" mask texture.
   - Oiled timber: a low clearcoat that wears off at the corners in the worn finish.
   - Dark shale counters and dice: slightly glossy, with edge wear driven by the existing worn maps.
2. **Proper table mesh & close-up surface relief:** the modelled plank table (`Table.glb`) is in place, but its `1024×1024` textures look blurry up close and the surface marks read as flat painted brown lines rather than real depressions. Upgrade the table albedo, normal and roughness maps for crisp close-up grain and convincing carved nicks/wear hollows with real bump relief.
3. **Real props:** replace the placeholder primitives with low-poly modelled props, each on a regenerated GLB:
   - Dusk workshop: cut shell blanks with a curved profile, raw lapis lumps, a copper burin and bow drill, and shell offcuts and dust.
   - Lamplit room: an open terracotta saucer lamp with a wick, a small water jar and a cloth.
   - Courtyard: a reed mat edge, a clay cup and dates in a bowl.
   - Keep props at the **edge of the frame** in table view and check them against the sources, as DESIGN.md requires.
4. **Counter detail:** add a micro bevel on the counter rim for a crisp specular edge (per-die wear and tint variation are deferred to **Gilding the lily**).
5. **Board drawer:** model the working drawer that DESIGN.md calls for, if desired later.

**Done when:** no primitive shapes are visible in any setting, and the inspect camera holds up at close range.

---

### Phase 3: A living environment

Goal: the world breathes quietly behind the board but never competes with it.

1. **Layered parallax backdrop:** keep the panorama for the far sky and distance. Add 2–3 **mid-ground billboard or mesh layers** (a mudbrick wall, a doorway or palms, a reed screen) placed in world space, not locked to the camera, so the orbit and dice camera show real parallax. Use the unused `Mudbrick_*` and `Reed_*` textures here.
2. **Higher-detail backdrop near the horizon:** either upscale the panoramas to 8K, or crop a high-resolution band for the visible horizon and leave the zenith and nadir at low resolution.
3. **Ambient motion,** all disabled by reduced motion:
   - A reed screen swaying gently through a vertex-shader `CustomMaterial` driven by a time uniform (DESIGN.md's "reed screen moving gently").
   - Subtle dust motes drifting slowly through the sunbeam using `QtQuick3D.Particles3D`, sparse and understated, visible mainly in the low dice camera and warm sunlit settings.
   - Light leaves or cloud shadow drifting across the table in the Courtyard: a slowly scrolling gobo texture in the key light, or a projected decal.
   - Lamplit: replace the looping brightness animation with layered noise flicker, add slight point-light position jitter so shadows breathe, and add a heat shimmer above the flame.
   - Dusk: the sun lowers slowly over a long match by shifting the key light angle and colour a degree or two over about 20 minutes.
4. **Museum setting:** build a proper neutral environment with a soft studio gradient backdrop, a plinth instead of a table and a three-point light rig. The aim is even, readable light for studying the workmanship.
5. **Recede during play:** while it's the player's turn, slightly darken or desaturate the mid-ground (a few percent). Bring it back during the dice cinematic and the title reel.

**Done when:** a 30-second idle capture in each setting shows subtle life, and switching to reduced motion freezes all of it.

---

### Phase 4: Movement (counters, dice and camera)

This is where the "feel" comes from. Most of the work is in QML plus a small C++ API addition.

#### 4.1 Counters follow the route

- Expose a **path** for each move from `MatchController` as a list of world positions for each intermediate square. Most of this already exists in `previewPath`. Add a `lastMovePath` with `pieceId` and a `moveAnimating` flag so the controller waits until the animation finishes.
- Animate the counter **square by square** along the route:
  - Use a small hop for each square (6–8 mm) with a quick ease, or a single smooth slide for long moves when the player picks a "Fast" option.
  - Scale the timing with distance: about 110–140 ms per square, capped so a 4-square move stays under about 650 ms.
  - Add a short **lift** (anticipation, 80 ms) at the start and a **settle** at the end: a tiny overshoot down, about 0.6 mm of squash using the Y scale, and a click sound on landing.
  - Add a slight tilt in the direction of travel (2–4°) while moving, which returns flat on landing.
- Have counters **enter** from the reserve with a lift-and-place arc, and **exit** the board with an arc that stacks them neatly in the finished area.

#### 4.2 Captures with drama, not delay

- Sequence: the attacker arrives, there is a 60 ms pause on contact and the victim is **knocked**. It tips up a few degrees and pops up and backwards, then arcs home to its reserve slot, about 450 ms, with a slight spin and a landing click.
- Add a tiny camera impulse for captures, a ≤1.5 mm positional shake decaying over 200 ms, disabled under reduced motion.
- Play a short sound with the knock (it already exists as `playCounterPlace(... captures ...)`). Time it to the contact frame rather than to the move start.

#### 4.3 Rosette landing

- When a counter lands on a rosette, show a brief **light response**. The plaque's lapis catches a passing glint, done as an animated specular sweep or a short-lived spotlight, rather than a UI glow. A soft rosette shimmer sound marks the extra roll.

#### 4.4 Dice

- Keep the leisurely tabletop throw pace (no fast-roll mode needed). Players who prefer a fixed viewpoint can turn off cinematic camera following via **Settings → Dice Camera → Off** (persisted via `QSettings`).
- Extend the dice library: more variation in throw origin, spin axis and bounce count (1–3 bounces). Occasionally have a die bump another die (the clink audio event exists already).
- Trajectory clearance against the board footprint, reserves, finished stacks and resting dice is checked automatically in [controller_test.cpp](tests/controller_test.cpp). Each player has their own set of four dice resting on their side of the board.

#### 4.5 Camera

- **Interpolate in orbit space:** animate `orbitYaw`, `orbitPitch`, `orbitDistance` and `orbitFocus` instead of the final Cartesian position, so preset changes swing around the board rather than cutting through it. Take the shortest path when wrapping yaw.
- Use **critically damped springs** (a small `SpringAnimation` or a custom damper in `FrameAnimation`) for user orbit and zoom, so they have inertia and a gentle settle instead of fixed 500 ms tweens. Add momentum on drag release.
- Add a **subtle idle drift**: after about 8 s with no input, a slow ±1° breathing orbit. Stop it immediately on input or under reduced motion.
- **Focus assist:** when a counter is selected, nudge the focus about 10% toward the move's midpoint. Ease it back after the move.
- **Two-player half-turn:** animate the 180° turn as a smooth orbit swing over about 900 ms, never a cut.
- Cinematic dice camera: add a slight handheld noise (Perlin, very low amplitude) and a rack focus with depth of field from the dice to the board as they settle.

**Done when:** recorded clips show no corner-cutting, captures read clearly without slowing the game, preset changes orbit smoothly, and every animation has a skip path and a reduced-motion path.

---

### Phase 5: Feel and feedback

1. **Hover states:** enable hover picking, throttled to the frame. On hover, a selectable counter lifts by 1.5 mm and gains a soft rim light, and the cursor changes. Hovering a legal counter previews its destination faintly before any click.
2. **Crafted highlights:** replace the flat emissive cylinders with:
   - A soft **projected decal or light pool** on the plaque. This can be a feathered texture quad like `DieGlow.png`, multiplied into the surface rather than floating above it.
   - A destination marker that is an **engraved-looking ring** with a gentle shimmer. Keep the meaning in **shape** as well as colour, for accessibility: a ring for a normal move, a ring with notches for a capture, a rosette outline for a rosette and an arrow for an exit.
   - Route dots that settle onto the plaques in sequence, staggered by 30 ms, instead of appearing all at once.
3. **Drag-to-move** (DESIGN.md): lift the counter, have it follow the pointer projected on the board plane with lag and tilt, show snap previews on legal squares, and spring back on an illegal drop with the blocked reason.
4. **Turn handover:** a soft light shift toward the active player's side. A slight warm key-light rotation of 1–2° or a subtle rim on their reserve tells you whose turn it is without reading the HUD.
5. **HUD motion:** animate panel entry and exit (fade and 8 px rise, 180 ms), count up the roll total in step with each scoring die's glint, and give the turn banner a gentle cross-fade. Add a "home" counter tally that fills with a small animation.
6. **Haptic-style audio sync:** check that every visible impact has a sound on the same frame (counter land, capture knock, die bounce, drawer). Visual timing drives audio, not the other way round.
7. **AI pacing:** give the AI a short "consider" beat of 250–600 ms that varies with move difficulty. Briefly highlight the counter it chose before it moves, so the human can follow.

**Done when:** a first-time player can tell what is clickable, whose turn it is and what a move will do without reading text.

---

### Phase 6: Opening and finale

1. **Opening sequence** (skippable, about 6 s, DESIGN.md "The first minute"): sun crosses the table, the camera approaches, the **drawer slides out**, counters are lifted and placed in their reserve with a staggered arc, the dice tumble to a stop, and the camera settles into the table view. Drive it with a timeline (`Timeline` or `SequentialAnimation`) that can be skipped to its end state at any frame.
2. **Title reel:** replace the black "dip" fades with smooth cuts plus a short exposure breath, or a match-cut. Add depth of field and slower, longer shots. Randomise the shot order between visits.
3. **Victory:** the winner's last counter is set down with a heavier settle, the light warms slightly, the camera does a slow low orbit of the board with the finished stacks in view, and dust motes catch the light. Then the HUD modal fades in. Skippable.
4. **Return to title or new match:** counters sweep back into the drawer or reserve (reverse set-out) instead of resetting instantly.

---

### Phase 7: Quality tiers, optimisation and accessibility (later)

- **Graphics quality setting** (Low, Medium, High, persisted across launches; optional Auto later):
  - Low: no SSAO, glow or DoF, medium shadow quality, 2K backdrop and no particles.
  - High: everything on, very high shadows, 4K or 8K backdrop and MSAA 4×.
- **Budget:** 60 fps at 1080p on integrated graphics at Medium, and 144 fps capable at High on a mid-range discrete GPU. Track it with the Phase 0 overlay.
- **Texture memory:** compress the large PNG and JPEG textures to KTX2 or Basis where Qt supports it, and generate mipmaps offline. Check the release workflow ([release-packages.yml](.github/workflows/release-packages.yml)) in every tier.
- **Reduced motion:** audit every new animation. It must have an instant or cross-fade equivalent, with no camera shake, idle drift, particles or swaying.
- **Readability checks:** for each setting and tier, check the contrast between light and dark counters and the board, colour-blind simulations of the highlight states, and the overhead view at the minimum window size of 900×600.

---

### Gilding the lily (final polish)

Nice-to-have finishing touches once the table, world space and core polish are complete:

- **Per-die wear and variation:** vary the eight tetrahedral dice slightly per die (subtle tip wear, tiny mineral tint shift) so they don't look cloned at close range.
- **HUD polish:** gentle fade/rise transitions on popovers and modals, and staggered dice pip readouts in step with the settled dice.

---

## 4. Suggested order of work

| # | Milestone | Phases | Impact | Effort |
| --- | --- | --- | --- | --- |
| 1 | Screenshot harness, preset table, frame-pacing fix | 0 | Enabler | S |
| 2 | ExtendedSceneEnvironment: SSAO, LUTs, specular AA, vignette | 1 | ★★★ look | S |
| 3 | Counters follow the route, with settle and timing scaled to distance | 4.1 | ★★★ feel | M |
| 4 | Orbit-space camera interpolation and springs | 4.5 | ★★ feel | S |
| 5 | Capture knock-back sequence | 4.2 | ★★ feel | S–M |
| 6 | HDR probes and soft shadows | 1 | ★★ look | M |
| 7 | Hover states and crafted highlights | 5 | ★★ feel | M |
| 8 | Modelled table and props | 2 | ★★ look | M–L |
| 9 | Table close-up texture sharpness & physical bump/depression relief | 2 | ★★★ look | S–M |
| 10 | World-space parallax mid-ground, reeds, subtle dust motes in sunbeam, lamp flicker | 3 | ★★ atmosphere | M |
| 11 | Dice throw variety (preserving leisurely pace) | 4.4 | ★ feel | S–M |
| 12 | Victory presentation | 6.3 | ★★ delight | M |
| 13 | Optimisation, compression and quality-tier audit (later) | 7 | Robustness | M |
| 14 | Gilding the lily (per-die wear/tint variation, final micro-polish) | Final | ★ craft | S |

Milestones 2–5 are cheap and give the most visible improvement. Do them first.

---

## 5. Risks and open questions

- **Readability vs atmosphere:** SSAO, the vignette and the LUTs can darken the dark counters on the board. Every milestone must pass the readability check in Phase 7.
- **Integrated GPUs:** SSAO, DoF and soft shadows together may be expensive. Quality tiers must arrive before or with Phase 1 in practice.
- **Historical accuracy:** new props and architecture must be checked against sources and recorded in [docs/models.md](docs/models.md), with surviving features, inferences and artistic choices kept separate.
- **Controller coupling:** the move animation must gate game flow (AI turns, the next roll). Decide whether the controller waits on a QML "animation finished" signal or owns the timing itself. Owning it in C++ is simpler to test in [controller_test.cpp](tests/controller_test.cpp).
- **Open question:** should drag-to-move and the opening sequence be part of this effort or a separate interaction pass? I am not convinced about the opening sequence idea or drag to move. The opening sequence is fluff in my mind, just go straigth to the attract mode/menu, hopefully in milliseconds!
