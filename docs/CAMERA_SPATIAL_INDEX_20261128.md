# No Tracin' — Camera Spatial Index (2026-11-28)
Private continuation of Camera Occlusion, itself a continuation of Replay/Traffic/Road and Remaster Precision. Earlier checkpoints remain separate; keep donor-derived private build data private. No original donor ROMs are included and nothing was published to GitHub. See Evidence/CameraIndex/Previous-Checkpoint-README.md for the preceding camera/bridge pass; earlier evidence is historical, not a newly repeated result.

## Changes
- Generate a balanced, stackless bounding-volume hierarchy from the original rounded placed near-model vertices in the protected source JSON. Preorder escape indices skip disjoint scenery subtrees without allocating a runtime stack or RAM index. The 415 nodes (189/161/65) include every previously eligible placed near-model instance; neutral floor tiles and signal lenses retain their existing static exclusions, and dynamic actor flags are checked at runtime. Only the broad-phase camera intersection search has changed: triangle intersection, obstruction margin, fallback, scene geometry, map coordinates, player/traffic physics and replay storage remain intact. ROM increases by 6,528 bytes integrated and 6,536 classic. Static RAM endpoints unchanged. No claim of faster full-frame rendering or physical console FPS.
- Added a linked-ROM regression requiring the three existing camera witnesses to remain below 8,000 executed ARM instructions. The preceding build fails the first witness at 9,502 instructions; both new ROMs pass: blocked eye 9,502 -> 7,491 (568/1024 clear), raised eye 9,464 -> 7,456 (1024/1024), free eye 9,345 -> 297 (1024/1024). Instruction counts are not CPU cycles; these specific witnesses do not establish a universal speedup.
- The host regression verifies unique leaves and their exact coverage of all actual runtime near-model vertices, then compares 3,876 cardinal, diagonal, steep and long bounded rays against an exhaustive face scan. All agree (958 returned fractions below 1024, including range-bounded rays, so not all are obstructions). Original 1,292 cardinal checks also passed. The 4,728 road-pixel samples retain 4,726 clear pavement samples; the remaining two show the genuine intervening facade on Super Stunt, not absent road geometry. Do not force road over that scenery.
- Both linked ARM ROMs passed start/traffic grid, initial driving, replay camera controls, replay freeze/resume, cow trigger and stereo menu-control checks. Nine integrated start/drive/replay framebuffer captures are byte-identical to the preceding Camera Occlusion checkpoint. The instruction probe is not cycle-accurate or an audible-sound emulator. The music probe initially failed because its index-header argument was omitted; the corrected invocation passed for both builds. An initial full-suite command was interrupted by the execution time limit and restarted. The original full-suite camera test ran before its extended test fixture was added; the extended fixture was then run separately and passed on the same production source.
- All 63 protected private inputs preserved, as are the original soundtrack and moo linked payloads: source_music_pcm 15,561,776 bytes, SHA256 a198a679c8762f9320b3037e065ae30da92deebf6e372ecbb1ed36ce15cdb351; rd_cow_pcm 48,072 bytes, SHA256 abac36197cddd5f350a7ca7d83a0c6f18a03287e900a31fc44331793e71aa1fb. Both ROMs checked byte-for-byte against the preceding linked assets. Release lock passed 142 protected linked assets/state sizes and 50 required feature symbols; integrated IWRAM endpoint 0x03007ae8, EWRAM endpoint 0x0203eecc, classic 0x03007a98/0x0203ee7c. No additional persistent replay storage or framebuffer.

## Full regression result
The complete rerun finished with 240 tests in 147.298 seconds, zero failures or skips. See Evidence/CameraIndex/full-suite-rerun.log; the expanded 3,876-ray test passed separately in extended-camera.log.

## Reproduction
From Source/ with adjacent PrivateBuildData/ and LLVM ARM tooling:
```
AIRBORNE_PREVIEW=1 bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/nt-camera-index-i
AIRBORNE_PREVIEW=0 bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/nt-camera-index-c
python -m unittest tests.test_rd_camera_occlusion tests.test_replay_traffic -v
python tools/verify_linked_rd_camera.py /tmp/nt-camera-index-i/notracin.elf /tmp/nt-camera-index-i/NoTracin_Original_SH2_Maps.gba
NT_RD_NATIVE_START=1 NT_RD_GRID_CHECK=1 NT_REPLAY_CHECK=1 NT_REPLAY_CAMERA_CHECK=1 NT_STYLE=3 python tools/run_arm_checked_smoke.py --rom /tmp/nt-camera-index-i/NoTracin_Original_SH2_Maps.gba --elf /tmp/nt-camera-index-i/notracin.elf --maps 8 9 10 --drive-frames 90 --output /tmp/nt-camera-index-linked
python tools/verify_menu_music.py /tmp/nt-camera-index-i/notracin.elf /tmp/nt-camera-index-i/NoTracin_Original_SH2_Maps.gba ../PrivateBuildData/source_music_index.h
```
Set RD_ROM, RACE_DRIVIN_ROM, VR_ROM, VR32X_ROM, RD_DATA, COURSE_VGM_DIR to owner-private source files for the full suite; unset AIRBORNE_PREVIEW and SOURCE_MUSIC. Back up saves before trying the new release. Preview: Previews/NoTracin_Camera_Index_Frames.png (actual linked captures, labels outside framebuffer).

## ROM SHA256
- Integrated: 28,499,836 bytes, afdf696c389767f607caed5204452d37a8fcad4fac2ba70ffc65a3c2b0a54898
- Classic: 26,813,152 bytes, 1660ed6934d69b347bd7443e279903c7822d98d9bfd7bfacf9d5273ab60f04fd

## Remaining work
Full source scenery and road reconstruction, full steered laps (not established by the short unsteered probes), exact original physics, original traffic timing measurement, camera smoothing, denser long-session replay, actual audible output and physical-console FPS. The approximate 5 Hz traffic counter and sparse whole-session replay are inherited, not exact native measurements. This pass changes the camera query only. Airborne assets remain protected but the new ROMs were not separately driven through Airborne here.
