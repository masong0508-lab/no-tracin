NO TRACIN' — RACE ACCURACY AND ASSEMBLY UPDATE

Open ROM/NoTracin_Race_Accuracy.gba in mGBA. A gas, B brake/reverse, D-pad steer, START pause/recover, SELECT camera. All five original courses and 15 opponents retained.

Original Formula race model: 89-face race body from $280000, two 14-face front-wheel models at $281450 and $28155A, 66-face rear axle at $281664, assembled using original child attachment records ($130534). 183 faces, 233 normalized vertices. Motion uses adapted steering and distance-driven wheel angles. Four near opponent paint-row models incorporate original axles; middle and far models preserved. The original rendered model is used for Arcade, not the legacy Soft Body deformation path.

Original grids: all 80 native x/y/z/heading records recovered from the original pointer table at $1382BA, phase bank +0x18 used by $4B64/$CDD2. Bay Bridge and Acropolis use the original horizontal coordinates and yaw for all sixteen cars, with source BSP road-layer validated height. Initial partial laps do not earn best-lap records. Existing SRAM lap records remain available; the changed start positions invalidate old total race times for only those two courses. Big Forest and Sand Park keep source-relative staging; Highland retains the previously stable grid (literal source records regressed Soft Body).

AI: ports the native signed-word linked-neighbor avoidance and braking arithmetic at $A514..A558 and $A5D4..A602, with links from $CD4C and previous source navigation/speed tables. Applied to Arcade with same-level, ahead, and pace safety checks; Soft Body retains prior stable response. This is not an exact execution of the Sega opponent state machine.

Barrier contact: 5,028 steep static source mesh faces indexed into spatial bins, clipped against the original Formula body's 8-point horizontal silhouette and low body interval. Arcade checks entering a new overlap and tries axis slide then bounded bisection. Road-footprint checks remain active. The new polygon barrier check is not enabled for Soft Body because of failed long-race regressions. Moving props, full pitched/deformed body collisions and exact Sega collision response remain outstanding.

VERIFIED: All five three-lap Arcade races completed in mGBA with controller-only feedback and read-only telemetry: 73,463 video frames, zero emulator errors. Five 1,800-frame smoke tests also completed with no emulator errors; intentional unsteered/steering stress can trigger recovery. All 30 host physics laps, 135,066 physics steps, 18,000 steering-stress steps, five source gate race tests, 3,468,936 native arithmetic/link comparisons and 1,451 production barrier narrowphase checks passed. Static-assembly host visual stress: 3,964 views, no list overflow or low-color views. Independent byte-identical rebuild passed. Full Arcade driver finish positions: 16,16,16,14,16.

PERFORMANCE: Mean matched short test FPS 9.2892 vs 11.0810 in Fast Render, a regression of about 16%. New accuracy is the priority of this pass; do not claim that it is a speed upgrade. Physical GBA, non-skipped BIOS execution and full Soft Body emulator races remain unverified.

ROM SHA256: 5300243944210df8992ebaf4f8948d025a26ac4ab4d257b015cd67deb064fe2c (4299868 bytes). Original commercial source cartridge excluded. Private generated assets are intended for the owner only, not public redistribution.

REBUILD: from Source/ run bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData build/replica
HOST REGRESSIONS: bash tools/test_vrd32x_race_accuracy_host.sh ../PrivateBuildData
SMOKE: LD_LIBRARY_PATH=/path/to/portable python tools/verify_mgba_timing.py --rom build/replica/NoTracin_Original_SH2_Maps.gba --elf build/replica/notracin.elf --dll /path/to/portable/libmgba.so.0.10 --out ../Evidence/retest --stress
FULL RACES: LD_LIBRARY_PATH=/path/to/portable python tools/private_mgba_route_drive.py --rom build/replica/NoTracin_Original_SH2_Maps.gba --elf build/replica/notracin.elf --dll /path/to/portable/libmgba.so.0.10 --data ../PrivateBuildData --out ../Evidence/full-race-retest
