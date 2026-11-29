# Original course arcade milestone

Continues the indexed moving-landmark replica. The 15 source gate positions,
angles and widths are recovered from verified US cartridge roadside records
and actual meshes; the ordered route and BSP source remain unchanged. Each
race starts before the source gate, arms timing on the first forward crossing,
then requires CP1, CP2 and finish in order. The plane test checks lateral span,
height and travel direction, rejects teleport steps and prevents duplicate
time awards. The clock uses next-section distance and an adaptation margin.
Seven existing No Tracin' AI rivals use the original main road with per-rival
height-layer selection. This is not the original Sega competition engine.

Offroad ground uses a sparse 32-unit grid of the lowest upward-facing gentle
original mesh triangles (clamped to nonnegative GBA ground height). Original
BSP collision samples always take precedence, and unfilled cells are not
interpolated across. This is coarse support, not exact scenery/wall collision.
Arcade cars without a valid course projection and unsupported or slow for
120 physics ticks respawn at their last supported pose without granting time
or checkpoints. Existing saves remain unchanged; fresh saves select Arcade.

## Reproduce with the included private generated headers

From Source/ (Clang, lld, llvm-objcopy, Python, and a host C compiler):

```sh
bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData build/replica
mkdir -p build/host
sed 's/target("arm"), //' src/gba.h > build/host/gba_host.h
cc -O2 -std=c99 -ffunction-sections -fdata-sections -Wno-pointer-to-int-cast \
  -include build/host/gba_host.h -I src -I ../PrivateBuildData \
  -DWITH_VRD_SH2_SCENE -DWITH_VRD_32X_TRACKS -Wl,--gc-sections \
  tests/vrd32x_race_host.c src/car.c src/softbody.c src/tune.c src/render.c \
  src/track.c src/vrd32x_study.c src/vrd32x_race.c -o build/host/source_race_test
build/host/source_race_test
build/host/source_race_test arcade
build/host/source_race_test softbody
for t in test_race_flow.py test_race_traffic.py test_course_records.py test_race_transitions.py; do
  python -m unittest discover -s tests -p "$t" -v
done
```

The soft-body run is exploratory (reports failures instead of asserting full
completion). The main Arcade run asserts three laps and six checkpoints per
course, no road loss or crash. The host build is not an emulator. The private
extractors `tools/build_vrd32x_race_gates.py` and `tools/build_vrd32x_ground.py`
accept `--help` for regenerating the corresponding headers using the owner's
verified donor cartridge. NumPy is needed for the terrain rasterizer. Keep
the original donor and extracted private assets out of public repositories.
