#!/usr/bin/env bash
# Collect Intel Mesa GPU timestamps from an existing P630 render node only.
set -eu
cd "$(dirname "$0")/.."
binary=build-intel-profile/royal-game-of-ur
icd=/usr/share/vulkan/icd.d/intel_icd.json
node=/dev/dri/by-path/pci-0000:00:02.0-render
if [[ ! -c "$node" || ! -r "$node" || ! -w "$node" || ! -r "$icd" ]]; then
    echo "No accessible Intel render device or Vulkan ICD. No driver changes made." >&2
    exit 1
fi
if [[ ! -x "$binary" ]]; then
    echo "Build with -DUR_INTEL_PROFILE=ON in build-intel-profile first." >&2
    exit 1
fi
out=$(mktemp -d "$PWD/build-intel-profile/measure.XXXXXXXX")
echo "$out"
export VK_DRIVER_FILES="$icd" QSG_RHI_BACKEND=vulkan QT_FORCE_STDERR_LOGGING=1
export XDG_CACHE_HOME="$out/cache"
export INTEL_MEASURE="draw,interval=1,file=$out/draws.csv"
timeout --kill-after=5s 90s "$binary" --profile-intel "$@"
if ! awk -F, 'NR == 1 && $NF != "time_us" {exit 1} $9 ~ /^draw/ && $NF > 0 {timed++}
             END {if (!timed) exit 1}' "$out/draws.csv"; then
    echo "No valid GPU draw timestamps in this run." >&2
    exit 1
fi
