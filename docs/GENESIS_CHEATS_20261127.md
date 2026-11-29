# No Tracin' — Genesis Cheats & Donor Validation (November 27, 2026 US Central)

Owner-private continuation of Stunt Precision. The newly supplied original Genesis/SVP Virtua Racing USA cartridge is verified at 2,097,152 bytes, SHA-256 `291e74f9b4d5a2c0f2b7cbf6f2e0fbf72c16cb6d83b1f58dda78209f9a64c486`. No original cartridge was modified or published. The original-code catalogue is audited read-only; the GBA implements bounded native gameplay equivalents, not Genesis instruction patches.

## Updated ROMs
- NoTracin_Genesis_Cheats_Integrated.gba: 12,831,932 bytes; SHA-256 `6f093018dc2ee40fa39703a1cf412e9e65eab1422bb319023dfc05766a932cab`.
- NoTracin_Genesis_Cheats_Classic.gba: 11,166,800 bytes; SHA-256 `907a3968791a7f3d4691c5811eaec3364bab7038a6f3ab94384e481e0e4138dc`. The Classic build excludes Airborne.

## Unlock and use
1. At MODE SELECT, press SELECT to open the VR cheat screen.
2. Enter UP UP DOWN DOWN LEFT RIGHT LEFT RIGHT B A with separate button presses. START or SELECT exits the lock screen.
3. Choose a category and press A, then choose the desired code with A. Original Game Genie strings are displayed in the submenu. B returns; CLEAR ALL disables the nine categories.
4. Start a Virtua Racing Arcade race. Cheats are latched for that race only and are marked CHEAT RUN. They do not award saved race/lap records. Unlock and selections are session-only (reset on power off). Existing homebrew stunt cheats are unchanged.

27 of 29 supplied USA codes have playable equivalents: six starting-time choices, seven checkpoint bonuses, six drive-response choices, five lap counts, two clock-freeze codes, one first-place finish code. Start and checkpoint codes apply to the beginner/medium/expert course equivalents, with general race codes available on the additional 32X courses. The two clock-freeze codes share one behavior; checkpoints do not increase a frozen clock. The original divisor 225 becomes 200/176/152/128/96/32 for the six response choices; the GBA power/acceleration/brake values use these ratios with existing safe limits (192000/48/93). MAX SAFE is not literal instantaneous acceleration. The six-lap mode uses the existing lap counter. Reverse-track code C5NA-EA4E is audited but not implemented: original ordered gates, road layout and AI require explicit reverse-direction validation. USA ROM-check bypass RYBA-E61G is not implemented in GBA. The single Japanese code RYBA-E61L is a regional lockout bypass, not a GBA gameplay cheat, and was not applied to the US donor.

## Validation
- 204 distinct host tests passed across a full donor-backed run and the targeted post-fix rerun; zero skips. The initial baseline suite exposed a missing host rasterizer symbol (`hspan`) when the exact Acropolis donor test became available; fixed that host fixture and reran it. The final full 204-test run passed 203 and had one host linkage error: the all-map options test inherited the new feature flag but did not link `vr_cheats.c`. Corrected its module list; targeted rerun passed, including 144 settings combinations and checksummed SRAM round-trip. No game executable changes were necessary for this last fixture correction. Logs preserve both failures and their successful retests; no claim of a single clean 204-test invocation after the last test-only fix.
- All 14 previously skipped Genesis/SVP donor checks now execute and pass. Four new cheat-focused tests pass (catalogue, scope, actual native response words, production race clock/laps/checkpoints/finish/record isolation), including signed-overflow/shift sanitizers.
- 29 supplied USA Game Genie codes decoded to verified original aligned 68000 cartridge words, recorded in Evidence/genesis-cheat-audit.json. No native patches applied.
- Final integrated linked ARM functional tests: 11/11 legacy maps, 6/6 Airborne banks with flight/landing/recovery/replay and legacy reentry, 4/4 cheat and scope cases (custom and source 32X arcade, Race Drivin' and Free Run isolation). Actual controller entry of Konami unlock and selection. 49 exact core inputs and 6 optional inputs retained; 142 protected linked asset/state sizes and 49 required symbols checked. Both ROMs build; independent integrated rebuild byte-identical. Functional probes are not cycle-accurate hardware FPS measurement.
- The prior Stunt Precision geometry, replay, raster optimizations and stunt motion are retained. This pass primarily validates the new donor and adds cheats; it does not claim a new geometry revision or measurable FPS gain. Stock unassisted Race Drivin' loop completion was not demonstrated in the preceding 18-attempt fixture; use the selectable loop aid for practice. Authentic Airborne flight equations, scenery/competitive race rules, original replay implementation and exhaustive hardware playthrough remain open.

## Rebuild and audit
From Source/:
```sh
bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/genesis-classic
AIRBORNE_PREVIEW=1 bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/genesis-integrated
RD_DATA=../PrivateBuildData RD_ROM=/path/to/race-drivin.md RACE_DRIVIN_ROM=/path/to/race-drivin.md VR32X_ROM=/path/to/deluxe.32x VR_ROM=/path/to/virtua-racing-genesis.md python -m unittest discover -s tests -v
python tools/audit_vr_genie.py /path/to/virtua-racing-genesis.md /path/to/virtua-racing-usa.cht.txt --out /tmp/genesis-code-audit.json
python tools/run_genesis_cheat_smoke.py --rom /tmp/genesis-integrated/NoTracin_Original_SH2_Maps.gba --elf /tmp/genesis-integrated/notracin.elf --output /tmp/cheat-smoke
```
Keep donor ROMs and private build data in your private owner archive, not a public repository. See Evidence/ for reproducible logs.
