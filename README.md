# The Royal Game of Ur

Race seven counters across a 3D reconstruction of the Royal Game of Ur, following Irving Finkel’s rules.

![A local match on the inlaid board in the courtyard](screenshots/screenshot.png)

- Play locally with two players or face the computer at four difficulty levels.
- Preview moves, ask for tactical advice and resume a saved match.
- Choose from five settings and three camera views, with optional reduced motion.

## Build on Linux

Requires a C++20 compiler, CMake 3.22+, Python 3.10+ and Qt 6.8+ with Quick, Quick 3D and Multimedia.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/royal-game-of-ur
```

## Install on Linux

```sh
cmake --install build --prefix "$HOME/.local"
```
