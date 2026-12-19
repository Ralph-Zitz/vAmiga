#!/bin/sh
# Builds a version of vAmiga that has been optimized with profiles of real runs.
# The emulator needs about 15 percent less computation time than in a normal build.
#
#     GUI-Linux/optimize.sh [disk image ...]
#
# Windows open several times while the profiles are recorded. Disk images of games
# or demos make the profiles more realistic. The user's settings are not touched.
# The result is GUI-Linux/build/vamiga. Requires GCC.

set -e
source=$(cd "$(dirname "$0")" && pwd)
build=${BUILD_DIR:-$source/build}
work=$build/pgo
jobs=$(nproc)

rm -rf "$work"
mkdir -p "$work/home"

# Both steps must use the same directory, because the profiles are found by the names of the object files
cmake -S "$source" -B "$work/build" -DVAMIGA_PROFILE=generate -DVAMIGA_PROFILE_DIR="$work/profile"
cmake --build "$work/build" --target vamiga -j "$jobs"

record() {
    echo "Recording: $*"
    XDG_DATA_HOME="$work/home" XDG_CONFIG_HOME="$work/home" timeout 180 "$work/build/vamiga" --aros --benchmark 20 "$@" > "$work/result.json"
    grep -q '"powered": true' "$work/result.json" || { echo "The emulator did not run"; exit 1; }
}
record --panels dashboard
record --set AMIGA.WARP_MODE=1 --set AMIGA.WARP_BOOT=60
record --set CPU.REVISION=3
record --set LA.CONNECT=1 --set LA.PROBE0=1 --set LA.PROBE1=2 --panels inspector-Bus
record --set XRAY.MODE=1 --set XRAY.OVERLAY=1 --panels inspector-CPU
for disk in "$@"; do record "$disk"; done

cmake -S "$source" -B "$work/build" -DVAMIGA_PROFILE=use
cmake --build "$work/build" --target vamiga -j "$jobs"
cp "$work/build/vamiga" "$build/vamiga"
echo "Done: $build/vamiga"
