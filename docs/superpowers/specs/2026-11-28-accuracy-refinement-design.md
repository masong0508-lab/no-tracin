# Accuracy and rendering refinement

## Intent and authority

The user asked to continue improving, optimizing and honing the game's accuracy after the verified main release at `35351b359a05e43e9c50a0bf383e921cc7d667dd`. Existing instructions authorize complete implementation, ROM delivery and verified direct pushes to main, preserving all recovered content. This is a bounded continuation of those priorities.

## Findings and chosen approach

Use small corrections in the existing C/ARM implementation, backed by independent geometry, real production fixtures and linked-binary comparisons. This avoids replacing original data or retuning physics to hide errors. Broader renderer replacement and speculative arcade-physics tuning remain outside this pass because neither is supported by the current evidence.

1. Native finite-edge contacts quantize closest points to only 1/256 of an edge. Long original edges then produce an artificial component along the kerb. Increase precision on verified exterior road edges longer than 128 world units, where the old bin exceeds the source's half-unit coordinate resolution. Preserve internal seams, short edges and existing structure contacts, as well as finite endpoints, contact radius, broad phase and collision response. A broader prototype changed loop behavior and was rejected without changing any controller or playability gate.
2. Existing overlaps with source traffic boxes choose only a lateral exit. Include the top and bottom faces; keep existing lateral tie ordering and swept-contact semantics.
3. Source Deluxe gate payments do not advance the checkpoint event counter. Advance it once per paid gate and make checkpoint music a retriggerable event while retaining the idempotent automatic music request API.
4. Ideal camera frustum planes can reject pixels still visible under fixed-point projection. Use one conservative shared guard that covers reciprocal rounding and near clipping. Keep actual depth, near/far range, winding and final screen clipping unchanged.
5. Exact Remaster span assembly repeats polygon-constant work each scanline and converts already-aligned endpoints twice. Hoist the constant and remove redundant conversion only with exact-pixel and memory-guard equivalence evidence.

## Constraints

- Develop directly on main; no new PRs, force pushes or discarded history.
- Preserve all 67 current private input hashes, all 142 protected linked sizes and all 50 feature symbols.
- Retain 11 driving courses in both variants and six Airborne environments in Integrated.
- Keep source geometry, vehicles, soundtrack, cow audio, replay, menus, rendering profiles and physics timing.
- Maintain the 32 MiB ROM limit and existing IWRAM/EWRAM/stack guards.
- Original cartridges, extracted tables, full ROMs and private evidence remain private. Public tests use synthetic inputs or load protected inputs at runtime.
- Report instruction reductions as instruction reductions; do not infer console FPS or exact original parity from them.

## Verification and delivery

Each correction needs a pre-fix witness and a passing regression on production code. Frustum tests compare against an independently unclipped rendering path, including both sides, top/bottom and near-plane crossing. Span tests compare pixels and guards against the independent C reference. Run the complete private suite, a public-only build/test path, both complete builds, targeted actual emulator checks, preservation checks and exact-main CI. Deliver new ROMs and a versioned recovery package with hashes and honest limits, leaving the previous release available.
