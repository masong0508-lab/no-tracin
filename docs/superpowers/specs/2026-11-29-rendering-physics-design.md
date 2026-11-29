# Rendering, native levels and steering refinement

## Intent and authority

The user requests faster rendering, better graphics, HD/native driving and Airborne levels, and investigation of a suspected leftward pull. Continue the full recovered game at `46e2b977904cd31cf5c93abd698d747acd611132`, directly on main, with tested ROMs and recovery delivery. The existing instructions authorize implementation and publication without a new PR or permission round. Here HD is interpreted as the native Hard/Race Drivin' family in context; improvements also cover the existing high-detail renderer. No new platform or engine is introduced.

## Constraints

- Preserve all 67 locked private inputs, 142 linked-size guards and 50 required feature symbols.
- Preserve 11 driving courses, six Integrated Airborne environments, garages, vehicles, source starts, source traffic, music, replay and the prior delivered release.
- Keep the 32 MiB ROM limit, `__bss_end <= 0x03007B00`, `__ewram_end <= 0x0203F000` and dedicated 4 KiB system stack. No guard relaxation.
- Preserve original geometry, fill patterns, palettes, draw distance, queue capacity and simulation speed. Render work may be reused or relocated, not hidden by dropping detail.
- Original assets and full ROMs remain private; source and the standard custom-course cartridge go to GitHub. No force push or new pull request.

## Findings and chosen approaches

### Steering and chassis

On a flat collision-free course, the stock soft-body moves about 33–37 world units left after 240 throttle-only steps. Reversing the left/right tyre evaluation reverses the drift; reversing suspension order does not. `point_acceleration` reads impulses already gathered from the earlier tyre. A simultaneous solver reduces bias but changes coupling more strongly and increases transient motion. Alternating the first side within each axle using the existing simulation step preserves the sequential solver while reducing tested drift below two units and lowering peak instantaneous rotation. It introduces no wall-clock state.

Arcade integer damping additionally retains a negative one-unit yaw after steering release; native ground profiles can retain small yaw magnitudes in either direction. Use a reflection-symmetric damping step that reaches zero without forcing the vehicle's heading.

The corrected tyre calculation changes trajectories. Existing automated loop controllers were calibrated against the old biased solver. Preserve every loop completion criterion, source start, engine/grip/boost setting and assistance bound. Recalibrate only test-controller lookahead/damping/deadzone where necessary, retain the old controller results as evidence, and separately prove cartridge control and replay/reset behavior. Do not claim that unchanged input recordings follow the old trajectory.

### Rendering and graphics

The exact-pixel Remaster span walker occupies 292 bytes but executes from cartridge ROM. The baseline has 908 bytes beneath its absolute IWRAM guard. Relocating only this routine to its own IWRAM subsection preserves its instruction sequence and pixels. Controlled cartridge comparisons, differing only in the branch target, isolate bus-memory performance from gameplay changes. Moving both polygon setup and walker would consume essentially all spare IWRAM and is not selected.

Banked backdrops classify a two-pixel pair from its first pixel, causing stair steps in Remaster mode. Correct the second pixel only on the crossing pair using the same world-up equation; preserve legacy paired profiles and the upright path. An independent per-pixel oracle covers upright, inverted, vertical and oblique poses.

Native source road triangles often share two exact Q4 vertices with their neighbor. Reuse these two view transforms only for verified adjacent compatible pairs, retaining face order, each face's settings, culling and the existing queue reservation. Unpaired or incompatible geometry retains the original path. Do not widen native culling without a demonstrated missing-pixel witness.

### Airborne

The 56-group selection cap can discard visible terrain in Banks 1 and 3 while the existing 640-face queue still has room. Preserve the nearest 56 and their order, then traverse additional eligible groups using remaining capacity and no larger persistent buffers. No cap change, duplicate submissions or altered simulation is permitted. Adaptive queue pressure uses the headroom after the original near set; measured work still includes the complete draw and flush under the unchanged timing limits.

A separate boundary probe found that rounding a swept plane intersection before testing its finite polygon can admit an unsupported face or miss the correct one. The investigation showed that exact rational membership alone can still leave the Q8-rounded contact unsupported. The contact correction is therefore deferred until its representable-contact contract is established; no permissive epsilon, contact snap or landing-code change is included in this release. Diagnostic evidence is retained for continuation.

## Verification and delivery

Each behavior change gets a failing production-code regression before its implementation. Test byte/pixel equivalence for optimizations, independent geometric oracles for boundary fixes, no-input and mirrored controls for steering, all native loop cases with unchanged physical acceptance limits, and all six Airborne banks. Run the complete private suite, public-only suite, both complete builds, actual mGBA driving/audio checks and checked ARM memory/stack tests. Measure final emulator frame windows separately from the isolated relocation comparison. Record exact identities and remaining coverage gaps. Publish verified source directly to main, check that exact revision's CI, then deliver both fresh ROMs and a recovery package while retaining the previous release.
