#!/bin/sh
# Can also be run in a fresh runtime-only container after installing a package.
set -eu
output_dir=${1:?Expected smoke-test output directory}
package_format=${2:?Expected DEB or RPM}
mkdir -p "$output_dir"
test -x /usr/bin/royal-game-of-ur
test -f /usr/share/licenses/royal-game-of-ur/LICENSE
test -f /usr/share/licenses/royal-game-of-ur/THIRD_PARTY_LICENSES.md
test -f /usr/share/licenses/royal-game-of-ur/GPL-3.0-only.txt
# Minimal Fedora containers may exclude %doc files; %license remains installed.
if [ "$package_format" = DEB ]; then
  test -f /usr/share/doc/royal-game-of-ur/copyright
  test -f /usr/share/doc/royal-game-of-ur/THIRD_PARTY_LICENSES.md
  test -f /usr/share/doc/royal-game-of-ur/README.md
fi
desktop-file-validate /usr/share/applications/royal-game-of-ur.desktop
ldd /usr/bin/royal-game-of-ur > "$output_dir/runtime-libraries.txt"
if grep -q 'not found' "$output_dir/runtime-libraries.txt"; then
  cat "$output_dir/runtime-libraries.txt" >&2
  exit 1
fi
# Render one frame under Xvfb + Mesa llvmpipe to verify installed QML modules and resources.
xvfb-run -a -s "-screen 0 1280x760x24" \
  env UR_NO_AUDIO=1 QT_QPA_PLATFORM=xcb QSG_RHI_BACKEND=opengl LIBGL_ALWAYS_SOFTWARE=1 \
  /usr/bin/royal-game-of-ur --smoke-test
