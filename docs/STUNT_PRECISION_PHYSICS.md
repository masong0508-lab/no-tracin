# No Tracin' — Stunt Precision & Physics Optimization (November 27, 2026 US Central)

Owner-private continuation of All-Course Performance. No original donor geometry, model, palette, draw-distance limit, motion-mode setting or save format was removed or replaced. Both original builds remain available in earlier checkpoints. This is not an exact original arcade physics implementation.

## ROMs
- NoTracin_Stunt_Precision_Integrated.gba: 12,827,940 bytes; SHA-256 `df211661afc95dfd27d8ed48b2eec5fa50e298c7797cc8280b19046260eae2f2`.
- NoTracin_Stunt_Precision_Classic.gba: 11,162,808 bytes; SHA-256 `e80c31e4c2b610f311c23397e3ca74816954d09eebb8405ba0de6dc2853a1f88`.

## Accuracy changes
- `src/car.c`: low-speed loop braking clamps to zero instead of becoming a reverse impulse. For the GBA-native finite loop, radial contact loss is bracketed within the 60 Hz step, before a later ribbon edge/exit where applicable. A bounded binary subdivision runs only on a detected sign change; free flight uses the remaining tick fraction and records the separation position for stunt distance. It remains a discrete solver, not continuous analytic rigid-body physics.
- Separating airborne contacts no longer count as landings or add horizontal energy when the impact estimate is negative; the car is corrected above the contact surface without a false touchdown event.
- Existing motion modes, soft-body momentum handoff, crash/recovery, trick scoring and source Race Drivin’ suspension contacts remain enabled. No new magnetic loop constraint. The source-course `RD LOOP AID` is selectable and defaults on; it supplies bounded forward power only in its calibrated loop zone.

## Performance and preserved rendering
- `src/fill.s`: ARM7TDMI integer floor square root uses conditional instructions to remove a register copy each restoring digit. Same exact unsigned 32-bit result, no tables, additional RAM or stack. Host C fallback remains unchanged. `tools/test_arm_sqrt_exact.sh`: both previous and new compiled routines passed 262,144 inputs each (every 16-bit root's square, neighboring values, and pseudorandom full-range inputs). Whole test instruction count 41,307,518 -> 37,070,499 (-10.26%). This is not a full-game FPS gain.
- Matched Remastered/Fine Dots raster benchmark: 264/264 frames across 18 environments, identical output framebuffer hashes, face queue semantics and ranges. Raster instruction counts remain identical in this pass; the shared math improvement targets physics and other callers. Retains the previous pass's exact full-resolution scanline and depth bucket optimizations.
- 49 core and 6 optional protected private inputs, 142 protected linked symbols and 45 required gameplay symbols verified. Integrated independent rebuild byte-identical. IWRAM and EWRAM safety limits unchanged.

## Tests
- Full host suite: 200 discovered, 186 passed, 14 skipped, 0 failed. Exact 32X and Race Drivin’ donor tests executed, including native signed acceleration, contact sensor mask and scheduler witnesses, road geometry and pit animation checks. The new ARM sqrt is additionally covered by its own linked binary test.
- Stunt motion: low-speed brake-hold cases across all handling/motion modes; 279 observed within-step detachments; slow loop crest fall, fast supported crest, both exits, side departure, no false separating landing, soft-body handoffs, launch state and sloped Newton touchdown, with sanitizers.
- Original Race Drivin’ source-course practice loops: 72/72 assisted stock-engine/street-tyre combinations across four handling modes, two loop courses, three cars and three motion engines. No nitro or position writes after spawn. Additional 18/18 timed-boost witnesses, 8,207 driving steps; tuned unboosted witness passed. Stock unassisted attempts 0/18 in this fixture. The latter is a known limitation and does not prove all possible unassisted approaches impossible. Enable RD LOOP AID for reliable practice and preserve sufficient approach speed. Do not claim stock unassisted loop completion or full real-hardware playthrough.
- Final linked ARM functional checks: 11/11 legacy maps, 3/3 Classic source maps with replay, 6/6 Airborne banks takeoff/landing/recovery/replay/legacy reentry. All passed without observed invalid accesses. Not cycle-accurate emulation or measured hardware FPS.

## Missing donor and next validation
The remaining 14 skips all require the exact original Sega Genesis/SVP Virtua Racing (USA) image, not the 32X version. Accepted size: 2,097,152 bytes; SHA-256 `291e74f9b4d5a2c0f2b7cbf6f2e0fbf72c16cb6d83b1f58dda78209f9a64c486`. The original has not been located among available source/recovery inputs. Do not substitute a 32X ROM or bypass revision verification. On receiving the matching owner-supplied cartridge, set `VR_ROM` and rerun the suite. Remaining other limits: original Airborne scenery/flight equations/race rules, original replay implementation, cycle-accurate/hardware FPS and exhaustive human playthrough.

## Reproduction
From Source/:
```sh
bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/stunt-classic
AIRBORNE_PREVIEW=1 bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/stunt-integrated
bash tools/test_arm_sqrt_exact.sh
RD_DATA=../PrivateBuildData RD_ROM=/path/to/race-drivin.md RACE_DRIVIN_ROM=/path/to/race-drivin.md VR32X_ROM=/path/to/deluxe.32x VR_ROM=/path/to/virtua-racing-genesis.md python -m unittest discover -s tests -v
python tools/test_rd_native_loop_host.py --data ../PrivateBuildData --out /tmp/loop-witnesses.json
```
Keep this checkpoint and earlier verified recovery archives private. See Evidence/ for exact logs and matched render checks.
