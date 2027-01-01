# High graphics GPU profile — Royal Game of Ur

1 January 2027 · NVIDIA GeForce RTX 3060 Ti (GA104, 8 GB) · Manjaro Linux · NVIDIA 620.85.02 · Qt 6.12.1 · Release

The reference scene is Lamplit Room at the table, two players before the first throw, standard BoardLite mesh and visible HUD. The profile includes the two High changes in the working copy of `qml/BoardScene.qml` (Git base `45579b7`, file blob `584404d452a3e2e7fb72be0e77a4a93ea1214f0d`). The acceptance target is identical output, with at most a few pixels differing by one 8-bit channel step.

## What uses the GPU

**The default High frame takes 2.035 ms at 1920×1080 and 3.268 ms at 2560×1440 on desktop OpenGL.** Both sizes submit 585 draws and 354,904 triangles. GPU execution time measures work per rendered frame. Power consumption also depends on how often the game redraws, GPU clocks and other system activity. No wattage was measured.

- **Surface shading** takes 1.121 / 1.696 ms. One cedar table colour draw takes 0.622 / 1.021 ms, about 31% of each frame. Its 37,902 indices form 12,634 triangles. Removing wood parallax saves only 0.058 / 0.102 ms. The draw also pays for lighting, material evaluation and filtered shadows.
- **Shadow generation** takes roughly 0.153 / 0.154 ms across 374 draws. The lamp accounts for 318 face draws plus two atlas draws, about 0.104 ms in total at either size. The directional light uses 54 draws. Most of the cost of enabling shadows comes from sampling them while shading surfaces. Disabling directional shadows alone saves 0.488 / 0.823 ms across the frame.
- **Screen-space ambient occlusion (SSAO)** takes roughly 0.402 / 0.695 ms including its depth texture. A single full-screen draw accounts for most of that time.
- **The separate depth prepass helps** in this view. It takes 0.088 / 0.118 ms, yet removing it makes the frame 0.154 / 0.229 ms slower. Rejecting hidden fragments early saves more shading than the extra geometry costs.
- **Idle redraws** explain why a stationary Lamplit scene can keep the GPU busy. The flame continues to animate even before a roll. See the idle measurements below.

All paired times below use 1080p first and 1440p second. Whole-frame timings, pass timings, individual draw intervals and feature changes come from separate runs. They overlap and cannot be added together.

## OpenGL frame times by scene

Times are in milliseconds. P95 is the 95th percentile. Cedar is the focused interval for the cedar colour draw. Museum has no cedar draw. Both resolutions gave the same geometry counts for each scene.

| Scene | Draws | Triangles | 1080p median | 1080p P95 | 1080p cedar | 1440p median | 1440p P95 | 1440p cedar |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Lamplit · Table | 585 | 354,904 | 2.035 | 2.809 | 0.622 | 3.268 | 4.269 | 1.021 |
| Lamplit · Overhead | 585 | 354,904 | 2.099 | 2.682 | 0.757 | 3.495 | 4.185 | 1.252 |
| Lamplit · Inspect | 529 | 309,652 | 1.898 | 2.690 | 0.294 | 3.019 | 4.251 | 0.484 |
| Lamplit · Detailed board | 537 | 446,720 | 2.647 | 3.391 | 0.621 | 3.859 | 4.690 | 1.057 |
| Lamplit · Three scoring dice | 604 | 398,956 | 2.028 | 2.550 | 0.617 | 3.086 | 3.871 | 1.023 |
| Courtyard · Table | 270 | 170,448 | 1.684 | 2.397 | 0.438 | 3.049 | 3.954 | 0.725 |
| Courtyard · Inspect | 213 | 126,748 | 1.589 | 2.848 | 0.234 | 2.585 | 3.414 | 0.366 |
| Terrace · Table | 230 | 136,112 | 1.762 | 2.139 | 0.515 | 2.633 | 3.463 | 0.845 |
| Dusk · Table | 258 | 147,920 | 1.722 | 2.515 | 0.490 | 2.708 | 3.501 | 0.811 |
| Museum · Table | 227 | 91,154 | 1.390 | 1.987 | — | 2.189 | 2.986 | — |

