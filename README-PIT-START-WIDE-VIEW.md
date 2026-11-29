# No Tracin — Pit Start & Wide View Edition

Owner-private GBA release built from Stability Verified, November 27, 2026.
ROM: NoTracin_Pit_Start_Wide_View.gba, 11,056,224 bytes.
SHA-256: `795ff380e7898473038f3bb8726a917624e52e0c73024e4ed1221c5780d9627d`.

## Controls and behavior
- In Options, choose VR START: GRID or PIT INTRO. On the five original 32X course selection screens, SELECT also switches the option; use A to enter. Grid is the default for existing/new saves unless a pit preference is saved. The preference uses a separate checksummed SRAM record, keeping the old save format.
- Arcade PIT INTRO shows a brief animated camera around the player's stationary vehicle at a cartridge-derived side-lane position, then uses the existing race grid and countdown. A/B/START skips the new intro. In Free Run the car spawns on that lane after the intro, allowing the player to drive from it. The original 32X ROM's exact pit-start animation routine has not been decoded. The five locations are verified source-road candidates, not proof that Sega used those exact start poses or camera movements. No race scoring or elapsed race time is added during the intro.
- Original grid coordinates, vehicles, rivals, track geometry, collision surfaces, scale, physics options, and imported-map thumbnail fixes are unchanged.
- For longer viewing distance choose Options > 3D VIEW RANGE > FAST WIDE. This uses the existing half-line rendering option, begins at 1500 game-world units, and adapts between 1200 and 2400 according to render load and polygon-list headroom. FULL retains full scanlines and an adaptive range, with revised per-course ceilings below. Actual view distance depends on scene complexity; the ceilings are not a guarantee of sustained distance or frame rate.

| Course | Previous FULL ceiling | New FULL ceiling | Matched grid world-draw instructions before | After | Reduction |
|---|---:|---:|---:|---:|---:|
| Big Forest | 1900 | 2300 | 156,942 | 153,611 | 2.12% |
| Bay Bridge | 1600 | 2100 | 153,716 | 151,064 | 1.73% |
| Acropolis | 1650 | 2100 | 184,441 | 180,956 | 1.89% |
| Highland | 1800 | 2300 | 167,776 | 164,879 | 1.73% |
| Sand Park | 2400 | 2400 | 140,286 | 135,549 | 3.38% |

The optimized frustum rejects depth-invisible groups before calculating lateral position and hoists camera coefficients. 2,000,000 randomized exact integer visibility comparisons matched the prior formula. The matched grid render comparisons above used the same range and identical framebuffer hashes. In FAST WIDE the final binary had reached range 1400 at the sampled initial grid frames versus 1200 previously, but the wider view needed more world-draw instructions. Later frames reduced the range to maintain the configured load budget. No measured FPS improvement is claimed: the ARM instruction probe is functional, not cycle-accurate, and mGBA/hardware measurement remains unavailable.

## Verification
- 193 host tests discovered: 177 passed, 16 skipped on the initial suite invocation. Two cartridge-dependent Race Drivin' tests were separately rerun with the correct RACE_DRIVIN_ROM variable and passed. Thus 179 distinct tests passed; 14 tests requiring the missing original Genesis Virtua Racing donor remain skipped. Zero observed test failures in the completed suite.
- Focused new tests rerun on the final source: both passed, including source donor pose extraction and two million visibility comparisons.
- Final ROM checked under ARMv4T functional instruction execution and memory-boundary monitoring: 11 normal grid/map entries with driving and live motion switching/restarts; 5 pit-intro-to-grid tests; 5 pit-intro-to-Free-Run side-lane starts and driving; 5 FAST WIDE tests. All 26 cases passed, totaling 14,358 physics steps. Deepest observed system stack: 1,728 / 4,096 bytes, leaving 2,368 bytes. Additional pit-select/SRAM-save/reboot test passed. These are short controller-driven tests, not full races or cycle-accurate emulation.
- Two independent final builds produced byte-identical ROMs. All 46 prior private protected data inputs remained unchanged; the new pit pose header brings the count to 47. 142 linked asset/state sizes and 44 feature symbols passed the release lock. Dedicated system stack and linker memory protections remain active. The first culling implementation exceeded the IWRAM budget, was simplified, then linked successfully. The final IWRAM end is 0x03007AF4 (below 0x03007B00 enforced limit), EWRAM end 0x0203EDAC (below reserved system stack at 0x0203F000). Do not remove the memory guard to increase code size.

## Rebuild
From Source/:

```sh
bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData build/release
```

The original donor cartridge images are not included. Generated private data are for the owner-private build, not public redistribution. Evidence/ contains final logs, donor pose report, baseline comparisons, and initial failed-build evidence. The earlier suite began before final save/FAST WIDE changes; final focused tests, dual builds and binary probes exercised those changes. The standalone ROM and the packaged ROM have the same SHA-256.

## Remaining limitations
Exact Sega pit sequence and start-pose identity, original suspension/gravity timing, unassisted stock Race Drivin' loops, full emulator races, and hardware FPS verification remain unresolved. No speculative geometry or gravity changes were made in this pass.
