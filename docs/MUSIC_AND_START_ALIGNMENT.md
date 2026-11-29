# No Tracin' — Virtua Music & Source Start Alignment

Owner-private continuation of Genesis Cheat Edition, November 27, 2026 (US Central). Soundtrack scope is Virtua Racing and Hard/Race Drivin' only. No unrelated music, including Ridge Racer, is included.

## Builds
- NoTracin_Music_Start_Integrated.gba: 20,087,312 bytes; SHA-256 `9208ccc1922a42565af0c93d3131194387f8f841e77cca9e58818832c74b1e32`.
- NoTracin_Music_Start_Classic.gba: 18,421,772 bytes; SHA-256 `6e499f4dd7aa870b3492290e3860685c8e849644a832d61c874a1de67f19539f`.

## Music implementation
- Thirty original US Virtua Racing Deluxe (32X) music/jingle sequence records, IDs 0x81–0x9E, decoded from the supplied cartridge. All thirty were independently identified by matching exact source record lengths and Git blob hashes in the sonicretro/smps-rips catalogue. Includes the five named courses, title, selection, pit, lap/time, results, replay and credits cues. This establishes sequence identity, not exact playback fidelity.
- Original FM/PSG note and instrument data rendered to signed 8-bit mono PCM at 16,384 Hz, with a two-second read-ahead silence guard. The GBA uses Direct Sound FIFO A, DMA1 and timer 0; gameplay clocks move to timers 2/3. Existing engine/jingle synthesis is retained. Choose MUSIC LIBRARY on mode selection, left/right to select, A to play/stop, B to return with music continuing. SELECT stops music. Sound-off mutes playback. This is a manually selected preview library, not the original automatic event-driven score.
- Important: DAC percussion and samples, some envelopes/vibrato/tempo behavior, and complete original loop logic are not yet faithfully reproduced. Some cues are jingles, and long cues are capped at 35 seconds before the preview tail. These are source-derived FM/PSG preview renditions, not full, bit-perfect original recordings. 30 cues have nonzero measured audio levels and the host music test verified all 30 DMA source ranges and clock rollover. Real-console audio mixing and FIFO timing have not been measured; the functional CPU probe does not simulate FIFO audio.
- Genesis Virtua Racing and Genesis Race Drivin' use different Z80 drivers. The experimental standalone `tools/music/genesis_sound_probe.c` executes donor driver instructions and captures register writes, with approximate timing; it is not validated for complete track extraction. The Airborne arcade revisions have separately inventoried DSP ROMs that are not yet decoded for music. None of these unverified outputs are presented as playable soundtrack rips. Do not represent all five donors' soundtracks as implemented. No external soundtrack audio or foreign game music is included.

## Hard/Race Drivin' starting position and graphics
- The three original loader spawn coordinates and gate positions are preserved separately. Loader spawn coordinates were outside the recovered collision ribbon. Each is projected onto its corresponding low-level source road approach, with source tangent heading and surface elevation. This is a GBA alignment correction, not a claim of exact original hardware spawn parity.
- Speed/Stunt: aligned (6930,46,7015), heading 16705; Super Stunt: (9191,0,11317), heading 16426; Autocross: (570,0,2256), heading 32768. All three pass nine footprint support checks. The source gate cross-section is shown as an enhanced-style guidance line, not a verified original decal. Loop practice starts are unchanged. Minimap marker follows the aligned start.
- Conservative consecutive eight-triangle group bounds skip offscreen candidates without altering source triangle order or range. Across 6,000 view samples, 2,584,000 conservative visibility checks passed and triangle candidate scans fell from 2,584,000 to 143,884 (group checks additional). This is not a total-renderer FPS figure. Exact group header regeneration verified.
- Assisted Airborne ground steering is bounded at high speed and approaching an unsupported edge advances only to a supported fraction of the proposed step, slowing rather than abruptly stopping one full step away. Raw flight mode unchanged. These are targeted playability corrections; original scenery and complete flight equations/race rules remain unfinished, as does human playtesting.

## Verification and limitations
- Full donor-backed source suite: 204 tests, all passed, no skips, on the gameplay/music implementation immediately before adding the verified cue-name labels. After the label-only change, the music host test, both linked builds, eleven legacy course functional runs and six Airborne functional runs passed. Each flight witness included takeoff, landing, recovery, and returning to a legacy course. These are bounded controller-driven ARM instruction-probe tests, not cycle-accurate emulation or full player playthroughs.
- 51 protected core private data inputs, 6 optional Airborne inputs, 2 new music inputs, 142 protected linked asset/state sizes and 49 feature symbols pass the build checks. Final integrated independent rebuild byte-identical. Existing save format, cheats, physics options, remastered profiles, replay and protected original geometry retained. Hardware FPS/audio remain unmeasured; unassisted stock-power loop limitations from the previous checkpoint still apply.

## Reproduce
From Source/, using supplied owner-private donors and PrivateBuildData:
```sh
python tools/music/extract_source_music.py /path/to/virtua-racing-deluxe.32x --output ../PrivateBuildData --evidence ../Evidence
python tools/music/verify_cue_catalogue.py /path/to/virtua-racing-deluxe.32x ../Evidence/32x_cue_identity.json
python tools/build_rd_start_alignment.py --rom /path/to/race-drivin.md --data ../PrivateBuildData --evidence ../Evidence/rd_start_alignment.json
python tools/build_rd_draw_groups.py ../PrivateBuildData/racedrivin_manifest.json ../PrivateBuildData/racedrivin_draw_groups.h
AIRBORNE_PREVIEW=1 bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/music-integrated
AIRBORNE_PREVIEW=0 bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/music-classic
VR_ROM=/path/to/virtua-racing.md VR32X_ROM=/path/to/deluxe.32x RD_ROM=/path/to/race-drivin.md RACE_DRIVIN_ROM=/path/to/race-drivin.md RD_DATA=../PrivateBuildData python -m unittest discover -s tests -v
```
The extraction script needs Python NumPy and libgme. Preserve earlier checkpoints; keep donor and derived private data out of the public repository. See Evidence/ for full logs and donor inventory.
