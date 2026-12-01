#!/usr/bin/env bash
# Run from Source/; input directory contains privately generated headers.
set -euo pipefail
DATA=${1:-../PrivateBuildData}
OUT=${2:-build/replica}
# Never overwrite the preceding release with the unvalidated candidate.
# The normal dev.sh release command explicitly clears this switch.
EXPERIMENT=${NT_EXPERIMENT_BALANCED_SETTLE:-0}
ROM_NAME=NoTracin_Original_SH2_Maps.gba
case "$EXPERIMENT" in
  0) ;;
  1)
    if [[ $# -lt 2 || $(basename "$OUT") != experiment-balanced-settle-* || -e "$OUT" || -L "$OUT" ]]; then
      echo 'Experimental settling requires a fresh output directory named experiment-balanced-settle-*.' >&2
      exit 2
    fi
    ROM_NAME=NoTracin_Experimental_BalancedSettle.gba
    ;;
  2)
    if [[ $# -lt 2 || $(basename "$OUT") != experiment-conservative-settle-* || -e "$OUT" || -L "$OUT" ]]; then
      echo 'Conservative settling requires a fresh directory named experiment-conservative-settle-*.' >&2
      exit 2
    fi
    ROM_NAME=NoTracin_Experimental_ConservativeSettle.gba
    ;;
  3)
    if [[ $# -lt 2 || $(basename "$OUT") != experiment-mirror-frame-* || -e "$OUT" || -L "$OUT" ]]; then
      echo 'Mirror-frame settling requires a fresh directory named experiment-mirror-frame-*.' >&2
      exit 2
    fi
    ROM_NAME=NoTracin_Experimental_MirrorFrame.gba
    ;;
  4)
    if [[ $# -lt 2 || $(basename "$OUT") != experiment-deluxe-brake-* || -e "$OUT" || -L "$OUT" ]]; then
      echo 'Deluxe brake priority requires a fresh directory named experiment-deluxe-brake-*.' >&2
      exit 2
    fi
    ROM_NAME=NoTracin_Experimental_DeluxeBrake.gba
    ;;
  *) echo 'NT_EXPERIMENT_BALANCED_SETTLE must be 0, 1, 2, 3 or 4' >&2; exit 2 ;;
esac
export SOURCE_MUSIC=${SOURCE_MUSIC:-1}
python3 tools/verify_release.py --data "$DATA"
mkdir -p "$OUT"
for name in rd_cow_placements.h rd_loop_aid_bounds.h vrd32x_exact_contacts.h vrd32x_study_data.h vrd32x_study_tracks.h vrd32x_sh2_scene_data.h vrd32x_race_data.h vrd32x_ground_data.h vrd32x_vehicle_data.h vrd32x_stunt_vehicle_data.h vrd32x_race_vehicle_data.h vrd32x_native_scale_data.h vrd32x_camera_data.h vrd32x_background_data.h vrd32x_ai_data.h vrd32x_grid_data.h vrd32x_pit_data.h vrd32x_pit_crew_data.h vrd32x_barrier_data.h vrd32x_route_cache_data.h vrd32x_height_halo_data.h racedrivin_roads.h racedrivin_bounds.h racedrivin_models.h racedrivin_lines.h racedrivin_player_skin.h racedrivin_contact_aux.h racedrivin_physics_data.h racedrivin_scene_runtime.h racedrivin_materials.h racedrivin_start_data.h racedrivin_playable_start.h racedrivin_start_alignment.h racedrivin_draw_groups.h racedrivin_fine_grid.h racedrivin_render_metadata.h racedrivin_cover_index.h racedrivin_map_preview.h racedrivin_scale_precision.h racedrivin_road_precision.h; do
  if [[ $(realpath "$DATA/$name") != $(realpath -m "$OUT/$name") ]]; then cp "$DATA/$name" "$OUT/$name"; fi
done
python3 tools/build_vrd32x_vertical_bounds.py "$DATA/vrd32x_sh2_scene_data.h" "$OUT/vrd32x_vertical_bounds.h"
python3 tools/build_rd_vertical_bounds.py "$DATA/racedrivin_models.json" "$OUT/rd_vertical_bounds.h"
python3 tools/build_rd_native_skin_offsets.py --models "$DATA/racedrivin_models.json" --skin "$DATA/racedrivin_player_skin.h" --out "$OUT/racedrivin_native_skin_offsets.h"
FLAGS=(--target=arm-none-eabi -mcpu=arm7tdmi -marm -O2 -fomit-frame-pointer -ffreestanding -fno-builtin -DWITH_VRD_EXACT_CONTACTS -DWITH_VRD_32X_TRACKS -DWITH_VRD_SH2_SCENE -DWITH_VRD_SH2_VEHICLES -DWITH_VRD_STUNT_GARAGE -DWITH_VRD_RACE_GARAGE -DWITH_VRD_NATIVE_SCALE -DWITH_VRD_PIT_START -DWITH_VRD_PIT_CREW -DWITH_VRD_WIDE_CULL -DWITH_VRD_PITCH_CULL -DWITH_VRD_SH2_CAMERA -DWITH_VRD_SH2_BACKGROUND -DWITH_VRD_SH2_AI -DWITH_VRD_SH2_BARRIERS -DWITH_VRD_SH2_ROUTE_CACHE -DWITH_VRD_SH2_HEIGHT_HALO -DWITH_RD_SOURCE -DWITH_RD_START_ALIGNMENT -DWITH_RD_DRAW_GROUPS -DWITH_RD_PITCH_CULL -DWITH_RD_MODELS -DWITH_RD_CLASSIC -DWITH_RD_SCENE_RUNTIME -DWITH_RD_FINE_GRID -DWITH_RD_RENDER_METADATA -DWITH_PRESENTATION -DWITH_GENESIS_CHEATS -DWITH_RD_COVER_INDEX -DWITH_RD_MAP_PREVIEW -DWITH_RD_SCALE_PRECISION -DWITH_RD_NATIVE_SKIN_OFFSETS -DWITH_RD_ROAD_PRECISION -I"$OUT")
if [[ $EXPERIMENT != 0 ]]; then
  if [[ $EXPERIMENT == 4 ]]; then
    # Evaluate control normalization independently of settling changes.
    FLAGS+=(-DWITH_VRD_DELUXE_BRAKE_PRIORITY)
  else
    FLAGS+=(-DWITH_VRD_BALANCED_SETTLE)
    if [[ $EXPERIMENT == 2 ]]; then
      FLAGS+=(-DWITH_VRD_SETTLE_CONSERVE_FRAME)
    elif [[ $EXPERIMENT == 3 ]]; then
      FLAGS+=(-DWITH_VRD_MIRROR_FRAME)
    fi
  fi
  printf 'Experimental Deluxe settling mode %s; not a validated release.\n' "$EXPERIMENT" > "$OUT/EXPERIMENTAL.txt"
fi
objects=()
if [[ ${SOURCE_MUSIC:-1} == 1 ]]; then
  FLAGS+=(-DWITH_SOURCE_MUSIC -DWITH_RD_ORIGINAL_COW -I"$DATA")
  printf '.section .rodata.source_music,"a"\n.balign 4\n.global source_music_pcm, source_music_pcm_end\nsource_music_pcm:\n.incbin "%s"\nsource_music_pcm_end:\n' "$(realpath "$DATA/source_music.pcm")" > "$OUT/music_blob.s"
  clang --target=arm-none-eabi -mcpu=arm7tdmi -c "$OUT/music_blob.s" -o "$OUT/music_blob.o"
  clang "${FLAGS[@]}" -mthumb -c src/source_music.c -o "$OUT/source_music.o"
  objects+=("$OUT/music_blob.o" "$OUT/source_music.o")
fi
if [[ ${AIRBORNE_PREVIEW:-0} == 1 ]]; then
  FLAGS+=(-DWITH_AIRBORNE_PREVIEW -Isrc -I"$DATA")
  clang "${FLAGS[@]}" -mthumb -c src/airborne_play.c -o "$OUT/airborne_play.o"
  clang "${FLAGS[@]}" -c src/airborne_geometry.c -o "$OUT/airborne_geometry.o"
  clang "${FLAGS[@]}" -c "$DATA/airborne_geometry_data.c" -o "$OUT/airborne_geometry_data.o"
  objects+=("$OUT/airborne_play.o" "$OUT/airborne_geometry.o" "$OUT/airborne_geometry_data.o")
fi
for f in main render world car hud fx sound game replay menu vr_cheats track race softbody props edit tune libc vrd32x_study vrd32x_sh2_scene vrd32x_race vrd32x_vehicle vrd32x_pit_crew rd_surface rd_classic; do
  extra=(); case "$f" in main|hud|fx|sound|game|replay|menu|vr_cheats|props|edit|tune|libc|vrd32x_race|vrd32x_pit_crew) extra=(-mthumb);; esac
  clang "${FLAGS[@]}" "${extra[@]}" -c "src/$f.c" -o "$OUT/$f.o"
  objects+=("$OUT/$f.o")
done
for f in crt0 fill arm_runtime; do
  clang --target=arm-none-eabi -mcpu=arm7tdmi -c "src/$f.s" -o "$OUT/$f.o"
  objects+=("$OUT/$f.o")
done
ld.lld -T gba.ld "${objects[@]}" -o "$OUT/notracin.elf" --gc-sections -Map="$OUT/link.map"
llvm-objcopy -O binary "$OUT/notracin.elf" "$OUT/$ROM_NAME"
python3 tools/fixheader.py "$OUT/$ROM_NAME"

python3 tools/verify_release.py --elf "$OUT/notracin.elf" --rom "$OUT/$ROM_NAME"
