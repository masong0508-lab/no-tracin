NO TRACIN' — FAST RENDER UPDATE

Open ROM/NoTracin_Fast_Render.gba in mGBA. A gas, B brake/reverse, D-pad steer, START pause/recover, SELECT camera. All five original courses and 15 opponents retained.

Optimizations: Move shared camera-space vertex and projected-vertex caches to IWRAM in source-scene builds. Reclaim IWRAM by moving legacy city-only/stock course drawing helpers to ROM for source-scene builds (their performance is not measured in this pass; standalone legacy builds keep previous placement). New ARM7TDMI raster edge filler uses halfword clipping and grouped word stores. Replace the 32-bit fallback division implementation with exact alignment/unrolled quotient processing. Precompute static polygon AABBs in ROM to conservatively reject non-intersecting camera obstruction candidates before gathering vertices.

Actual mGBA 760-video-frame matched short tests: mean 10.1694 -> 11.0810 FPS (+8.96%). Five 1800-frame smoke/steering tests, zero errors. All five full three-lap Arcade races completed using controller-only feedback and read-only telemetry, 73346 driving video frames, zero emulator errors; finish places 16, 16, 16, 12, 16. BIOS skipping enabled. This is not a real-device or full-course minimum FPS claim.

All 3964 matched host-rendered views identical, no polygon-list overflow. 3964 camera ray comparisons against independent full-map reference, zero differences. Standalone mGBA ARM test ROM passed 30000 unsigned divisions, 30000 signed divisions, 2048 raster scenarios with guard words and VRAM checks, zero emulator errors. All 30 host physics laps passed (136020 steps), no recorded crashes/road misses, all 18,000 intentional steering-error steps and five gate race tests passed. Independent byte-identical ROM rebuild.

ROM 4211924 bytes SHA256 5aaafd3dcc5f43ca6374f6cd12dbac69f6313db066d4a892b88ccdbf430f8938. Static IWRAM end offset 30116 (0x75a4), stack starts 0x7f00: 2396 bytes spare. Static EWRAM end offset 248484 (0x3caa4): 13660 bytes spare. New bounds tables are in ROM only. Original commercial cartridge excluded. Owner-private source-derived assets are not intended for public redistribution.

Remaining: exact Sega AI state machine, absolute starting grids, complete oriented barrier collision, 30 FPS target, physical hardware/BIOS boot, full Soft Body races in actual emulator. New Formula race body/child wheel data located, but the existing tested vehicle models are retained until integration is verified. Do not label the original race-model assembly complete. Soft Body still has transient airborne states, and results do not demonstrate race wins.

REBUILD: from Source/ run bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData build/replica
RETEST: LD_LIBRARY_PATH=/path/to/portable python tools/verify_mgba_timing.py --rom build/replica/NoTracin_Original_SH2_Maps.gba --elf build/replica/notracin.elf --dll /path/to/portable/libmgba.so.0.10 --out ../Evidence/retest --stress
FULL RACES: LD_LIBRARY_PATH=/path/to/portable python tools/private_mgba_route_drive.py --rom build/replica/NoTracin_Original_SH2_Maps.gba --elf build/replica/notracin.elf --dll /path/to/portable/libmgba.so.0.10 --data ../PrivateBuildData --out ../Evidence/full-race-retest
ARM SELF TEST: bash tools/test_arm_raster_division.sh /path/to/portable/libmgba.so.0.10
CAMERA REFERENCE: python tools/test_vrd32x_camera.py --data ../PrivateBuildData --out ../Evidence/camera-retest


Research checkpoint (not shipped): cartridge 0x156C8 points to player model table offset 0x156D4. First four relocated SH-2 pointers are 0x0603C000, 0x0603D450, 0x0603D55A and 0x0603D664. Corresponding cartridge model offsets are 0x280000, 0x281450, 0x28155A and 0x281664, decoded face counts 89/14/14/66. The associated 0x930534 record reference yields plausible wheel offsets at raw cartridge offset 0x130534; bank translation, component transforms, dynamic wheel motion and final alignment still need verification.
