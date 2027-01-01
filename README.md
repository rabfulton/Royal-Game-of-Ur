# The Royal Game of Ur

Race seven counters across a 3D reconstruction of the Royal Game of Ur, supporting both Irving Finkel’s and James Masters’ rulesets.

![A local match on the inlaid board in the courtyard](screenshots/screenshot.png)

- Switch between **Finkel rules** (4 dice, 14 squares, safe central flower) and **Masters rules** (3 dice where all blank counts as 4, 16 squares, unsafe flowers).
- Play locally with two players or face the computer at four difficulty levels.
- Preview moves, ask for tactical advice and resume saved matches independently for each ruleset.
- Choose from five settings and three camera views, with an optional dice follow camera.

## Install

- **Windows & Linux (`.deb`, `.rpm`, Windows ZIP):** Download the latest package from [GitHub Releases](https://github.com/rabfulton/Royal-Game-of-Ur/releases).
- **Arch-based distributions:** Install [`royal-game-of-ur-git`](https://aur.archlinux.org/packages/royal-game-of-ur-git) from the AUR:

```sh
yay -S royal-game-of-ur-git
```

## Build on Linux

Requires a C++20 compiler, CMake 3.22+, Python 3.10+ and Qt 6.8+ with Quick, Quick 3D and Multimedia.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/royal-game-of-ur
```

To install the local build:

```sh
cmake --install build --prefix "$HOME/.local"
```
