#!/usr/bin/env bash
# Run from Source/ with the privately generated cartridge assets.
set -euo pipefail
DATA=${1:-../PrivateBuildData}
OUT=${2:-build/host-world-scale}
mkdir -p "$OUT"
sed -E 's/^#define IWRAM_CODE.*/#define IWRAM_CODE/;s/^#define EWRAM_BSS.*/#define EWRAM_BSS/' src/gba.h > "$OUT/gba_host.h"
BASE=(-O2 -ffunction-sections -fdata-sections -include "$OUT/gba_host.h" -I src -I "$DATA" -Wl,--gc-sections -DWITH_VRD_SH2_VEHICLES -DWITH_VRD_STUNT_GARAGE -DWITH_VRD_RACE_GARAGE -DWITH_VRD_NATIVE_SCALE)
cc "${BASE[@]}" tests/vrd32x_native_scale_host.c src/vrd32x_vehicle.c -o "$OUT/native"
"$OUT/native"
cc "${BASE[@]}" -DWITH_VRD_32X_TRACKS -DWITH_VRD_SH2_SCENE -DWITH_VRD_SH2_CAMERA -DWITH_VRD_SH2_BACKGROUND -DWITH_VRD_SH2_AI -DWITH_VRD_SH2_BARRIERS -DWITH_VRD_SH2_ROUTE_CACHE -DWITH_VRD_SH2_HEIGHT_HALO \
  tests/vrd32x_race_host.c src/{car,softbody,tune,render,track,vrd32x_study,vrd32x_race,vrd32x_vehicle,vrd32x_sh2_scene}.c -o "$OUT/race"
"$OUT/race" air-projection
"$OUT/race" route-cache
for class in 0 1 2; do
    echo "CLASS=$class"
    VRD_HOST_CLASS=$class "$OUT/race" arcade
done
for class in 0 1 2; do
    echo "SOFTBODY CLASS=$class"
    VRD_HOST_CLASS=$class "$OUT/race" softbody
done
"$OUT/race" edge-arcade
"$OUT/race" edge-softbody
