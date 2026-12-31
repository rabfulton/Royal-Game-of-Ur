#!/bin/sh
# Run only in the disposable distribution container used to build packages.
set -eu
case "${1:?Expected DEB or RPM}" in
  DEB)
    apt-get update
    DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
      build-essential cmake ninja-build git ca-certificates python3 \
      qt6-base-dev qt6-declarative-dev qt6-declarative-dev-tools \
      qt6-quick3d-dev qt6-multimedia-dev qt6-shadertools-dev qt6-shader-baker \
      qml6-module-qtquick qml6-module-qtquick-window \
      qml6-module-qtquick3d qml6-module-qtquick3d-helpers qml6-module-qttest \
      xvfb xauth libxcb-cursor0 libgl1 libegl1 libegl-mesa0 libgl1-mesa-dri libglx-mesa0 \
      dpkg-dev file desktop-file-utils
    ;;
  RPM)
    dnf install -y gcc gcc-c++ cmake ninja-build git ca-certificates python3 \
      qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtquick3d-devel \
      qt6-qtmultimedia-devel qt6-qtshadertools-devel \
      xorg-x11-server-Xvfb xorg-x11-xauth which mesa-dri-drivers mesa-libGL \
      rpm-build file findutils desktop-file-utils
    ;;
  *) echo "Expected DEB or RPM" >&2; exit 1 ;;
esac