The detailed board increases triangle count but skips the prepass, lowering the number of calls. Three scoring dice add 19 calls and 44,052 triangles overall. The nine glint spheres alone submit 4,900 triangles each. The net difference also includes other changes to that scene.

## Lamplit table by render pass

GPU timestamps in execution order. The ranges show P10–P90 across pass-instrumented frames. Resolve is a GPU operation with zero draw calls.

| Pass | Draws | Triangles | 1080p ms | P10–P90 | 1440p ms | P10–P90 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Depth for SSAO | 59 | 49,352 | 0.035 | 0.034–0.036 | 0.045 | 0.044–0.046 |
| Ambient occlusion | 1 | 2 | 0.368 | 0.368–0.371 | 0.650 | 0.649–0.655 |
| Directional shadow map | 54 | 29,746 | 0.048 | 0.048–0.049 | 0.049 | 0.048–0.050 |
| Lamp shadow face 1 | 53 | 29,744 | 0.014 | 0.014–0.015 | 0.014 | 0.014–0.015 |
| Lamp shadow face 2 | 53 | 29,744 | 0.012 | 0.011–0.012 | 0.012 | 0.011–0.012 |
| Lamp shadow face 3 | 53 | 29,744 | 0.009 | 0.009–0.010 | 0.009 | 0.009–0.010 |
| Lamp shadow face 4 | 53 | 29,744 | 0.022 | 0.022–0.023 | 0.022 | 0.022–0.023 |
| Lamp shadow face 5 | 53 | 29,744 | 0.010 | 0.010–0.010 | 0.010 | 0.010–0.011 |
| Lamp shadow face 6 | 53 | 29,744 | 0.009 | 0.009–0.010 | 0.009 | 0.009–0.010 |
| Lamp atlas front | 1 | 2 | 0.017 | 0.016–0.017 | 0.017 | 0.016–0.017 |
| Lamp atlas back | 1 | 2 | 0.010 | 0.009–0.010 | 0.010 | 0.009–0.010 |
| Depth prepass | 58 | 45,256 | 0.088 | 0.087–0.088 | 0.118 | 0.117–0.122 |
| Surface shading | 59 | 49,352 | 1.121 | 1.110–1.476 | 1.696 | 1.679–2.144 |
| 4× MSAA resolve | 0 | 0 | 0.086 | 0.085–0.089 | 0.288 | 0.125–0.942 |
| Glow horizontal | 1 | 2 | 0.032 | 0.032–0.033 | 0.050 | 0.049–0.051 |
| Glow vertical | 1 | 2 | 0.013 | 0.013–0.014 | 0.022 | 0.020–0.022 |
| Tone map and colour | 1 | 2 | 0.084 | 0.084–0.085 | 0.144 | 0.143–0.145 |
| Composite 3D view | 1 | 2 | 0.043 | 0.043–0.044 | 0.071 | 0.070–0.073 |
| HUD | 30 | 2,720 | 0.016 | 0.015–0.408 | 0.019 | 0.019–0.022 |

## Lamplit table draw calls by object

Fourteen counters with two subsets each and eight dice with two subsets each account for **440 of 585 calls (75.2%)**. Each subset appears in ten passes, including the six lamp faces. Instancing could reduce submission work, particularly on the CPU. The high call count alone is a poor guide to GPU time.

| Object or batch | Draws | Share of draws | Triangles across passes |
| --- | ---: | ---: | ---: |
| Counter | 280 | 47.9% | 171,360 |
| Die | 160 | 27.4% | 26,560 |
| Lamp | 40 | 6.8% | 17,920 |
| HUD batch | 30 | 5.1% | 2,720 |
| Jar | 20 | 3.4% | 29,080 |
| Cloth | 20 | 3.4% | 52,160 |
| Board shadow hull | 10 | 1.7% | 360 |
| Table | 9 | 1.5% | 45,786 |
| Fullscreen quad | 6 | 1.0% | 12 |
| BoardLite | 3 | 0.5% | 90 |
| Flame | 3 | 0.5% | 660 |
| SkyDome | 2 | 0.3% | 8,192 |
| Directional map clear | 1 | 0.2% | 2 |
| 3D view quad | 1 | 0.2% | 2 |
| Total | 585 | 100% | 354,904 |

