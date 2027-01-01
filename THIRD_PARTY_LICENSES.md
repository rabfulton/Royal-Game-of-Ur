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

## Royal Game of Ur solution data

The endgame tables and trained evaluators in `assets/ai/` derive from
[RoyalUrModels](https://huggingface.co/sothatsit/RoyalUrModels) by Padraig Lamont
and Jeroen Olieslagers. The model repository designates the data as MIT licensed.
The [solution report](https://royalur.net/solved) describes how the authors computed
the values. This project extracts a subset of the Finkel and three-dice Masters
values and trains separate small networks for the remaining positions.

MIT License

Copyright (c) Padraig Lamont and Jeroen Olieslagers

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

## Original Game Assets

All 3D models (`assets/models/`), surface textures (`assets/textures/`), light probes
(`assets/probes/`), and music/audio assets (`assets/music/`) are original or procedurally
generated for this project (see `docs/models.md` and `docs/music.md`). No third-party
museum photographs or third-party meshes are bundled.
