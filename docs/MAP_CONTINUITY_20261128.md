# No Tracin' — map continuity and 3D rendering (2026-11-28)

Private continuation of the Arcade Pitch Plus4 checkpoint. Focus: maintain a coherent visible road/scenery and safe near-plane rendering on all existing courses. Both versions retain the user's corrected 108%-tempo, +4-semitone stereo arcade menu cue and the 31 other music entries exactly. The 60 private inputs, original imported geometry, palettes, vehicle models and animations are byte-identical. No donor ROMs are included separately or published.

## Changes
- Correct near-plane clipping for six-corner shadows that clip into seven vertices. Former code wrote beyond a six-element local array (reproduced with UBSan); the larger temporary buffer and atomic 6+3 face split keep existing compact queued face storage safe. Canonical behind-to-front intersection rounding avoids opposite-winding shared-edge discrepancies. Exact near-plane vertices are emitted once. The line and ground clipper share the calculation.
- Derive vertical bounds from exact private SH2 source meshes, including unions of all animated gantry poses. Rotating props conservatively use the existing rotation sphere around the source pivot. Transform bounds with actual camera height/pitch; conservatively reject against horizontal and vertical frustum/depth. The new metadata is stored in ROM, not an additional RAM buffer. The draw-distance setting remains unchanged. Hot renderer functions remain in IWRAM, with gather code relocated to ROM.
- New functional-capture hook for the linked-ROM driving probe; screenshots show actual framebuffer contents, not concept art.

## Tests
- 3D clip regression: before fix UBSan reported index 6 out of bounds; final ASan + UBSan test passes (3,358 filled spans). Checks shared-edge intersections, plane vertices, polygon split and capacity.
- Original 32X mesh audit: 559,500 camera/group checks, five courses, static groups and animated pose unions. Old culler rejected 337 potentially visible group cases; revised rejected 0. Accepted candidates 29,908 -> 28,239. These are culling measurements, not FPS; moving-prop rotation bounds were not independently audited by this sample test.
- Linked ARM7TDMI functional CPU probe: integrated drove all 11 circuits (150 drive presentation frames each); all 6 Airborne previews passed takeoff, landing, manual reset and legacy-mode reentry. Classic drove 5 representative circuits. Functional emulation is not cycle-accurate GBA video/audio or a physical-console benchmark.
- Both ROMs passed all protected-data, linked symbol, header, ROM size and memory checks. The 60 private inputs and embedded PCM bank match the previous checkpoint (SHA256 a198a679c8762f9320b3037e065ae30da92deebf6e372ecbb1ed36ce15cdb351).
- First suite: 219/220 tests passed; one test harness compilation error due to missing generated vertical-bounds header. Fixed harness to generate the same header as the full ROM build; focused rerun passed, including 144 live option combinations, checksum SRAM, and all 15 native rigs. See logs in Evidence/Map_Continuity/. Fresh complete rerun: 220 tests passed, zero failures or skips, 117.468 seconds. Both linked menu stereo-DMA smoke checks passed.

## Build
From Source/ beside PrivateBuildData/ (Clang/LLVM ARM toolchain):
```
AIRBORNE_PREVIEW=1 bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/maps-integrated
AIRBORNE_PREVIEW=0 bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/maps-classic
python tools/verify_release.py --archive /path/to/NoTracin_Map_Continuity_Full.zip
```
Both variants include all original 32X and Genesis roads; Integrated also includes six experimental Airborne environments. Keep private build data private. The source recovery archives and supplied originals remain in the Library. Back up SRAM before trying the new ROM.

## Remaining limitations
This is a clipping/culling correctness pass, not new map extraction or a complete graphical replica. Genesis scenery and Airborne geometry/scenery still need substantial work; exact original arcade physics and hardware FPS remain unverified. Driving probes do not prove full competitive-race completion. Exact original DSP remains unverified; music was unchanged by this pass.
