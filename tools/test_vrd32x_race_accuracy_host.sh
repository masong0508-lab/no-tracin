#!/usr/bin/env bash
# Run from Source/; requires the owner-private generated headers and GCC/Clang.
set -euo pipefail
DATA=${1:-../PrivateBuildData}
OUT=${2:-build/host-race-accuracy}
mkdir -p "$OUT"
sed -E 's/^#define IWRAM_CODE.*/#define IWRAM_CODE/;s/^#define EWRAM_BSS.*/#define EWRAM_BSS/' src/gba.h > "$OUT/gba_host.h"
cc -O2 -ffunction-sections -fdata-sections -include "$OUT/gba_host.h" \
    -DWITH_VRD_32X_TRACKS -DWITH_VRD_SH2_SCENE -DWITH_VRD_SH2_VEHICLES \
    -DWITH_VRD_SH2_CAMERA -DWITH_VRD_SH2_BACKGROUND -DWITH_VRD_SH2_AI \
    -DWITH_VRD_SH2_BARRIERS -DWITH_VRD_SH2_ROUTE_CACHE -DWITH_VRD_SH2_HEIGHT_HALO -I src -I "$DATA" -Wl,--gc-sections \
    tests/vrd32x_race_host.c src/{car,softbody,tune,render,track,vrd32x_study,vrd32x_race,vrd32x_vehicle,vrd32x_sh2_scene}.c -o "$OUT/race"
"$OUT/race" air-projection
"$OUT/race" route-cache
cc -O2 -ffunction-sections -fdata-sections -include "$OUT/gba_host.h" -I "$DATA" tests/vrd32x_barrier_host.c -Wl,--gc-sections -o "$OUT/barriers"
cc -O2 -I src tests/vrd32x_ai_native_host.c -o "$OUT/ai-native"
"$OUT/ai-native"
"$OUT/barriers"
"$OUT/race"
for profile in arcade softbody edge-arcade edge-softbody; do "$OUT/race" "$profile"; done
