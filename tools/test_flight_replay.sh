#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
flags=(-O2 -ffunction-sections -fdata-sections -Wl,--gc-sections '-D__attribute__(x)=' -Isrc -I../PrivateBuildData -fsanitize=undefined -fno-sanitize-recover=all)
cc "${flags[@]}" -DWITH_VRD_SH2_SCENE -DWITH_VRD_NATIVE_SCALE -DWITH_AIRBORNE_PREVIEW tests/airborne_projection_host.c -o "$tmp/proj"
"$tmp/proj"
cc "${flags[@]}" -DWITH_RD_SOURCE tests/rd_floor_mask_host.c -o "$tmp/floor"
"$tmp/floor"
cc "${flags[@]}" -DWITH_PRESENTATION -DWITH_AIRBORNE_PREVIEW -DWITH_VRD_NATIVE_SCALE tests/airborne_guided_host.c src/render.c src/airborne_geometry.c ../PrivateBuildData/airborne_geometry_data.c -o "$tmp/guided"
"$tmp/guided"
cc -O2 -DWITH_PRESENTATION -DWITH_RD_SOURCE -DWITH_RD_MODELS -Isrc -fsanitize=undefined -fno-sanitize-recover=all tests/replay_host.c src/replay.c -o "$tmp/replay"
"$tmp/replay"
