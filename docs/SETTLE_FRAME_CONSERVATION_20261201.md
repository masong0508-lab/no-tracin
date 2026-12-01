# Experimental chassis frame velocity conservation — December 1, 2026

Continues 030db6c6c4d6a16e62bb7cfa587bc6401365cd8e. The default release solver and the previous opt-in balanced solver are unchanged. A second explicit experiment retains the exact balanced arithmetic and corrects the sum of the sixteen equal-mass frame-node velocities after internal settling. It does not constrain vehicle heading, remove contact impulses or claim conservation of angular momentum, energy or the entire vehicle's momentum. The hubs and wing masses are not included in the sixteen-node centroid.

## Evidence from the preceding source-only matrix

GitHub run 46651410342, job 142656297648 passed 310 discovered tests, including 88 skips for missing private assets. Both exact-head jobs were green. The extracted 120 synthetic chassis routes per solver all spent 240 ticks grounded, with no hits or detached wheels and centered final steering. The 40 neutral routes per solver yielded:

| Metric | Default | Balanced |
| --- | ---: | ---: |
| Mean absolute lateral movement (world units) | 2.160059 | 0.614258 |
| Worst absolute lateral movement | 4.605469 | 1.359375 |
| Largest absolute heading change (Q16) | 64 | 0 |
| Mean longitudinal movement | 684.257324 | 714.769727 |
| Flat-only mean absolute lateral movement | 1.396484 | 0.833984 |

Across 40 left/right pairs, reflecting cross-slope sign as well as steering, mean absolute paired heading mismatch rose from 25.6 to 38.4 angle units, lateral sum mismatch from 1.583691 to 1.642969 world units, and forward-distance mismatch from 3.075195 to 5.960059 world units. The balanced solver therefore improves neutral drift in this fixture but does not improve every steering response. Its extra longitudinal travel is not established as more accurate to the original game.

## New experimental mode

The preflight captures the exact initial sixteen-node velocity sum. After the balanced full or partial settling operation, the residual is divided by sixteen; the uniform part is applied to every frame node and the fractional part is distributed in one-quantum corrections over paired nodes. The resettable simulation step rotates the pair order and alternates the side receiving any odd quantum. Roof pair 14/15 has reversed side ordering. Attached wings follow the mean translation correction; detached wings and all hubs remain untouched. No new persistent state or position changes. All preflight bounds remain; worst-case initial and predicted sums are bounded by 16*32768 and 16*819200 respectively, and the correction and updated histories fit signed 32 bits. This does not guarantee any behavior of the unchanged out-of-envelope fallback.

The third synthetic build runs the same complete chassis matrix and prior contact, grade, tyre, replay and partial-settle controls. The 4,096-frame independent wide reference checks exact sums, no position changes, detached-node preservation, and per-node uniform or one-quantum adjustments, with at most one split pair. The 1,008 signed translation/phase fixtures verify exact residual sums and equal allocation over all sixteen phases. The same input paths now log acceleration endpoints immediately before braking as well as the final post-braking endpoints. Compare all three variants in CI without hiding adverse results. These are scheduled source tests, not pre-asserted passes.

## Private evaluation and release gate

Use the existing private workspace and asset locks. Mode 0 is the default, mode 1 the prior balanced solver, mode 2 this frame-conservative alternative. The regular dev.sh command clears the experiment switch. Each candidate requires a fresh separately named directory and emits an explicitly experimental ROM and marker.

```sh
bash dev.sh verify
AIRBORNE_PREVIEW=1 SOURCE_MUSIC=1 NT_EXPERIMENT_BALANCED_SETTLE=2 bash tools/build_sh2_gba_llvm.sh PrivateBuildData build/experiment-conservative-settle-integrated
AIRBORNE_PREVIEW=0 SOURCE_MUSIC=1 NT_EXPERIMENT_BALANCED_SETTLE=2 bash tools/build_sh2_gba_llvm.sh PrivateBuildData build/experiment-conservative-settle-classic
```

The execution container remains inaccessible; the private archive cannot be restored in this continuation. Neither experimental solver has been promoted to the complete playable release. The next private test must compare the 180-case native map neutral matrix, all steering profiles, braking, recovery and the actual Sand Park controls, then check full cartridge timings, stack, original loop/flight routes and audio/replay. Preserve the latest Driving Balance ROM and all recovered inputs. No data, source map, vehicle geometry or soundtrack has been removed.
