# Intel P630 draw profile

31 December 2026 · Courtyard · 1920×1080 · release build · Qt 6.12.1 · Mesa 26.3.2

**The most promising shadow change is to remove the board from the per-frame shadow map.** Its six material subsets alone account for 104,160 triangles per shadow pass. The ink and shell subsets account for 37,688 and 31,688 respectively. A simple board-shaped shadow caster could retain occlusion on nearby moving pieces. Baking fixed shadows onto the table is another option. Keep the pieces and dice dynamic.

## What the measurements cover

The physical P630 was disabled for this investigation. The captures use Qt Quick Render Control, an isolated Xvfb session and Mesa's Intel DRM shim for device `8086:9bc6`. The Intel Vulkan driver compiled shaders and recorded commands on the CPU. The shim does no GPU execution. These results measure submitted work, CPU recording intervals and static Intel shader code. **GPU milliseconds and FPS remain unmeasured.**

The previous windowed Low benchmark rebound to Medium when controller settings changed. The capture now sets quality on the controller. The corrected trace retains a 1024² shadow map at Low and a 2048² map at Medium. The earlier Low FPS values are unsuitable for comparison.

Each test took 66 offscreen steps at 1/60 second of simulated time. The first six frames were excluded. Table and cinematic shots gave the same draw and geometry counts for this portion of the opening roll. The scene excludes the HUD. Counts include the final four-vertex composite as a two-triangle strip. Copy, clear and resolve operations are separate from draws.

| Profile | Draws per frame | Triangles per frame | Shadow draws | Shadow triangles |
|---|---:|---:|---:|---:|
| Low, 2× MSAA | 130 | 322,814 | 64 | 159,358 |
| Low, moving casters only | 111 | 183,250 | 45 | 19,794 |
| Medium, 4× MSAA | 195 | 486,268 | 64 | 159,358 |
| Medium, moving casters only | 176 | 346,704 | 45 | 19,794 |

The experiment omitted the board, table, mat, cup and date bowl from shadow casting. It removed **139,564 triangles (87.6%)** from the shadow pass and left the colour and depth counts intact. The remaining pass includes 28 counter draws, 16 dice draws and a quad. No shadows were baked. This comparison excludes the cost of sampling a baked map, and the geometry savings do not predict the percentage of frame time saved. Static receivers still evaluate dynamic shadows.

## Where to measure next

- Medium adds a 64-draw depth pass with 163,452 triangles and a full-screen ambient occlusion pass. Test those together, then separately vary the shadow filter and MSAA.
- The common textured material appears in 49 Medium colour draws. Its cached SIMD8 variant has 1,832 instructions and 71 sampler instructions, versus 1,367 and 53 in the comparable Low shader. Medium changes multiple features including PCF8 versus PCF4. The comparison cannot isolate just the shadow filter.
- The Medium table surface has a height map and a third loop. The tone mapper is a single full-screen draw with 1,838 SIMD8 instructions and 64 sampler instructions in its binary. Branches, loops, screen coverage and SIMD selection affect execution. A single full-screen draw can merit more attention than many small meshes.
- Intel VTune sampled 176 ms of CPU time for a complete Medium table process, including startup and teardown. It attributed 102 ms to Qt's scene graph rendering and 32 ms to render control invalidation. The short process includes first-frame setup. The per-frame CPU figures below use separate instrumented driver runs.

## Reading the reports

[Baseline draws](../build-intel-profile/reports/draws.csv), [moving casters only](../build-intel-profile/reports/dynamic-only.csv) and [VTune hotspots](../build-intel-profile/reports/vtune-medium.csv) are local build artifacts.

Each draw row groups 60 samples by pass, mesh subset, occurrence, target, sample count and fragment shader. The example draw ID gives order in the first measured frame. Repeated counter and dice occurrences identify draw slots, not stable piece IDs. Mesh names come from index counts and offsets in the bundled models.

- `qrhi_call_median_ns` measures the CPU time around the Qt draw call. It excludes deferred execution. Very short calls are near the clock overhead.
- `anv_to_next_event_median_ns` measures the interval between a Mesa `INTEL_MEASURE=draw,cpu` marker and the next driver event. It includes intervening state setup and instrumentation. The composite is in a secondary command buffer with no comparable interval. Its field is blank. For Medium table shadows the median frame sum was 40.8 µs, falling to 28.2 µs with moving casters only.
- `fragment_id` identifies SPIR-V by the first eight BLAKE3 bytes in byte order. These matched cached ANV programs from the earlier physical P630 runs. Intel Graphics Assembler decoded Gen9 binaries. The driver supplied the instruction, loop, register and spill counts. Sampler sites count static sampler messages in SIMD8 code. No matched SIMD8 variant showed spills or fills.

## Hardware capture

The optional build uses Qt's private QRhi headers. Only use an already available P630 render node. Do not hot-load i915 into an active X11 desktop on this machine. The launcher checks access before starting, selects the Intel ICD and has a 90-second timeout. It never loads drivers or changes clocks.

```sh
cmake -S . -B build-intel-profile -G Ninja -DCMAKE_BUILD_TYPE=Release -DUR_INTEL_PROFILE=ON
cmake --build build-intel-profile --target royal-game-of-ur -j3
tools/profile_intel.sh medium table
tools/profile_intel.sh medium table --dynamic-only
```

Use `low` or `medium` and `table` or `cinematic`. The command renders straight to a texture. Qt needs a Vulkan-capable platform plugin for instance creation, so use an existing display or run the launcher with `xvfb-run -a`. Mesa writes per-draw GPU `time_us` into a new directory for each run. Check command batches and event indices since offscreen rendering has no presentation frame boundary. Exclude warm-up batches and compare repeated runs. Per-draw timestamp barriers can reduce overlap.
