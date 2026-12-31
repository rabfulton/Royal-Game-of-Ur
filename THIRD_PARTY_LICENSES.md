# Third-Party Licenses and Notices

The original source code, build scripts, and original assets of **The Royal Game of Ur**
are licensed under the MIT License (see `LICENSE`).

Because the compiled application links against (on Linux) and redistributes (in the
Windows portable archive) **Qt Quick 3D**, which is licensed under the **GNU General Public
License v3.0 (GPL-3.0-only)**, binary distributions of this application are governed by the
terms of the GNU General Public License v3.0. The full license text is provided in
`LICENSES/GPL-3.0-only.txt`.

Complete corresponding source code for this application is available at:
https://github.com/rabfulton/Royal-Game-of-Ur

## Qt 6 Libraries

- **Project**: Qt 6 (The Qt Company Ltd. and contributors)
- **Source**: https://code.qt.io/
- **Modules used / redistributed**:
  - **Qt Quick 3D** (`Qt6Quick3D`, `Qt6Quick3DRuntimeRender`, `Qt6Quick3DAssetImport`,
    `Qt6Quick3DHelpers`, and related QML plugins): **GPL-3.0-only** (or commercial Qt license)
  - **Qt Base** (`Qt6Core`, `Qt6Gui`, `Qt6Network`, `Qt6OpenGL`), **Qt Declarative**
    (`Qt6Qml`, `Qt6Quick`), **Qt Multimedia** (`Qt6Multimedia`), **Qt Shader Tools**
    (`Qt6ShaderTools`), and **Qt Quick Timeline** (`Qt6QuickTimeline`):
    **LGPL-3.0-only OR GPL-3.0-only** (or commercial Qt license)

## Microsoft Visual C++ Runtime (Windows packages only)

- **Component**: Microsoft Visual C++ Redistributable runtime DLLs (`vcruntime140.dll`,
  `vcruntime140_1.dll`, `msvcp140.dll`, and related UCRT/CRT libraries deployed alongside
  `bin/royal-game-of-ur.exe` in Windows ZIP packages)
- **Copyright**: Microsoft Corporation
- **Terms**: Redistributed under the Microsoft Visual Studio Redistributable license terms
  for software built with Visual Studio.

## Original Game Assets

All 3D models (`assets/models/`), surface textures (`assets/textures/`), light probes
(`assets/probes/`), and music/audio assets (`assets/music/`) are original or procedurally
generated for this project (see `docs/models.md` and `docs/music.md`). No third-party
museum photographs or third-party meshes are bundled.
