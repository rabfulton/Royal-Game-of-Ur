#!/bin/sh
# Can also be run in a fresh runtime-only container after installing a package.
set -eu
output_dir=${1:?Expected smoke-test output directory}
package_format=${2:?Expected DEB or RPM}
mkdir -p "$output_dir"
echo "Checking installed files for $package_format..."
test -x /usr/bin/royal-game-of-ur
test -f /usr/share/icons/hicolor/scalable/apps/royal-game-of-ur.svg
test -f /usr/share/icons/hicolor/256x256/apps/royal-game-of-ur.png
test -f /usr/share/licenses/royal-game-of-ur/LICENSE
test -f /usr/share/licenses/royal-game-of-ur/THIRD_PARTY_LICENSES.md
test -f /usr/share/licenses/royal-game-of-ur/GPL-3.0-only.txt
# Minimal Debian/Fedora containers exclude /usr/share/doc/* except copyright; /usr/share/licenses stays installed.
if [ "$package_format" = DEB ]; then
  test -f /usr/share/doc/royal-game-of-ur/copyright
fi
echo "Validating desktop entry and shared library links..."
desktop-file-validate /usr/share/applications/royal-game-of-ur.desktop
ldd /usr/bin/royal-game-of-ur > "$output_dir/runtime-libraries.txt"
if grep -q 'not found' "$output_dir/runtime-libraries.txt"; then
  cat "$output_dir/runtime-libraries.txt" >&2
  exit 1
fi
echo "Running headless graphics smoke test..."
# Render one frame under Xvfb + Mesa llvmpipe to verify installed QML modules and resources.
xvfb-run -a -s "-screen 0 640x480x24" \
  env UR_NO_AUDIO=1 QT_QPA_PLATFORM=xcb QSG_RHI_BACKEND=opengl LIBGL_ALWAYS_SOFTWARE=1 \
  /usr/bin/royal-game-of-ur --smoke-test
echo "Installed package checks passed."
