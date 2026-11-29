# Original background, lighting, AI and soft-body pass

NO TRACIN' — FOUR-AREA FIDELITY UPDATE

Open ROM/NoTracin.gba in a GBA emulator. A gas, B brake/reverse, D-pad steer, START pause/recover, SELECT camera. Choose the Soft Body handling option to use the deformable suspension. Arcade remains the default for new saves.

Restored: five original scrolling background planes, original Formula normal/palette shading (89 faces), 20 original AI navigation paths and 3,964 signed speed records; removed random wandering and rubber-band speed changes from original-course rivals. Source lanes and speed factors are adapted to GBA car footprint, timing and collision physics; seven rivals remain. This is NOT exact Sega AI execution. Original static road colors are retained. Soft-body slope-aligned spawning, bounded same-road contact recovery, and stalled-vehicle centerline recovery without earning distance or checkpoints were added.

Full scripted driver tests: 15/15 Arcade laps, 15/15 Soft Body laps, both zero crashes; soft-body has 166 road/projection-miss steps and 185 airborne steps. Five compiled ARM/MMIO sessions (900 frames total), 3,964 host-rendered views without list overflow or low-color output, and 16 additional regression tests passed. ARM harness is not a full emulator or hardware timing test. Exact Sega AI, pixel-identical background scroll/compositing and real hardware FPS are not verified.

ROM 3,843,016 bytes; SHA256 4d69ba27353ef645f69db3daa06a9c1b1641d565e5db1a107cdf88252ddc6953
Rebuild from Source/: bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData build/replica
See docs/32X_FOUR_AREA_FIDELITY.md, Evidence/fidelity-*, BUILD_MANIFEST.json. Previous evidence is archival. Private owner-derived assets only; original commercial cartridge is NOT included.

## Provenance and changes
- ROM SHA256 checked by all importers. `build_vrd32x_background.py`: 68000 jobs at D3FC/D414 and job tables 1610/1586; LZSS at 13B4, nametable at 1236; palette pointer table 3B1C4. 1024x288 decoded source plane scaled to 768x216, row deduplication and scrolling DMA; rendering anchored to the GBA horizon.
- `build_vrd32x_vehicle.py`: source normals retained, transformed with car/view axes; original source palette index adjusted by clamped -4..3 shade, following SH-2 light vector (0,-4,0). Original unlit geometry and map colors untouched.
- `build_vrd32x_ai.py`: original entity-init routine CD4C, table 18A7C, 15 pointers each into four six-byte X/Z/signed modifier records, two repeated lookahead points. Native path projection and bounds for existing car size; original speed modifier used with GBA scale. Not exact Sega AI state-machine, speed table, collision or field-size parity.
- Softbody: allow bounded ground penetration correction on contiguous road grade; do not cross discontinuities; align respawns to local source plane; recover a stalled car at prior earned projection.
- Reference disassembly: matiaszanolli/sega-vr-disasm (68k modules); PokaMilkTea/VirtuaRacingDeluxeEnhanced SH-2 HLE source for lighting.

## Reproduce owner-private extraction
From Source/ (substitute your own original ROM path):
```sh
python tools/build_vrd32x_background.py --rom "$ROM" --out ../PrivateBuildData/vrd32x_background_data.h
python tools/build_vrd32x_vehicle.py --rom "$ROM" --scene-header ../PrivateBuildData/vrd32x_sh2_scene_data.h --out ../PrivateBuildData/vrd32x_vehicle_data.h
python tools/build_vrd32x_ai.py --rom "$ROM" --out ../PrivateBuildData/vrd32x_ai_data.h
bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData build/replica
mkdir -p build/host
sed 's/target("arm"), //' src/gba.h > build/host/gba_host.h
cc -O2 -std=c99 -ffunction-sections -fdata-sections -Wno-pointer-to-int-cast -include build/host/gba_host.h -I src -I ../PrivateBuildData -DWITH_VRD_SH2_SCENE -DWITH_VRD_32X_TRACKS -DWITH_VRD_SH2_AI -Wl,--gc-sections tests/vrd32x_race_host.c src/car.c src/softbody.c src/tune.c src/render.c src/track.c src/vrd32x_study.c src/vrd32x_race.c -o build/host/source_race_test
build/host/source_race_test
build/host/source_race_test arcade
build/host/source_race_test softbody
python tools/test_vrd32x_fidelity_render.py --data ../PrivateBuildData --out ../Evidence/fidelity-render-stress.json
```
The smoke test uses the symbol addresses of this exact linked ELF, not an actual emulator. See prior release docs for harness invocation.
