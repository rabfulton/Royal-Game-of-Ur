# Graphics, Environment and Motion Plan

A staged plan to improve how the Royal Game of Ur **looks** (light, materials, surroundings), how it **feels** (feedback, weight, readability) and how it **moves** (counters, dice and camera). It builds on the direction in [DESIGN.md](DESIGN.md): a quiet, sunlit table where the board is always the hero and the surroundings recede during play.

---

## 1. Where things stand

### Current priorities

Keep the existing lighting, colours, materials and scenery. The next pass focuses on play and display support.

1. Show the computer's chosen counter and destination during its existing 380 ms pause. Keep both indicators passive.
2. Vary the dice release and rebound rhythm. Tie extra impacts and occasional stone contact to the visible throw. Preserve the rolled result, camera duration, skip and clearance rules.
3. Try a short, skippable move towards the winning stacks, followed by the results panel. Reduced motion goes straight to the result.
4. Support fullscreen and scale the interface with the available window space. Keep the board at native resolution and check the smallest window with a saved game.
5. Measure real frame intervals on integrated and discrete graphics. Aim for 60 fps at 1920×1080 on Medium on Intel integrated graphics. Check 2560×1440 too. Identify the actual renderer before recording results.

Keep immediate access to the title menu and click-to-confirm play. Defer the drawer, drag controls, idle camera motion, new environment layers and further art changes.

### Implemented

- The table surface was upgraded to a 2K (`2048×2048`) four-plank atlas matching `Table.glb`'s four modelled planks (~10× higher texel density), with crisp wood fibers, open pores, latewood relief, signed-distance physical scratches, seasoning checks and dice dings driven by a Scharr normal map, roughness map, and Qt Quick 3D Parallax Occlusion Mapping (`Table_height.png`, enabled on Medium and High quality).
- User settings persist across launches via `QSettings` (environment, graphics quality, board finish, `Dice Camera` with `Every Roll` / `First Roll` / `Off` to disable cinematic camera following on dice rolls, music/effects volume, route hints, fast counter moves, reduced motion, two-player seat rotation, and AI difficulty).
- Each player has their own set of four dice resting on their side of the board (`+Z` for Light Shell, `-Z` for Dark Shale). Each side casts from their own near-left edge through the open corridor between their reserve and finished stacks, only the most recent roller's dice display scoring glints, and the close-up camera frames whichever side is rolling from either seat (with camera rotation on or off).
- Local two-player games rotate the view to the active player by default, and rolling mid-rotation completes cleanly onto the incoming seat even if skipped immediately. Players can disable rotation, and computer games keep the human viewpoint throughout the computer's turn (including dice rolls).
- Counters follow the board route. Camera presets use a spring-driven orbit. Dice animation advances with rendered frames.
- Environment presets use HDR lighting, quality-dependent ambient occlusion and scene-wide shadows. Shadow coverage extends to the camera’s far clipping plane. The old counter shadow decals are gone.
- A modelled plank table, date bowl, cup, mat, workshop tools and other furnishings replace placeholder shapes. See [models and references](docs/models.md).
- Release packaging workflow ([release-packages.yml](.github/workflows/release-packages.yml)) and MIT + GPL-3.0-only licensing (`LICENSE`, `THIRD_PARTY_LICENSES.md`, `LICENSES/GPL-3.0-only.txt`) are in place.
- Unused textures currently kept in `assets/textures/` for a possible future environment pass: `Mudbrick_albedo.png`, `Mudbrick_normal.png`, `Reed_albedo.png`, `Reed_normal.png`, `Sky_courtyard.png` and `Sky_dusk.png`.

- Hover lift, shaped destination markers, staggered route dots, capture recoil and rosette glints are in place. F3 shows frame timing and `--capture-grid` renders the five environments at three camera presets.

## 2. Guiding principles

1. **The board is the hero.** Every change must keep all 20 squares readable from the table view in every setting. Surroundings get softer, darker or blurrier during play.
2. **Physical, not decorative.** Prefer real light, shadow and material response to glows and overlays. Effects should look as if they belong on a table, not on a screen.
3. **Weight and intention.** Pieces are small heavy objects made of stone and shell. Motion has anticipation, a follow-through and a settle, and its timing scales with distance.
4. **Respect the player's time.** Every animation can be skipped. Repeated actions such as bonus rolls and AI turns get faster versions. Reduced motion is honoured everywhere.
5. **Measure before and after.** Each phase ends with comparison screenshots and a frame-time check.

---

## 3. Original design notes

<details>
<summary>Historical proposals, including work already completed or deferred</summary>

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

</details>
