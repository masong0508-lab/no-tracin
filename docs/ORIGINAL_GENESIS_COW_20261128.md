# No Tracin' — Original Genesis Cow Audio (2026-11-28)
Owner-private follow-up to Road Trace. All previous map, cockpit, options, frame-pacing and physics behavior is retained; this pass focuses on the original cow recording and trigger reliability. The prior Road Trace documentation is preserved in `Source/docs/ROAD_TRACE_PREVIOUS_RELEASE.md`. Do not publish original donor or derived private assets.

## Source recovery
- Exact USA Genesis Race Drivin' donor SHA256 `bd86c32fba134c64c9698d939b9d679ad93b77a2864019b63effad1be96002e5`.
- Model dispatch table at 0x6FDB2: only models 25 and 101 among 119 entries dispatch through +0xF8, setting runtime object type 0x40. The actual 68000 handler at 0x6A7E2 checks that type, a cooldown and player state, queues sound command 0x27, and sets a 20-update cooldown. Tests execute these original instructions, verify the stack argument and three negative conditions.
- Original Z80 cue table 0x616D5 indexes 0x27 -> handler 8, descriptor 1 at 0x61927. Isolated Z80 execution records 6,318 YM2612 DAC writes, byte-for-byte identical to donor bytes [0x66006,0x678B4). Raw sample SHA256 `10912666ef4ced01320e8723ad98496b827df53710680e649a88bea151e96ff3`. No sample synthesis or artificial pitch change. Approximate Z80 instruction timing yields 0.934073 s, converted by linear interpolation to 15,304 signed 8-bit samples at 16,384 Hz (0.934082 s); DMA guard 32,768 zero bytes. Original waveform maximum magnitude 128, no normalization. WAV preview is the same signed 8-bit payload expanded to 16-bit PCM.
- Recover with `python tools/music/recover_rd_cow.py /path/to/Race_Drivin_USA.md ../PrivateBuildData/rd_cow_original.h --wav /path/to/moo.wav` from Source/. The script rejects different revisions, unexpected cue/descriptor and nonmatching DAC captures. The synthesized effect remains only for source-only fallback configurations, not the full private ROMs.

## Runtime behavior
Per-instance proximity bitmask instead of one global latch. Each original cow can trigger independently (6 placements, one in Speed & Stunt and five in Super Stunt), with 105-unit entry/156-unit exit hysteresis, +/-56 vertical tolerance. Overlapping cows trigger one sample to avoid sound stacking; a newly approached cow can sound after the current sample ends even when the first remains nearby. This is an adapted trigger, not exact original collision-event timing. Music owns the direct sound channels if manually playing; cow playback waits until music is inactive instead of disrupting stereo. Normal Race Drivin' automatic soundtrack selection is silent. Mute prevents and stops the effect. Timer and DMA behavior verified, not physical audio output.

## Verification
- Red/green host tests reproduce the synthesized PCM duration mismatch and the shared-latch bug before fixing both; direct original ROM command and DAC capture tests pass.
- Both private ROMs pass build and release lock checks (51 protected core assets, seven Airborne assets where enabled, two existing soundtrack assets plus one new sample header). All 60 prior private inputs are byte-for-byte unchanged. The full previous source_music.pcm is embedded unchanged. Both new ROMs link the exact recovered cow PCM including guard.
- Controller-driven checks passed for all three Race Drivin' maps on both ROMs (180 presentation frames each); menu music tests also pass. `tools/verify_linked_cow.py` boots then invokes real linked sound instructions using explicit position/clock fixtures at all six cow placements; DMA pointer, timer duration, one-shot, mute and scope pass on both ROMs. Fixtures are not complete player-controlled drives to cows. No cycle-accurate or physical speaker/FPS claims.
- Integrated ROM: 28,481,116 bytes, SHA256 `eede0ffee7867aa6860566eb843bfde6126604dd0fcc948efd06948afa07b129`.
- Classic ROM: 26,794,544 bytes, SHA256 `65050152895a6970b508f88244286f0410e91595a10f2457b4d69bae6bc7f6b5`.
- Full regression suite: **227 tests passed, zero failures or skips**, 125.089 s. The first broad suite was interrupted by the tool timeout; the complete rerun exited 0. Evidence in `Evidence/Cow/`.

## Rebuild
From Source/ with sibling PrivateBuildData/:
```
AIRBORNE_PREVIEW=1 bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/cow-integrated
AIRBORNE_PREVIEW=0 bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/cow-classic
python tools/verify_linked_cow.py /tmp/cow-integrated/notracin.elf /tmp/cow-integrated/NoTracin_Original_SH2_Maps.gba
python tools/verify_release.py --archive /path/to/NoTracin_Original_Moo_Full.zip
```
Run owner-data `python -m unittest discover -s tests -v` with VR_ROM, VR32X_ROM, RD_ROM, RACE_DRIVIN_ROM, RD_DATA and COURSE_VGM_DIR pointing at the private originals, unset SOURCE_MUSIC and AIRBORNE_PREVIEW. Keep donor originals separately in Library; never upload them to public CI.

## Remaining work
Original *arcade cabinet* cow recording is not authenticated: the verified sample is from Genesis, and the distinct arcade audio board would require its own source or original recording. Physical speaker verification, exact original hardware playback timing and event parity are still needed. Existing Road Trace gaps (literal loader starts vs supported geometry, full original scenery and physics, full-race playthroughs, exact Genesis presentation cadence) are still open. No new map or physics changes beyond the cow trigger in this checkpoint.
