# No Tracin — Source Animation Edition

ROM: 11,146,644 bytes; SHA-256 `bc9ccd13f2f00633f23e13a7d4a6b9aebe693f936c12f2ed8f851e8254e0ad0d`. Two independent ARM builds byte-identical. The 48 previous protected asset inputs, 142 linked asset/state sizes, 45 feature symbols and all 1,409 original model records are retained.

## Changes
- Original NTSC timing: source pre-race and race dispatch tables at $004CC6/$00502E advance through states 0/4/8, then the original VBlank swap routine at $001D70 resets the state when the SH2 signals ready. The nominal game cadence is 60/3 = 20 updates/sec; the original approach-speed conversion at $00AB10 independently divides by 20. Runtime animation clock now uses one source step per three GBA 60 Hz simulation ticks, not two. This is nominal timing, not a measurement of original hardware stalls.
- Crew 120-step scene now lasts nominally six seconds; 28 reachable mesh poses retained. Gates advance every two source steps (nominal 10 Hz) and original moving scenery angular counters at 20 Hz. Driving physics, track geometry, model scale and adaptive range are unchanged. Gate global phase remains an adaptation of the original proximity-gated counter, and the pit camera orbit is still the previous recreation.
- Exact extraction: 72 unique original camera transition sequences (24 per car class), 96 pointer-table entries, 1,512 stored signed pairs. Source handler $00B8A4 reads index 20 down to 1; row zero preserved but not labeled a played frame. Three class-specific initial-position tables and all six pit target groups preserved. 153 additional original source blocks (12,696 bytes) validated byte-for-byte and SHA-256 against the supplied cartridge. Original source target support: Big Forest four; Bay Bridge zero; Acropolis four; Highland one; Sand Park zero. This does not establish full pit camera choreography or replace unsupported original pit positions. Camera records are extracted, not integrated as a full cinematic.

## Verification
- Full suite: 199 discovered, 183 passed, 16 skipped, zero failures. Two skipped donor checks were subsequently run with RACE_DRIVIN_ROM and VR32X_ROM and passed; total distinct tests 185 passed, 14 skipped (Genesis Virtua Racing donor unavailable). Logs retained.
- 31 checked ARM/Thumb binary runs: 15 pit introductions, five Free Run pit starts and 11 grid starts; 7,228 animation-clock call-boundary checks, 11,626 physics steps. Every crew introduction displayed all 28 reachable phases. Minimum measured system stack headroom 2,368 bytes. Old ROM failed the new clock check. Initial grid test window was too short to finish countdown; rerun with 220 driving frames passed all 11.
- The functional instruction probe is not a cycle-accurate emulator. No fresh emulator or hardware FPS measurement. Exact original pit departure choreography and dynamic camera-state trace remain unfinished.

## Private reproduction
From Source/:
```
python tools/extract_vrd32x_animation_timing.py --rom /path/to/original.32x --output ../Extraction
bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/nt-animation-build
```
Source references: supplied verified USA ROM; public disassembly matiaszanolli/sega-vr-disasm, analysis/FRAME_RATE_ARCHITECTURE.md and corresponding 68K routines. All instruction witnesses checked on the unmodified cartridge. No original donor ROM included. Do not distribute donor-derived private assets publicly.
