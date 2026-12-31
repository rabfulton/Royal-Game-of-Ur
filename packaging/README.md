# Release packages

Linux packages link against the distribution's Qt 6.8+ runtime and embed all
game assets inside the executable. Windows ships as a self-contained portable
ZIP with the Qt 6 runtime, QML imports and MSVC runtime libraries deployed.

## Test a Windows build before release

Once this workflow is on the default branch, open **Actions → Release packages →
Run workflow**. Select the branch to test and leave the version at `v0.0.0-test`
or enter a release-style version. The manual run builds and verifies only the
Windows ZIP and uploads the `packages-Windows` artifact for seven days. It
leaves releases untouched.

The Windows build uses MSVC on Windows Server 2025 with Qt 6.8.3 (`Quick`,
`Quick3D`, `Multimedia`, `ShaderTools`, `QuickTimeline`), runs CTest and packs
the deployed tree with CPack. A separate verification job without Qt installed
extracts the ZIP and runs `bin/royal-game-of-ur.exe --smoke-test` under
Direct3D 11 WARP.

## Publishing a release

Commit and push the packaging files before creating the release tag. In GitHub,
create and **publish** a release with a tag such as `v0.1.0` or `v0.2.0-rc.1`.
Saving a draft or pushing a tag alone does not start the package workflow.

The workflow builds and tests these x86_64 packages:

| Asset | Build system | Intended baseline |
| --- | --- | --- |
| `.deb` | Debian 13 (Trixie) | Debian 13+ and compatible distributions with Qt 6.8+ (including Ubuntu 25.04+/26.04+) |
| `.rpm` | Fedora 44 | Fedora 44+; other RPM distributions are not validated |
| `*-windows-x86_64.zip` | Windows Server 2025, MSVC + Qt 6.8.3 | 64-bit Windows |
| `PKGBUILD` | Arch recipe | The exact source commit used for this release |
| `SHA256SUMS` | Checksums | All four assets above |

All builds and smoke tests must succeed before the workflow attaches assets to
the release. The Linux jobs install the built package inside the container,
validate the desktop entry and linked libraries, and run `--smoke-test` under
Xvfb with Mesa software rendering. Rerunning the workflow replaces existing
assets on that release. Packages are unsigned.

Release tags accept three numeric components with an optional leading `v` and an
optional dot-separated prerelease suffix. For example, `v1.2.3-rc.1` becomes
`1.2.3~rc.1` in DEB/RPM, `1.2.3pre.rc.1` in Arch and
`royal-game-of-ur-1.2.3-rc.1-windows-x86_64.zip` on Windows.
Release versions are read from the tag. The default source-build version is set
by `UR_VERSION` in CMake.

The workflow uses the repository's `GITHUB_TOKEN` with write permission only in
the final asset upload job. No extra release secret is required. The release tag
must contain the workflow and packaging files.

## Arch

For a release, download its attached `PKGBUILD` into an empty directory and run:

```sh
makepkg -si
```

The attached recipe pins the released commit. The repository recipe at
`packaging/arch/PKGBUILD` defaults to tag `v0.1.0`; update `pkgver` to build
another stable release, or use the generated recipe from that release.
`makepkg` requires Arch's normal `base-devel` tools. The VCS checksum is `SKIP`
because the source is Git; the release recipe selects the exact commit.

## Local Linux package checks

The scripts below install dependencies and the resulting package, so run them
**inside disposable Debian 13 / Fedora 44 containers**, not on your host:

```sh
sh packaging/install-build-deps.sh DEB
sh packaging/build-package.sh DEB 0.1.0 0.1.0
```

Use `RPM` in a Fedora 44 container. CPack writes packages to `dist/`. The CMake
packaging option `UR_BUILD_PACKAGES=ON` on Linux requires `/usr` as the install
prefix.

Linked library dependencies are detected from the binary by `dpkg-shlibdeps`
and RPM, with explicit Qt QML module runtime dependencies.
