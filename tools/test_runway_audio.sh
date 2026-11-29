#!/usr/bin/env bash
# Host checks for the runway/audio continuation; no donor ROM uploads needed
# once the exact PrivateBuildData directory has been restored.
set -euo pipefail
cd "$(dirname "$0")/.."
data=$(realpath "${1:-../PrivateBuildData}")
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
cc -O2 -DWITH_AIRBORNE_PREVIEW -Isrc -I"$data" -fsanitize=undefined -fno-sanitize-recover=all tests/airborne_contains_host.c "$data/airborne_geometry_data.c" -o "$tmp/contains"
"$tmp/contains"
printf '.section .rodata\n.balign 4\n.global source_music_pcm,source_music_pcm_end\nsource_music_pcm:\n.incbin "%s/source_music.pcm"\nsource_music_pcm_end:\n.section .note.GNU-stack,"",@progbits\n' "$data" > "$tmp/music.s"
cc -O2 -DMUSIC_HOST_TEST '-D__attribute__(x)=' -Isrc -I"$data" tests/source_music_host.c "$tmp/music.s" -o "$tmp/music"
"$tmp/music"
bash tools/test_flight_replay.sh
