# No Tracin' — Selection Music, Instrument Fidelity & Hardware FPS HUD (2026-11-28)

Continuation of the owner-private Tempo Precision release retrieved from the Library. Original donor ROMs were read only. No public repository change; do not publish donor data or derived audio. Previous checkpoints remain intact.

## Play
- Integrated: all prior original 32X, Race Drivin', custom and Airborne preview environments, animations and features retained. Classic: same legacy game, no Airborne preview.
- Select BGM (source command 0x81) now starts automatically on the MODE SELECT screen and remains uninterrupted when browsing the original 32X courses. Title cue 0x9D plays once. Switching to Race Drivin'/custom course selection stops the Sega cue, returning to 32X restarts it. Sound OFF still mutes it. Music Library R toggles auto/manual, A plays/stops a cue; SELECT stops. Auto starts enabled on boot; it is not a new persisted setting.
- Options > HUD > FULL + FPS enables a measured framebuffer presentation rate in driving and flight. It counts completed page flips using the GBA master-clock timer (16,777,216 Hz), with a one-second window, fractional tenths and rollover handling. It includes intentionally slow render styles and dropped presentations. Menus reset the window. It is not a measurement of the simulation tick rate.

## Audio fidelity
- Authenticated USA 32X donor SHA-256 cc2917895842ba42ce871a07a327c5467a5b5df8b7999ccc4b7b5bea9d4caf6b. All 30 cue identities match independently indexed source blobs. All 30 render successfully; the bank contains 711.081 seconds of audio, including short jingles and bounded loop previews. Exact game WAV export uses signed 8-bit PCM converted to unsigned WAV without resampling.
- Corrected the FM patch offset to base + 25 * index, verified against the original 68000 SUBQ/BMI/ADDA/DBRA loop at $0312E8. Earlier code picked the previous patch for nonzero indexes. The menu's five FM patch selections are now confirmed against the ROM.
- Implemented F0 vibrato timer arithmetic from $030242–$030290, with original four parameters, signed pitch delta, byte counters, direction reversal, word accumulator, untied-note resets and independent frame updates across tempo holds. 1,600 independent donor-instruction comparisons passed; 39,985 restored pitch writes, including 1,012 for Select BGM. This is not full driver emulation; PSG volume envelope hold timing, some panning/effects (E4, EB), exact looping seams, special YM operators, DAC resampling and hardware mixing are still adaptations. All 30 cues use the original source stream, not unrelated replacements. Japanese-only regional alternatives are not present in the USA donor.
- Genesis Virtua Racing and Genesis Race Drivin' driver probes did not produce actual nonzero FM key-on/note data in the tested traces. The original Genesis command/music entry points remain unresolved. No silent or timer-only traces were passed off as finished soundtrack songs. Atari arcade DSP music and exact original arcade vehicle dynamics remain outstanding.

## Validation
- Fresh complete donor-backed host suite: 209 tests, 0 failures, 0 skips. FPS tests cover native/half/third/fifth presentation cadence, alternating frame intervals, stalls, wrap, and reset. Targeted tests reproduced missing auto menu audio and incorrect FM selection before the fixes.
- Both final linked ARM ROMs passed the controller-driven menu test: title 9D, selection 81, same-track continuous, unrelated sets silent, resume, correct DMA PCM pointer. Old FPS-only ROM failed the same test. This is a functional ARM instruction probe without sound synthesis or cycle-accurate PPU.
- Both builds meet cartridge, header, stack, EWRAM/IWRAM and protected-asset checks. All 51 core and seven optional Airborne private inputs, plus all previously protected linked sizes and feature symbols, were preserved. Only two optional music input hashes deliberately changed. Both ROMs' entire 12,633,392-byte audio bank matches the generated PCM byte-for-byte. No real physical GBA was connected: actual hardware FPS figures must be read using the new HUD on real hardware. Exact arcade physics, complete Genesis/Atari music, full original hardware audio and full race playthrough remain unverified.

## Build and reproduce
From Source/ with adjacent PrivateBuildData/:
```
AIRBORNE_PREVIEW=1 bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/menu-integrated
AIRBORNE_PREVIEW=0 bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/menu-classic
VR_ROM=/path/to/virtua-racing.md VR32X_ROM=/path/to/deluxe.32x RD_ROM=/path/to/race-drivin.md RACE_DRIVIN_ROM=/path/to/race-drivin.md RD_DATA=../PrivateBuildData python -m unittest discover -s tests -v
python tools/music/verify_cue_catalogue.py /path/to/deluxe.32x /tmp/cue_identities.json
python tools/music/extract_source_music.py /path/to/deluxe.32x --output /tmp/music --evidence /tmp/music-evidence --jobs 4
python tools/music/test_source_tempo.py /path/to/deluxe.32x /tmp/music-evidence/32x_music_cues.json /tmp/music/source_music.pcm
python tools/verify_menu_music.py /tmp/menu-integrated/notracin.elf /tmp/menu-integrated/NoTracin_Original_SH2_Maps.gba ../PrivateBuildData/source_music_index.h
```
Evidence/Hardware_FPS contains the fresh logs and exact hashes. Original donor files remain in the private recovery archive; the full playable/source ZIP does not include them.
