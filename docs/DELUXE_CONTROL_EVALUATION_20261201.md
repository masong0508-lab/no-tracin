# Native Deluxe control evaluation — December 1, 2026

Continues mirror-frame checkpoint `ab38860b2c7ff6deeab027b503fe29e1db02a407`. Its GitHub jobs passed (335 discovered tests, 88 private skips); 2,048 reflected frames match the candidate exactly, but full synthetic driving still has mixed results. Driving Balance remains the default and latest verified full release. No previously recovered content or private lock changed.

## Recovery and actual original-map evaluation

The execution container is accessible again. The current exact-head CI source archive and earlier owner-private recovery archives recover 65 of the 67 locked build inputs with matching SHA-256, including all geometry, models, Airborne and soundtrack inputs. The only missing locked headers are `rd_cow_placements.h` and `vrd32x_race_fixture.h`, which the full release verifier correctly rejects. Do not replace these with guessed bytes or weaken the lock. `tools/recover_locked_inputs.py` extracts only hash-matching locked files from owner-supplied archives, refusing conflicting existing files; use the original full Contact Fidelity recovery archive to complete them. Keep the older complete recovery archive, donor lock and historical files separately; the small capsule does not replace that history.

Reproduced the existing native map-reset matrix with the locked source inputs: 5 Deluxe maps, 3 classes, 3 motion profiles, 4 handling profiles (180 neutral routes) and 15 short RD Classic/Soft-Body left/right pulse pairs, 60 settle ticks followed by 120 throttle ticks. These use real game map/contact and control code in a host fixture, not an emulator or a complete lap. The default endpoint means reproduce the preceding Driving Balance report. Added a second matrix with paired small hub-history disturbances at ticks 40 and 80 and the existing stress interval, only for active soft bodies. No artificial heading locks. All 210 cases per mode for the four existing solvers remained grounded, with no collision/boundary blocks, lost wheels or residual steering, both with and without disturbances.

| Candidate | Neutral mean abs lateral | Worst abs lateral | Mean paired heading mismatch | Mean paired lateral mismatch | Mean forward travel |
| --- | ---: | ---: | ---: | ---: | ---: |
| Default | 0.787652 | 4.210938 | 34.133333 | 2.030729 | 463.263802 |
| Balanced | 0.800282 | 5.199219 | 55.466667 | 3.929167 | 465.679644 |
| Conservative | 0.615278 | 4.101563 | 59.733333 | 3.060417 | 465.411458 |
| Mirror-frame | 0.632378 | 3.886719 | 55.466667 | 2.864844 | 465.860590 |

These are world units and Q16 heading units. None of the broader candidates beats the default on both neutral and paired steering criteria. The conservative and mirror modes reduce mean neutral drift but worsen average paired heading mismatch. With controlled disturbances, the default/ balanced/ conservative/ mirror mean neutral drifts are 0.759093/0.814540/0.652365/0.695595; their paired heading mismatches are 29.866667/89.6/64/55.466667. A partial-only damping correction preserves all ordinary 210 endpoints but worsens the disturbed mean drift (0.802669) and paired heading (42.666667). Other isolated hub/drag/frame and simultaneous-axle variants were tried in private overlays, not accepted into production. Full rejected endpoints remain in private evidence. In particular simultaneous-axle evaluation worsened steering and some perturbed combinations produced contact failures. No synthetic or host result is claimed as a new cartridge or hardware measurement.

## Independent grounded brake-priority candidate

On Deluxe, simultaneous throttle and brake can select different drive/brake/RPM behavior in the different handling paths. Grounded command normalization now has an explicit opt-in implementation: when both buttons are pressed on a native-scale Deluxe road, clear A before all handling, tyre and gearbox decisions, so B has its existing brake/reverse behavior. Single buttons, steering, other modifiers, airborne tricks, fly cheat, custom and native RD paths remain unchanged. This is an input-priority decision, not a change to gearing, torque, donor drivetrain, grip, suspension or default settling. Normal builds retain the existing behavior pending full release validation.

Actual-map test compares brake alone with both buttons from a settled start and after 60 throttle ticks, across all 180 configurations. Each comparison observes 60 simulation ticks and checks full Car state plus active chassis node histories, wheel loads and classic drivetrain state. Brake-only trace is also repeated from reset. All 360 pairs stay grounded, collision-free and unblocked in both versions. The old paths diverge in all 360 pairs (21,600 tick snapshots); the candidate matches every tick in all 360 pairs. All 420 single-button driving endpoint records (including the disturbed matrix) are identical to default. A source-only test checks 98,304 input masks across scopes; all pass. All 45 inherited synthetic Deluxe solver tests pass locally. The initial source-only test stub declared the game's existing external variable static; this fixture error was corrected and rerun successfully. No production code change was needed for it.

Run the private comparison with the original locked geometry and current source:

```sh
python3 tools/compare_deluxe_handling.py --data PrivateBuildData --out Evidence/deluxe-control --modes default brake --jobs 4
python3 -m unittest discover -s tests -p test_deluxe_brake_control.py -v
```

The comparison deliberately validates the 55 required core inputs, not the two unrelated fixture tables or audio/flight inputs, and does not run or bypass the full cartridge build. For a private full candidate after restoring all 67 inputs, mode 4 uses only the brake change, with the normal solver:

```sh
bash dev.sh verify
AIRBORNE_PREVIEW=1 SOURCE_MUSIC=1 NT_EXPERIMENT_BALANCED_SETTLE=4 bash tools/build_sh2_gba_llvm.sh PrivateBuildData build/experiment-deluxe-brake-integrated
AIRBORNE_PREVIEW=0 SOURCE_MUSIC=1 NT_EXPERIMENT_BALANCED_SETTLE=4 bash tools/build_sh2_gba_llvm.sh PrivateBuildData build/experiment-deluxe-brake-classic
```

Both complete ROMs, memory/feature guards, all private regressions, original loop/flight/audio/replay and stock-speed actual controller validation are still required before promotion. Do not treat the public custom-course build as a complete game. Keep the Driving Balance cartridges and full recovery archive. The current environment recovered genuine source-map test coverage, not a finished new ROM.
