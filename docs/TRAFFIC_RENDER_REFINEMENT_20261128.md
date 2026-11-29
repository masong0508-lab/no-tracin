# No Tracin' — Traffic & Rendering Refinement (2026-11-28)
Owner-private follow-up to Original Genesis Cow Audio and Road Trace. These changes improve Race Drivin' rendering and replay playability while retaining original imported road data, models, sound, save compatibility and physics. No donor files have been altered. Previous release documentation: Source/docs/ORIGINAL_GENESIS_COW_20261128.md and Source/docs/RD_ROAD_TRACE_20261128.md.

## Changes
- Live traffic uses a stable nearest-first draw allocation, ranked by 3D camera distance. Model detail selection includes height, preventing distant traffic below a raised camera from consuming the detailed-mesh budget.
- Live traffic now preserves 160 world polygon slots. Each selected model's complete face and line cost is checked before submission; when needed a complete original proxy is used, rather than exhausting the road queue midway through a truck. Test fixture reproduced 101 remaining slots in the old version.
- Replay traffic ranks actors against the replay camera. It no longer reserves slots for roads already submitted, which previously suppressed all traffic in a 100-slot fixture. Near models can use the remaining budget if they fit completely.
- Static scenery is gathered, culled and sorted once per frame and the same stable ordering reused for floor, road-cover and normal scenery passes. This avoids two full repeated scene-list scans. The host fixture checks ordered primitive hashes, preserving every submission in all three maps: 1053, 1582, and 306 primitives. Visibility calls in this particular wide-view fixture: 601 to 597, 612 to 600, 139 unchanged. These counts are not FPS measurements.
- The corrected Road Trace camera, start alignment, original/Genesis/Remaster presets, tabbed menus, original sampled moo and all soundtrack data are retained. No claim of exact original arcade physics or complete new geometry.

## Validation
- Red/green traffic and replay tests exercise production renderer with stubbed face queue; source-scene fixture records ordered primitive hashes. Both added Python regression tests pass. The full 229-test suite passed with zero failures or skips (197.376 s). It started before the final replay refinement; the changed test cases ran after that refinement, with separate final linked-ROM checks.
- Both final GBA builds passed all release lock checks (51 core files, 7 optional Airborne files for Integrated, 3 optional music files, 142 protected linked asset/state sizes, 49 feature symbols). All 61 private input files are byte-identical to prior package. Complete previous PCM bank embedded unchanged.
- Both final linked binaries passed the three-course controller-driven ARM instruction-probe checks (180 presentation frames each), menu soundtrack and cow DMA control checks. Integrated also passed replay freeze/exit/resume checks on all three courses; captures are in Evidence/Next/replay-final. The ARM probe is a functional instruction interpreter, not cycle-accurate or physical hardware. No real-world FPS or audio fidelity measurements.
- Integrated: 28,481,536 bytes, SHA256 0e75286568a5c63bbfa11a68f296e06af1c3f1c1d7534c40eb5d18243f9b7191.
- Classic: 26,794,972 bytes, SHA256 3f54933f9363e331f35087db5cd2b5d410dfde8dc7c70845beff62ab81e5ed9d.

## Rebuild
From Source/ with sibling PrivateBuildData/:
```
AIRBORNE_PREVIEW=1 bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/traffic-integrated
AIRBORNE_PREVIEW=0 bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/traffic-classic
python -m unittest discover -s tests -p test_rd_scene_budget.py -v
```
For full suite use the same private donor environment from ORIGINAL_GENESIS_COW_20261128.md. Keep private data and donor originals off public CI. Test evidence includes earlier pre-replay trial and red logs deliberately, not current failures.

## Remaining work
Further complete original scenery/model reconstruction, physics calibration against original hardware, exact start alignment and original frame pacing, original arcade audio, full-race and real console verification remain open. This pass changes rendering allocation, not the physics solver or original geometry. There is no new physical-console speed measurement.
