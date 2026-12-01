# Soft-body settling diagnostic — December 1, 2026

Baseline: Driving Balance, 483362a0828076ed053e775d1947f549321605fe. No production code, private inputs, ROM bytes, physics settings, replay layout or build flags changed by this diagnostic.

## Finding

`src/softbody.c::settle()` uses `v + ((want[k] - v) >> 2)` in its partial damping path after a knock. Arithmetic right shift rounds negative fractions toward minus infinity. With a desired velocity of zero and a pair of velocities +1 and -1 in Q8 units, the results are 0 and -1, not a mirrored pair. For residual magnitude 3 the results are +2 and -3. The negative residual eventually persists while the positive one disappears.

An independent integer arithmetic check across magnitudes 1–6000 found 4,500 biased pairs and a maximum net error of one Q8 velocity quantum per pair per partial settling update. This is an isolated signed arithmetic defect, not a measured map-drift rate. Partial damping is called when chassis stress remains after contact/constraint handling; it cannot by itself establish the cause of neutral drift on a smooth straight.

A proposed replacement computes the quarter step using C signed division and a minimum nonzero correction:

```c
s32 step = delta / 4;
if (!step && delta) step = (delta > 0) - (delta < 0);
```

For a stationary target, an independent arithmetic sweep of all 6,000 mirrored input magnitudes converges exactly in at most 31 updates with no mirror mismatch. This is a candidate, not an installed physics change.

The full settling path has a separate signed-rounding issue in its angular velocity sum and subsequent cross-product shift. A controlled Q14 yaw witness with opposite small synthetic sine values 1–128 and a fixed 16-world-unit lever arm yields mismatched lateral velocities in 96 of 128 cases in the arithmetic model. The test compiles the existing production function for the same isolated witness. These are synthetic orientations and fixed moment arms; no claim of physical steering or original-course error magnitude follows.

## Executable diagnostic

`python3 -m unittest discover -s tests -p test_settle_rounding.py -v`

The test extracts the exact current production settle function, compiles it in a synthetic equal-mass-node fixture, checks the old biased outputs against an independent integer formula, and compiles a second copy with only the proposed partial correction. The second copy must converge with no net mirror correction. The full-yaw witness remains diagnostic only. The legacy characterization is deliberately a known-defect witness, not a claim that the old solver is correct; replace it with strict production invariants when implementing the eventual fix.

## Acceptance before changing the playable build

- Restore the complete Driving Balance private recovery workspace, verify every locked input and reproduce the reference cartridges. The execution workspace could not be accessed during this continuation; the complete 524 MB archive has not been reopened here.
- Implement candidate rounding initially only for the adapted Deluxe chassis, leaving native donor/reference paths unchanged. Audit full-path angular and cross-product rounding separately, and verify signed bounds before adding arithmetic to the hot solver.
- Run the unchanged five-map/three-class/twelve-mode neutral matrix, mirrored steering pulses and actual Sand Park source-grid controls. Compare mean, worst and individual lateral drift; require no unintended changes to genuine bank/grade response or collisions. Include repeated bumps and stress recovery.
- Run private regression suites, both complete builds and memory guards, 72 native loop controls, all 22 driving-map probes, all six Airborne scenarios and actual mGBA controls/audio. Do not force heading or change grip to hide the measured defect.
- Publish a gameplay change only when those checks pass. Keep prior full release available. This commit is diagnostic-only; it neither claims a fresh complete ROM nor activates the candidate in the game.