## Feature costs from controlled changes

Each row changes one setting or group in the reference scene. **Positive numbers are milliseconds saved per frame. Negative numbers mean the change slowed the frame down.** Ranges give the minimum and maximum paired estimates. The production settings remain unchanged by these tests.

Each trial used four 58-frame blocks in baseline, variant, variant, baseline order. The estimate subtracts the mean of the two variant block medians from the mean of the two baseline block medians. There were two trials per setting and resolution, with four extra trials using 92-frame blocks for the variable 1080p PCF8 result. The table gives the median estimate. A small sample range is descriptive and does not establish statistical significance.

| Temporary change | 1080p ms saved | Range | Trials | 1440p ms saved | Range | Trials |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Directional shadows off | +0.488 | +0.486 to +0.489 | 2 | +0.823 | +0.818 to +0.828 | 2 |
| PCF16 to PCF8 | +0.250 | +0.098 to +0.584 | 6 | +0.444 | +0.443 to +0.445 | 2 |
| Lamp shadows off | +0.292 | +0.288 to +0.295 | 2 | +0.432 | +0.421 to +0.443 | 2 |
| Lamp light and its shadows off | +0.342 | +0.340 to +0.344 | 2 | +0.556 | +0.550 to +0.563 | 2 |
| Fill and rim off | +0.079 | +0.078 to +0.080 | 2 | +0.130 | +0.126 to +0.134 | 2 |
| Wood parallax off | +0.058 | +0.057 to +0.058 | 2 | +0.102 | +0.100 to +0.103 | 2 |
| Ambient occlusion off | +0.395 | +0.392 to +0.398 | 2 | +0.740 | +0.734 to +0.745 | 2 |
| AO sample rate 3 to 2 | +0.110 | +0.108 to +0.111 | 2 | +0.205 | +0.199 to +0.210 | 2 |
| Depth prepass off | -0.154 | -0.163 to -0.146 | 2 | -0.229 | -0.229 to -0.229 | 2 |
| 4× to 2× MSAA | +0.062 | +0.062 to +0.062 | 2 | +0.124 | +0.123 to +0.125 | 2 |
| MSAA off | +0.190 | +0.190 to +0.190 | 2 | +0.328 | +0.321 to +0.336 | 2 |
| Glow off | +0.073 | +0.073 to +0.074 | 2 | +0.158 | +0.158 to +0.158 | 2 |

Disabling a light also removes its shading and changes shader variants. Turning off a shadow removes both map generation and sampling. The measured differences include these interactions. For example, the lamp light and lamp shadow rows overlap. The small gain from removing fill and rim is an upper bound on the incentive to try a cheaper replacement in this scene, subject to measurement noise.

## Image comparisons and rejected shortcuts

These temporary comparisons use 1920×1080 Lamplit Table unless noted. A pixel counts once if any channel changed. The last column gives the largest absolute difference in one 8-bit channel.

| Experiment | Changed pixels | Maximum channel difference |
| --- | ---: | ---: |
| Disable table parallax | 1,340,409 | 132 |
| Reduce parallax steps from 6–16 to 4–8 | 24,357 | 25 |
| Disable height texture mipmaps | 0 | 0 |
| Reduce key light filtering from PCF16 to PCF8 | 63,338 | 27 |
| Disable cloth shadow casting | 29,441 | 77 |
| Disable lamp mesh shadow casting | 51,011 | 93 |
| Disable point light shadows | 834,833 | 212 |
| Reduce AO sample rate from 3 to 2 | 894,064 | 14 |
| Reduce MSAA from 4× to 2× | 33,319 | 195 |
| Remove square pick pads | 0 | 0 |
| Disable glow, Dusk Table | 1,098 | 22 |
| Disable glow, Courtyard Inspect | 10,174 | 83 |

### Assessment of the proposed changes

