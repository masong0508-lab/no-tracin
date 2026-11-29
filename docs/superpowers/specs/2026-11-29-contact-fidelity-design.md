# Contact fidelity and rendering efficiency

## Intent and authority

Continue the complete No Tracin game from main commit `084ec660678c536397f8deb96fafdf055c2d5aea`. The user authorized continued physics, native/HD and Airborne improvements, preservation of all recovered content, and verified direct updates to main without pull requests. The isolated rebuild reproduces the delivered Performance Integrated ROM and ELF byte for byte.

## Global constraints

- Preserve all 67 locked private inputs, 142 linked-size guards and 50 required feature symbols.
- Preserve 11 driving courses, six Integrated Airborne environments, garages, vehicles, source starts, source traffic, music, replay and prior releases.
- Keep the 32 MiB ROM limit, `__bss_end <= 0x03007B00`, `__ewram_end <= 0x0203F000` and dedicated 4 KiB system stack. Do not relax guards.
- Preserve source geometry, fill patterns, palettes, draw distance, queue capacity, simulation speed, spring/grip/engine parameters and physical regression acceptance limits.
- Original assets, complete ROMs and private evidence remain private. Publish implementation and the standard custom-course cartridge to the existing GitHub main without force pushes or new pull requests.

## Same-tick Deluxe suspension

The preserved 144-case map/motion/handling matrix reproduces exactly. Its largest residual straight-line displacement occurs on Highland with RD Classic motion and Soft-Body/Arcade handling. The road has equal left/right height samples at drift onset, and mirroring its height query does not change the trace. The existing sequential anti-roll term mixes one current compression with its partner's previous-tick compression. A pure-heave witness produces unequal left/right wheel loads despite equal present and previous compression on each side.

Extend the existing native same-tick suspension path to the native-scale Deluxe chassis. Resolve each wheel's actual existing ground contact once, retain its contact and local projection, and compute one equal-and-opposite anti-roll force from the two valid current compressions of each axle. Retain the existing magnitude, sign-symmetric rounding, spring/damper forces, bump limits, wheel-detachment criteria and order of applying body impulses. Native Race Drivin' behavior and the custom-course solver must remain unchanged. No steering correction, heading clamp, reduced grip or terrain flattening is permitted.

Acceptance is causal: equal current axle compression must not generate anti-roll force because both sides moved together. Actual source-map drift is measured separately; the fix is not a promise of zero drift on every uneven road or motion profile. Preserve real cross-slope response, faster downhill motion, detached-wheel behavior and reset/replay determinism. Source-faithful RD Classic steering arithmetic may retain intentional short-pulse asymmetry; do not silently rewrite it to satisfy a generic symmetry assumption.

## Finite-face Airborne contact

The legacy path rounds plane time to Q16 before polygon admission, then independently rounds movement to world Q8. An exact rational plane intersection is necessary but insufficient: the stored world pose can still lie outside the admitted polygon. The retained boundary sample reproduces false admissions, missed faces and unsupported rounded poses.

Define contact as an above-to-below crossing of an eligible original face, admitted at its exact rational intersection, with a supported representable horizontal output on that same face. No expanded polygon, permissive tolerance, changed source plane or unbounded position adjustment is allowed.

The pure face helper accepts arbitrary native integer endpoints. The game sweep uses the native lattice corresponding to its world-Q8 state (`AIR_NATIVE_SCALE`, currently 32 native units per world quantum) and rejects either horizontal endpoint unless both coordinates are aligned modulo 32. Native depth has no extra alignment restriction. Document the representation in the API. Return the selected horizontal coordinates with depth so `sweep_floor` consumes the certified pose instead of reconstructing it from the rounded time. The public Q16 time remains useful as a summary but must not decide which of two distinct same-bin crossings is earlier.

For each exact intersection, consider only the integer lattice cell containing it. Preserve the old horizontal output if it is a supported corner of that cell. Otherwise choose the supported corner nearest to the exact intersection, breaking equal distance by lower native Y then lower native X. If an axis lies exactly on a lattice boundary, do not consider a farther neighboring coordinate on that axis. A supported candidate must also yield an original anchored native depth within signed 32-bit range, checked before narrowing. If a preferred corner has an invalid depth, continue considering the other cell corners. A face with no supported, depth-representable cell corner cannot return a certified contact. Select the earliest representable face by exact rational time, using the original face ID only for truly equal times. Reevaluate original anchored height at the selected horizontal output. This bounds each coordinate error to one lattice quantum without changing face boundaries.

Use bounded integer arithmetic that compiles on ARM7TDMI. The existing movement bound is +/- 2^20 native units per axis and support slopes are bounded by +/- 196608 Q16. Keep an audited fast path for the actual source geometry and a defined wide fallback for generic signed-coordinate test geometry. Prove intermediates, exact ordering and nearest-corner selection; do not rely on host-only `__int128` in production. Independent host oracles may use wider arithmetic. Avoid new persistent buffers or replay-layout changes.

## Measured rendering work

The exact baseline profile still spends a material part of native Remaster drawing in the polygon left-edge loop executing from cartridge ROM. Evaluate moving only that exact loop to a small IWRAM subsection, preserving its arithmetic, branch conditions, destination sequence and return state. The initial candidate is approximately 32 bytes and adds no stack or persistent data. Do not move the entire polygon setup into the remaining memory budget.

Ship the optimization only if a matched control establishes identical queues and pixels and actual mGBA shows a measurable benefit. Instruction-fetch counts identify work; they do not establish emulator or hardware FPS. Preserve all graphics profiles, clipping, odd/even endpoints, offscreen spans and guarded memory writes. Report isolated placement measurements separately from whole-game timings whose vehicle poses may change with physics.

## Review and delivery

Each bug gets a failing production-code regression before implementation. Independent task reviews examine specification compliance and code quality; a final review examines integration and memory/stack effects. Preserve a recoverable source/evidence checkpoint before long validation. Run complete private and public-only tests, both complete cartridges, the standard cartridge, checked ARM scenarios and actual mGBA driving/audio/replay checks. Compare the delivered Performance baseline with the new ROM using identical controller traces and settings. Publish reviewed source to main, verify exact-head CI, then deliver fresh Integrated/Classic ROMs, a combined cartridge package and complete private recovery with source identities, hashes, evidence and explicit limits.
