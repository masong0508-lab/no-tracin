# Reflected Deluxe frame experiment — December 1, 2026

Continues 912298774ea263c3cddeb19e50a216bc6135b92b. Driving Balance remains the normal release. Mode 1 is balanced settling, mode 2 adds frame velocity-sum conservation, and this mode 3 instead combines mode 1 with symmetric frame reconstruction. No existing solver is removed.

## Prior evidence

GitHub run 46653255916/job 142662787568: 322 discovered tests, 234 passes, 88 private-data skips; both CI jobs pass. The 120 routes for each of modes 0/1/2 were grounded for all 240 ticks, collision-free, with no detached wheels and zero final steering.

| Post-braking metric | Default | Balanced | Conservative |
|---|---:|---:|---:|
| Neutral mean lateral movement | 2.160059 | 0.614258 | 0.719629 |
| Neutral max lateral movement | 4.605469 | 1.359375 | 1.425781 |
| Neutral mean forward movement | 684.257324 | 714.769727 | 712.466895 |
| Neutral max heading delta | 64 | 0 | 0 |
| Mirrored mean heading mismatch | 25.6 | 38.4 | 51.2 |
| Cross-slope mirrored mean heading mismatch | 36 | 68 | 68 |
| Mirrored mean lateral sum mismatch | 1.583691 | 1.642969 | 1.441797 |

The candidate also travels farther before braking. Mode 1 remains the best of these candidates on mean neutral drift, but not all steering measurements improve. The cross-slope heading mismatch motivates a separate frame-reconstruction test rather than artificial steering offsets.

## Frame construction

The legacy frame uses floor shifts in centroid, forward/right sums, orthogonalization, cross products and rest calibration. Mode 3 uses nearest-even rounding for these terms. Nearest-even commutes with reflection about an integer position, including half-quantum ties, when the reflected frame swaps left/right node identities and the rest calibration respects that symmetry. The existing normalization is retained. The new routine preflights all frame positions, relative offsets and calibration components, calculates the entire pose locally, and rejects degenerate or out-of-envelope results without writing partial state. The legacy fallback is unchanged and is not newly certified. The bounds ensure every new intermediate fits its existing 32-bit representation. No persistent buffers, steering settings, physical coefficients, contact rules, road geometry, or other solver changes. Only explicitly selected native Deluxe chassis use the new routine.

A 2048-pair source-only fixture compares actual frame reconstruction under bounded deformation and varying shear with nonzero symmetric pitch calibration. It checks reflected centroid and all three axes, unchanged nodes, default legacy mismatches and atomic fallback. The mode 3 build also runs the same 120 full synthetic routes, suspension, load and replay tests and all prior balanced-settle fixtures. These are scheduled checks, not yet reported passes. Synthetic geometry is not the private original maps. The true map and ARM timing impact is unknown.

## Private comparison

Normal dev.sh builds remain mode 0. For mode 3, use only fresh directories and the private locked inputs:

```sh
bash dev.sh verify
AIRBORNE_PREVIEW=1 SOURCE_MUSIC=1 NT_EXPERIMENT_BALANCED_SETTLE=3 bash tools/build_sh2_gba_llvm.sh PrivateBuildData build/experiment-mirror-frame-integrated
AIRBORNE_PREVIEW=0 SOURCE_MUSIC=1 NT_EXPERIMENT_BALANCED_SETTLE=3 bash tools/build_sh2_gba_llvm.sh PrivateBuildData build/experiment-mirror-frame-classic
```

The private execution container still cannot be opened during this pass. There is no new complete ROM. Keep all original recovery archives and the verified Driving Balance cartridges. Compare all four modes on the same compiler, map/controller, memory/stack and audio/flight gates before promotion. Reject changes that degrade handling or renderer timing, even if the synthetic reflection witness improves.