1. **Table relief.** The 2048² height map ranges from 0.173 to 0.792 with mean 0.627 and 99.5% of texels above 0.5. Qt samples explicit LOD 0 in its parallax loop. The shader variable named depth alone cannot establish whether the asset is inverted. Disabling height mipmaps matched pixels but gave no reliable frame-time benefit. Inverting, normalising, downscaling or restricting relief to close-ups would need new image validation. Even disabling parallax entirely saves only about 3% of the default frame.
2. **Post-processing.** The retained two glow passes take about 0.045 / 0.072 ms combined. Tone mapping takes 0.084 / 0.144 ms. A specialised tone mapper matched some scenes but gave inconsistent timing gains. Glow affects highlights away from the lamp and scoring dice. Keep HDR, exposure, colour grading, vignette and glow. Replacing them with inline lighting and a 2D overlay has no demonstrated parity.
3. **Shadows.** Lower filtering and dropping supposedly flat casters both exceed the image tolerance. Replacing the lamp with a spotlight changes light coverage and shadow projection. Changing the shadow range can also change the result. The six faces are relatively cheap here. Investigate equivalent filtering in the surface shader first.
4. **Depth.** The SSAO depth texture and the multisampled prepass serve different targets. Keep the conditional prepass. A table sorting bias alone has no verified equivalent performance benefit.
5. **SSAO and MSAA.** Reducing samples saves measurable time but fails the image check. The variable 1440p resolve deserves separate investigation before drawing conclusions about bandwidth.
6. **Pick pads, glints and instancing.** Removing the 20 nearly invisible pads saved no submitted geometry and broke all 20 table-centre square hit tests. Keep them. A billboard for the glints would need visual checks in motion. Instancing counters and dice needs correct picking, per-instance movement and material handling. Measure CPU submission time as well as GPU time.
7. **Fill and rim.** Baking the directional lights into the environment probe could change view-dependent highlights. No equivalent replacement was established.
8. **Idle animation.** Reducing ambient animation frequency could save substantial work during turns, with a trade-off in temporal smoothness. See below.
9. **Memory, geometry and composition.** Seventeen of eighteen meshes fit 16-bit indices. Converting those would save 257,352 bytes of index storage. This is an estimate, with no measured GPU-time gain. Removing unused tangent attributes, lazy-loading inactive resources, reducing table or dome tessellation and compressing textures remain proposals. Lossy compression and geometry changes need image tests. Switching the View3D to Underlay did not reliably eliminate a full pass.

## Nsight Graphics cross-check on Vulkan

Nsight Graphics 2026.4.1 (`/usr/bin/ngfx`) supplied GPU Trace timings for Qt markers on Vulkan. Each capture used 140 warm-up frames followed by 20 frames with the lamp live, normal GPU clocks, Ampere top-level triage and no screenshots. Median frame intervals were **8.00 / 8.29 ms**. Those intervals include gaps between frames. The markers omit some work, including resolve. Use the OpenGL whole-frame measurements above for the default backend.

Median marker durations and GPU throughput percentages follow. SM denotes streaming multiprocessors, L1/TEX the first-level cache and texture units, and DRAM external memory. These activity percentages can overlap.

| Vulkan marker | 1080p ms | SM | L1/TEX | DRAM | 1440p ms | SM | L1/TEX | DRAM |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Quick3D depth texture | 0.032 | 0.7% | 1.8% | 34.2% | 0.042 | 0.5% | 1.4% | 38.1% |
| Quick3D SSAO map | 0.325 | 88.0% | 70.4% | 3.8% | 0.566 | 88.8% | 71.1% | 3.8% |
| Quick3D shadow map | 0.155 | 4.0% | 3.6% | 14.2% | 0.155 | 4.0% | 3.5% | 14.8% |
| Quick3D render Z prepass | 0.063 | 3.0% | 2.3% | 43.3% | 0.083 | 2.7% | 2.1% | 47.5% |
| Quick3D render opaque | 0.928 | 76.5% | 69.4% | 21.3% | 1.523 | 77.1% | 68.2% | 19.7% |
| Glow horizontal | 0.029 | 16.1% | 42.0% | 80.4% | 0.047 | 17.9% | 46.9% | 85.9% |
| Glow vertical | 0.012 | 19.7% | 70.6% | 2.2% | 0.019 | 22.1% | 80.0% | 2.5% |
| Tone map and colour | 0.083 | 78.8% | 30.0% | 47.2% | 0.143 | 81.0% | 30.7% | 50.6% |
| Qt Quick scene render | 0.039 | 10.0% | 19.3% | 84.5% | 0.066 | 10.2% | 20.0% | 86.7% |

