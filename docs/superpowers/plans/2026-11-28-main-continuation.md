# Main continuation implementation plan

The user authorizes verified direct updates to main and prohibits new pull requests. Continue without another approval pause. Use Superpowers debugging, regression-first fixes, independent review and verification before completion.

## Goal and constraints

Preserve the recovered game and all original assets; incorporate every old PR head; fix reproducible failures; deliver full ROMs and a durable checkpoint. Keep all 11 driving courses, six Integrated Airborne banks, garages, classes, starts/models, replay and audio. Preserve all release guards and Git history. No force pushes or private donor payloads in public GitHub.

## Progress

- [x] Recover all 641 original files and reconcile original manifests, Stunt Garage and Map Fidelity.
- [x] Fast-forward verified main from 880cdef to b261031, retaining 157 commits and all PR heads; close obsolete PRs after ancestry/review checks.
- [x] Restore recovered source additively, preserving 67 public-only files.
- [x] Reproduce and repair GCC camera/linker failures and both exact-contact layouts without removing content.
- [x] Separate private fixture data while retaining exact checks.
- [x] Reproduce roof stalls, implement bounded recovery and retain legitimate inversion.
- [x] Restore actual audio and public menu/standalone-course harnesses.
- [x] Recover after workspace restart, save a private checkpoint and rebuild identical full ROMs.
- [x] Independently review core and final harness changes; capture fresh full-build driving, Airborne and audio evidence.
- [x] Finish all 261 full host cases without skips, the public source suite, both full builds and five public mGBA controller cases.
- [x] Publish reviewed source directly to main; diagnose and repair the fortified-libc host-fixture error found by the first CI run.

## Delivery condition

Require green Actions on the delivered main SHA and save both full ROMs plus the refreshed private recovery checkpoint before reporting completion. The private release metadata records that exact SHA, check URLs, artifact hashes and delivery results; these external results are recorded after the source commit is created.

The continuation report records hashes, decisions and limits. Production source is frozen after the byte-identical complete builds; later edits are documentation or verification tools unless a new reproduced production failure requires rebuilding.
