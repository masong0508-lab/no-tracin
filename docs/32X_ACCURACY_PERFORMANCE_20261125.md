# Accuracy and performance pass

NO TRACIN' — ACCURACY AND PERFORMANCE UPDATE

Open ROM/NoTracin_Accuracy_Verified.gba in mGBA. A gas, B brake/reverse, D-pad steer, START pause/recover, SELECT camera. All five original courses and 15 rivals remain.

Changes: exact same-tile bilinear road-height shortcut for non-Highland courses, cached AI pace/lane calculations, removed duplicate rival terrain queries, conservative frustum reject and specialized polygon depth calculations, four outer points based on the extracted Formula body silhouette instead of tyre-only footprint. Original 32X Formula staging table row pattern used on four courses, anchored to the existing safe start and adapted for local road widths and vehicle scale. Highland retains previous tested grid to prevent bridge checkpoint failures.

Real mGBA tests use virtual controller inputs and read-only telemetry, no guest memory writes or warp cheats. Booted with BIOS skipping enabled. Matched 760-video-frame windows: mean rendered FPS 8.0632 -> 9.43066 (+16.96%). All five courses also completed 1800-frame smoke/steering tests (9000 frames), followed by a full three-lap Arcade race each (74199 additional video frames in drive loops, 15 laps, zero emulator errors). Automated feedback driver finished positions 16,16,16,13,16; this proves completion, not race wins or exact Sega AI. Soft Body tested using host physics harness, not full mGBA races.

Host tests: 30 complete laps across Arcade/Soft Body, 136028 physics steps, no recorded crashes or unsupported road positions; 18000 deliberate edge-steering steps, zero unsupported positions, invalid ground-height or recorded crash steps. Soft Body air states still occur. 3964 matched host renderer views pixel-identical, no display-list overflow. 23 focused host regression tests passed after repairing two legacy fixtures' missing linker stubs; two optional original Genesis donor tests skipped. Initial and retest logs included.

Remaining: exact original 68000 AI/race-phase state machine and absolute starting poses not restored. Original tables have been decoded and validated; some phase positions do not align with current road height or start gate. Four courses use relative source row arrangements, with spacing adjustment; Highland fallback is adapted. Body sampling is not complete oriented polygon/barrier collision. Imported vehicle scale, background scaling and rendering remain GBA adaptations. Frame rates below desired 30 FPS. Physical hardware/BIOS boot not verified.

ROM 3852796 bytes, SHA256 65ce814e477122d5142f324b3ca88ddd33ddec85ec3a24a7272ca53e9dde81f2. Independent byte-identical rebuild confirmed. EWRAM static end offset 253884 bytes of 262144; IWRAM static end offset 28816 of 32768 (before reserved stack region). No original commercial ROM included. Owner-private source-derived assets are not intended for public redistribution.

REBUILD: from Source/ run bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData build/replica
RETEST: LD_LIBRARY_PATH=/path/to/portable python tools/verify_mgba_timing.py --rom build/replica/NoTracin_Original_SH2_Maps.gba --elf build/replica/notracin.elf --dll /path/to/portable/libmgba.so.0.10 --out ../Evidence/retest --stress
FULL RACES: LD_LIBRARY_PATH=/path/to/portable python tools/private_mgba_route_drive.py --rom build/replica/NoTracin_Original_SH2_Maps.gba --elf build/replica/notracin.elf --dll /path/to/portable/libmgba.so.0.10 --data ../PrivateBuildData --out ../Evidence/full-race-retest
