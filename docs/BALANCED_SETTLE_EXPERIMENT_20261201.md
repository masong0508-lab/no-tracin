# Experimental Deluxe settling refinement — December 1, 2026

Continues the diagnostic checkpoint ff471b1e08eb595e6530750a3b3c21c5ced23a0f. The latest verified playable release is Driving Balance (483362a). The original soft-body settling function remains the default. The new implementation is opt-in, restricted to native-scale Deluxe rigs, and does not replace native Race Drivin' or the custom solver. No private assets, save/replay layouts, gravity, steering curves, gear ratios or road geometry are changed.

## Implementation

The candidate applies sign-symmetric nearest rounding (ties away from zero) to the combined angular-velocity cross products, the equal-mass frame translation, and the rotation at each attached node. Unlike separately flooring each angular term, it sums the wide products first. After stress/contact, the partial correction uses a signed quarter step with a one-quantum minimum toward the target, avoiding a persistent one-sided residual. The solver still damps toward rigid frame motion; it does not force the heading or position.

The candidate checks the whole attached frame before writing any history: axes within +/-32768, positions within +/-2^29, relative positions and velocities within +/-32768 Q8. The angular numerator is bounded by six products of 32768 squared, angular components by 196608, and rotational products by twice 196608*32768. The final target is at most 819200 Q8 in magnitude. The wide products therefore fit signed 64-bit and the target, partial-step difference and updated history fit signed 32-bit. On an out-of-envelope state the candidate does not write any nodes; the dispatcher uses the unchanged solver. This is not a new safety guarantee for the legacy fallback. No persistent allocation or replay-state change.

## Source-only regression

```sh
python3 -m unittest discover -s tests -p test_deluxe_suspension.py -v
python3 -m unittest discover -s tests -p test_settle_rounding.py -v
```

The opt-in native Deluxe synthetic fixture runs the existing seven load, slope, edge-contact, tyre and replay tests plus three new tests. The new cases exercise the real settle dispatcher across 6,000 mirrored partial-settling magnitudes, exact full translation and angular fixtures, attached/detached wing history, non-Deluxe scope and preflight rejection without partial writes. The prior diagnostic still compiles the default legacy function. These fixtures do not establish the candidate's effect on a source-map straight or actual GBA performance.

## Private evaluation

Normal `bash dev.sh build all` clears the experiment switch. The explicit candidate command requires a previously nonexistent directory with the prefix experiment-balanced-settle-; it retains the existing asset and linked memory guards, emits a separately named ROM and writes an EXPERIMENTAL.txt marker.

```sh
bash dev.sh verify
AIRBORNE_PREVIEW=1 SOURCE_MUSIC=1 NT_EXPERIMENT_BALANCED_SETTLE=1 bash tools/build_sh2_gba_llvm.sh PrivateBuildData build/experiment-balanced-settle-integrated
AIRBORNE_PREVIEW=0 SOURCE_MUSIC=1 NT_EXPERIMENT_BALANCED_SETTLE=1 bash tools/build_sh2_gba_llvm.sh PrivateBuildData build/experiment-balanced-settle-classic
```

These commands are provided for the next restored private workspace, not a claim that the complete candidate has been built. The execution workspace was unavailable during this continuation. Preserve the previous complete archives and exact-head release ROMs. Compare the candidate with a freshly rebuilt default using the same compiler and private inputs. Run the 180-configuration neutral drift matrix, mirrored steering pulses, actual Sand Park source-grid controls, repeated stress recovery, unchanged native loop and other course tests, all six Airborne scenarios and audio/replay suites. Check linked memory and measured ARM/mGBA timing: wide products and preflight checks may increase per-tick cost. Do not activate the candidate unless the full evaluation supports it. Never mistake the standard public CI cartridge for the complete game.
