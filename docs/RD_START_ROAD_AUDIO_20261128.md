# No Tracin' — Race Drivin' start, road and audio correction (2026-11-28)
Owner-private follow-up to Traffic Render. This build responds directly to the report of missing roads, wrong starts, and silent sound. Earlier checkpoint ROMs remain separately available. Do not publish donor originals or derived private build assets.

## Actual source changes
- `rd_spawn` uses the decoded Genesis course-loader X/Y/Z values instead of projecting the loader position onto the recovered road centerline. Coordinates below are game world units, half the original coordinate scale; output height is Q8. The approach heading is adapted toward the independently decoded gate, not claimed to be the exact original rotation. Physics settles the height at countdown. Practice starts are unchanged.

| Course | Loader X, Y, Z | Prior projected start X, Y, Z |
|---|---|---|
| Speed & Stunt | 6933, 61, 7085 | 6930, 46, 7015 |
| Super Stunt | 9191, 15, 11393 | 9191, 0, 11317 |
| Autocross | 492, 15, 2256 | 570, 0, 2256 |

- Road triangles are collected with distance bands and prioritized near the player if the face queue is under pressure, while keeping original submission order when the queue has enough room. The source road-cover reserve is increased from 100 to 192. Source Fast/Remaster minimum draw ranges are now 1500/1600, with other range presets retained. No source triangle data was replaced. Higher view ranges can cost performance.
- The decoded starts are beside the recovered road ribbon. Added a localized paved staging shoulder for each map, joining the recovered gate approach at the existing ground plane; this is authored visual infill, not decoded original geometry, and does not replace the collision surface. The preview compares actual linked-ROM bitmap captures at the same native loader positions, before and after the infill. HUD is not composited by the test interpreter.
- Original Speed & Stunt traffic seeds are retained. Original vehicles do not simply share a single starting grid in the recovered runtime placement scheme. Exact original traffic timing/positions in the first player-controlled frame are not yet matched; no invented grid is presented as native data.
- Explicit sound master initialization, sound bias 0x0200, both wave banks initialized, mute routing corrected. A menu sound plays its first note immediately and menu-only frames tick jingles. Race Drivin' replay engine audio follows recorded RPM and stops on pause or exit. Source cow PCM and entire previous corrected stereo music bank are preserved byte-for-byte. No new Race Drivin' BGM imported; silence of music on that course set is intentional, but engine and effects should play. The engine remains a synthesized approximation.

## Validation evidence
- New production-code host regressions reproduce wrong native start, premature near-road loss, missing paved approach, and incorrect audio initialization/menu tone. All three maps now use loader X/Z, point toward their decoded gate, have paved infill, and retain all six near faces in the six-slot pressure fixture (prior code retained four). Practice starts are preserved.
- Both rebuilt ROMs pass all release lock checks: 51 core inputs, 7 optional Airborne inputs for Integrated, 3 music inputs, 142 linked asset/state sizes and 49 feature symbols. All 61 protected private files unchanged. Linked PCM bank and cow sample payloads match prior ROMs.
- On both linked binaries, three controller-driven ARM instruction-probe runs verify native start, no countdown drift, first native gate crossed, active sound master/engine wave registers, replay audio start and stop, frozen replay state and resume. Also passed cow PCM DMA/mute tests at all six placements and stereo menu music-control tests. The instruction probe executes ROM code, but does not emulate real audio output or the full hardware display; it is not an audible-playback or physical FPS test. Full-race steering/playthrough and actual console/emulator playback remain unverified.

- Final full regression suite: 231 passed, zero failures or skips, 185.866 seconds. Both build and all six course checks completed successfully.

## Rebuild
From Source/ with sibling PrivateBuildData/:
```
AIRBORNE_PREVIEW=1 bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/rd-start-integrated
AIRBORNE_PREVIEW=0 bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/rd-start-classic
python -m unittest tests.test_rd_user_report -v
```
Full suite: owner donor environment from Source/docs/ORIGINAL_GENESIS_COW_20261128.md. Logs under Evidence/StartRoadAudio. Do not commit private assets or commercial donors to public CI. Keep the prior checkpoint and saves; no save-format migration needed.

## Open issues
Exact native heading, first controllable vehicle placement, complete source scenery/road geometry, original audio engine fidelity, and real hardware performance remain open. New apron is a localized approximation, not a replacement for full original start-area reconstruction. The missing-road pressure regression is fixed; it does not prove every road polygon is correct across an entire run. If sound is still absent on the user's device, emulator name, device and whether menus, engine and moo are all silent will help distinguish APU compatibility from stored sound settings. The default sound setting is enabled.

## Final ROM SHA-256
- NoTracin_RD_Start_Road_Audio_Classic.gba: 26,796,196 bytes; `7532bca674f57126c31b17ea2552bdcf12b4794cd77952ba610c203484c5366c`
- NoTracin_RD_Start_Road_Audio_Integrated.gba: 28,482,768 bytes; `871e89433310e78dd1083c25cb5e3c66d14af07bd51eb1f2ad9bec64f6ca44a8`
