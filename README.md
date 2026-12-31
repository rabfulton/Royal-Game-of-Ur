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

Run `./build/royal-game-of-ur`

## Windows build

Coming soon.