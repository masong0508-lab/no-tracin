# No Tracin' — Road Trace & Playability (2026-11-28)
Private follow-up to Hard Drivin' Accuracy. Keep the original donor files and all prior checkpoints private in the Library; no original donor ROM is included separately. The +4-semitone stereo soundtrack is unchanged.

## Changes and controls
- Race Drivin' course selection defaults to SOURCE START, not LOOP PRACTICE. Up/Down on Speed & Stunt or Super Stunt can select the practice start explicitly. The selected default positions use the original loader approach, aligned with recovered collision surfaces: (6930,46,7015), (9191,0,11317), (570,0,2256). Literal donor loader positions are outside the currently recovered collision ribbon, so these are not exact original spawn coordinates. The source gate is still ahead.
- Road triangles crossing the active draw range are retained rather than rejected by average depth. Queue road coverage before scenery, and submit fallback road surfaces when recovered cover faces were not queued. This fixes tested missing-road cases independent of user controls. Removed an unrelated Select-driven scenery toggle.
- Cockpit view uses full inverse vehicle orientation, including roll and pitch; replay shares the pose calculation. Background horizon and clipping follow the camera roll. Cockpit does not forcibly switch to chase during a crash.
- RD CLASSIC reverse-initiation force distribution corrected while preserving the prior positive-drive/established reverse behavior; other handling/motion settings retained. This is an adapted physics model, not an exact reproduction of arcade physics.
- Options grouped into Drive, Video, Race, System: L/R changes tab, Up/Down selects, Left/Right changes, B/Start leaves. Drive separates motion engine and handling. Video > 3D ENGINE offers SOURCE FAST, GENESIS FPS, AUTO HD, REMASTER. GENESIS FPS uses a 12-native-vblank (~5 FPS) presentation target on RD and 5 vblanks on other families, separately from normal 59.73 Hz simulation; this is a chosen approximation, not a measured original Genesis frame rate. REMASTER extends detailed scene/traffic visibility, smooths source fills and adds gradient sky. Actual hardware FPS/performance improvement remains unmeasured.
- A synthesized proximity moo at recovered cow placements plays as a one-shot and respects mute/audio ownership. It is not recovered original arcade audio; audible hardware verification remains outstanding.
- Record bank storage moved to EWRAM to retain safe stack headroom; persistent save format unchanged. Back up SRAM before replacing a ROM.

## Verified evidence
Evidence/Trace/ contains the logs. The first full suite had 18 failures in the assisted-loop test after a broader drivetrain edit (suite.log). The change was narrowed, all 72 assisted loops retested successfully, then the full suite rerun: **224 tests in 126.792 seconds, OK, no skips** (final_suite.log and exit=0). New regressions cover 2,312 inverse-camera orientations, roll-aware backdrop, independent render clocks, and short-range road retention; original 68000 gate trace passed 4,149 checks. The standalone cow audio test checks PCM peak, one-shot, rearm, mute and music ownership.
- Both ROMs pass release-lock, build and 180-frame controller-driven starts/driving on all three Race Drivin' maps, and stereo menu checks. Integrated additionally passed eight other track checks, three replay entry/camera/exit checks and all six Airborne takeoff/landing checks. Functional ARM instruction probes are not a full PPU or cycle-accurate emulator and do not measure physical FPS.
- Linked renderer test: all three RD maps have distinct Source Fast vs Remaster framebuffer hashes, 900 vs 1100 tested range. Synthetic clock window: Source Fast 183/183 simulation steps, 61 presentations; Genesis FPS 192/192 steps, 15 presentations; Remaster 183/183 steps, 61 presentations. Windows differ slightly in duration; counts are not physical FPS. Remaster has extra rendering work; no measured performance advantage claimed. Screenshots capture the actual software framebuffer but do not composite all GBA hardware sprites/overlays.
- All 60 private input files unchanged; entire previous soundtrack PCM verified intact in both binaries.
- Integrated ROM: 28,485,340 bytes, SHA256 7f7cfbb4c47cd4a643193362c47548fb9b710535b61746333e05e925ae3199d6.
- Classic ROM: 26,798,768 bytes, SHA256 d12f1287d834d5461fb116c35c3378c006d38935a7ba77753d90d861487f2a73.

## Rebuild / continue
From Source/ next to PrivateBuildData/:
```
AIRBORNE_PREVIEW=1 bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/trace-integrated
AIRBORNE_PREVIEW=0 bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/trace-classic
python tools/verify_release.py --archive /path/to/NoTracin_Road_Trace_Full.zip
```
Owner-data regression suite uses VR_ROM, VR32X_ROM, RD_ROM, RACE_DRIVIN_ROM, RD_DATA, COURSE_VGM_DIR pointing at original Library donor assets and private data; unset SOURCE_MUSIC and AIRBORNE_PREVIEW before running `python -m unittest discover -s tests -v`. Additional commands are documented by test and probe scripts and logs in Evidence/Trace/.

## Remaining work
Source map reconstruction, complete original stage/checkpoint progression, exact vehicle and arcade physics, full geometry/texture fidelity, more authentic original traffic animation and cow sample, physical GBA FPS/audio, full competitive races, and visual verification of inverted cockpit during complete player-controlled loops remain open. This checkpoint improves tested paths without certifying exact original-game parity or eliminating every possible missing face. Retain the earlier owner-private checkpoints.
