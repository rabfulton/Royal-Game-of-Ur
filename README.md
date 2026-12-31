# The Royal Game of Ur

A Linux-first desktop game using C++20, Qt Quick 3D and QML. See [the game design](DESIGN.md) for the historical references, rules, tutorial, art direction and roadmap.

![Blender studio render of the reconstructed board and four dice](docs/ur-set.png)

**Current state** — playable 3D Royal Game of Ur with the inlaid British Museum board, fourteen sculpted five-dot shell and shale counters, four physically tumbled tetrahedral dice with a skippable cinematic dice camera, portable C++20 Finkel rules and JSON replay/save-resume, local two-player mode, and a four-level expectiminimax computer opponent with tactical **Explain Move** advice. The [adaptive score](docs/music.md) follows the match and adds a lyre flourish on each cast. Guided tutorial lessons are next.

[Board model](assets/models/Board.glb) · [Counter model](assets/models/Counter.glb) · [Die model](assets/models/Die.glb) · [Dice close-up](docs/ur-dice.png) · [Model notes and rebuild instructions](docs/models.md)

## Linux build

Use CMake 3.22 or later, a C++20 compiler, Python 3.10 or later (standard library only) and Qt 6.8 or later with Qt Quick, Qt Quick 3D and Qt Multimedia. From the project root, run

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/royal-game-of-ur
```

## Graphics and comparisons

Use **Settings → Graphics** during a match and press **F3** to toggle the frame rate and frame time. Medium is the default for each session. Press **Escape** during a camera move or dice throw to skip it.

| Quality | Rendering |
| --- | --- |
| Low | 2× MSAA, medium shadow maps, no ambient occlusion or vignette |
| Medium | 4× MSAA, softer shadows, ambient occlusion and a subtle vignette |
| High | Higher shadow and occlusion quality, highlight bloom and depth of field for Inspect, the title reel and cinematic throws |

Run these commands on a graphical desktop. The capture window uses the fixed preview dice, freezes the lamp and hides the interface. It never starts a match or writes a save.

```sh
./build/royal-game-of-ur --capture-grid
./build/royal-game-of-ur --capture-grid screenshots/high high 2560x1440
./build/royal-game-of-ur --capture lamplit inspect screenshots/lamp.png high 1920x1080
```

The first command writes 15 images at 1920×1080 and a labelled `screenshots/grid.png`. Pass a different directory for each comparison to keep previous results. Both commands accept an optional quality (`low`, `medium`, `high`) and pixel size after the output path. For single images, choose a setting (`courtyard`, `terrace`, `dusk`, `lamplit`, `museum`) and a camera (`table`, `overhead`, `inspect`).

Tune the five lighting setups in [EnvironmentPresets.js](qml/EnvironmentPresets.js). The generated mudbrick and reed maps are reserved for future scenery. The old sky gradients remain as source references. None of these six PNGs are packaged in the game.

## Windows build

Coming soon.