The Vulkan trace also places opaque shading and SSAO ahead of shadow map construction. At 1440p both expensive markers show much higher SM activity than DRAM throughput. This suggests investigating shader work before texture compression. The Nsight front-end hardware draw count had outliers and a median of 606. The OpenGL counts come from the actual recorded API calls on that backend.

## Idle redraws and power

In two 1.5-second desktop samples at 960×540 after warm-up, two players before the throw, Lamplit rendered 180 frames each time (120 fps). Courtyard rendered zero or one. The lamp's `FrameAnimation` in `qml/MesopotamiaBackdrop.qml` keeps the scene live. After a roll, `auraBreath` and `auraSpin` in `qml/BoardScene.qml` can continue during move selection. The selected counter's beacon also has a shimmer animation.

A possible opt-in experiment is to update ambient effects at 30 fps while the player is thinking and restore full speed for interaction, camera motion, moves and rolls. This changes motion smoothness and has not been implemented. Compare actual power and frame counts over a full turn before claiming a wattage reduction.

## High changes retained in the working copy

- `trimUnusedGlowLevels` in `qml/BoardScene.qml` retains the first glow blur pair and tone mapper. Qt built seven pairs while the tonemapper sampled only level one. This reduces the chain from 15 passes to three, removing 12 unused passes. The code checks the expected layout and leaves an unfamiliar chain intact.
- The depth prepass is enabled on High when depth of field is off and the detailed board is inactive. Low and Medium keep their prior settings.

The earlier nine-case comparison measured average GPU time reductions of **6.6% at 1080p and 4.6% at 1440p**, with the best result around 15% in Museum. Inspect results varied. These gains are already included in the profiled build.

The final paired comparison matched all 30 static captures (five environments × three cameras × two resolutions) and 600 sampled title and roll animation frames exactly. Earlier dice-camera trials showed occasional one-step differences. A separate frustum-culling experiment changed shadows and was discarded. All eight tests and QML lint passed during the optimisation work.

## Measurement method and limits

- Desktop OpenGL used `QQuickRenderControl` and `GL_TIMESTAMP` with fixed poses and lamp state. Alternating the sky sorting bias between 3500 and 3501 forced fresh 3D frames. The measurements exclude presentation and do not measure CPU submission time.
- Each scene used 320 warmed whole-frame samples, 100 separate pass samples, 90 focused draw samples and 40 samples with every draw timed. Per-draw instrumentation raised the reference frame from 2.035 to 2.610 ms at 1080p and from 3.268 to 3.682 ms at 1440p. Use the frame-only run for totals.
- Individual draw intervals in the CSV use microseconds. They include stalls and driver-related work. Tiny intervals approach timer granularity. Summing the individual medians overstates the frame cost.
- Object labels were inferred from packed mesh index counts and offsets. Reconstructed primitive and submitted vertex totals matched hardware counters in every case. Triangle strips include degenerate triangles.
- These results apply to this GPU, driver, Qt version and scene. Compare future variants at both resolutions with the same camera, lamp phase, board, HUD and animation state. Check both static and moving images before accepting a change.

## Local evidence

The tables above are self-contained. The linked files live in the ignored build directory and may disappear during a clean build. Preserve the ZIP separately if the raw evidence is needed later.

- [Interactive report](../build/frame-profile/index.html)
- [Archive with report, CSVs, traces and exports](../build/frame-profile/frame-profile.zip)
- [Whole frames and hardware counts](../build/frame-profile/frames.csv)
- [All passes by scene](../build/frame-profile/passes.csv)
- [Individual draws by scene](../build/frame-profile/draws.csv)
- [Feature comparisons](../build/frame-profile/features.csv)
- [Nsight marker statistics](../build/frame-profile/nsight.csv)
- [Native Nsight trace, 1920×1080](../build/frame-profile/markers-vulkan-1920/present_2027_01_01_18_48_24.ngfx-gputrace)
- [Native Nsight trace, 2560×1440](../build/frame-profile/markers-vulkan-2560/present_2027_01_01_18_48_31.ngfx-gputrace)
- [Profiling sources, scripts and logs](../build/frame-profile/work/)
