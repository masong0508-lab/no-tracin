NO TRACIN' — RACE REFINEMENT AND PERFORMANCE UPDATE

Open ROM/NoTracin_Refined.gba in mGBA. A gas, B brake/reverse, D-pad steer, START pause/recover, SELECT camera. All five original courses and 15 rivals remain.

Changes: recovered original 68000 course/entity speed-factor table and used it in the port's opponent pace calculation. Added exact single-layer Highland tile height interpolation, conservative rejection of farther track-search candidates, cached speed roots, combined static projection and frustum preparation, short-span raster optimization, and corrected source-course menu text. Matched 3964 host-renderer views unchanged; 928592 exact road-height comparisons passed. Source maps and imported vehicle artwork remain intact.

Highland fix: a full mGBA race on an intermediate candidate missed its third finish gate because cumulative road projection drift exceeded 256 units. At valid physical checkpoints the final code reanchors accumulated progress to the expected route coordinate, still requiring ordered forward gate-plane crossing, road height and width, no teleport, actual local route tolerance 256 and bounded accumulated drift 512. Added a 320-unit drift regression for each course. No clock extension.

Real mGBA: matched 760-video-frame windows average 9.43066 -> 10.16938 FPS (+7.83%). All five completed 1800-frame smoke/steering tests (9000 frames), then all five full three-lap Arcade races (73426 additional driving video frames); no emulator errors. Controller-only feedback driver with read-only telemetry, no RAM writes or warps. Finish positions 16, 16, 16, 11, 16: proof of completion, not race wins or exact original behavior. BIOS skipping enabled.

Host: 30 full Arcade/Soft Body laps, 136020 physics steps, zero recorded crashes or unsupported road positions; 18000 deliberate edge steps passed. Soft Body air states remain. 19 focused host regression tests passed, 2 optional Genesis donor tests skipped. All five gate drift regressions passed.

Remaining limitations: exact original 68000 AI state machine, absolute grid and complete oriented barrier collision not restored. The original opponent pace factors are source-derived but steering, corner limits, avoidance and physics remain port adaptations. Highland retains the previously tested grid. All tested rendered frame rates fall short of 30 FPS. Physical GBA/BIOS boot and full Soft Body emulator races not verified. Static IWRAM usage increased to 30564 bytes, EWRAM end offset 253884; retain stack headroom in future optimizations.

ROM 3854056 bytes, SHA256 8f3f44df40bedd92f877fe9aa2c0e2b204f64be0cf909de77fccfbe818c80b28. Independent byte-identical rebuild, boot complement verified. No original commercial ROM included. Owner-private source-derived assets are not intended for public redistribution.

REBUILD: from Source/ run bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData build/replica
RETEST: LD_LIBRARY_PATH=/path/to/portable python tools/verify_mgba_timing.py --rom build/replica/NoTracin_Original_SH2_Maps.gba --elf build/replica/notracin.elf --dll /path/to/portable/libmgba.so.0.10 --out ../Evidence/retest --stress
FULL RACES: LD_LIBRARY_PATH=/path/to/portable python tools/private_mgba_route_drive.py --rom build/replica/NoTracin_Original_SH2_Maps.gba --elf build/replica/notracin.elf --dll /path/to/portable/libmgba.so.0.10 --data ../PrivateBuildData --out ../Evidence/full-race-retest
