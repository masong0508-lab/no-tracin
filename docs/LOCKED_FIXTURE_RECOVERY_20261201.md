# Complete the locked fixture recovery — December 1, 2026

Baseline: 2c979d5b8145f221ab165a644d030937da9ef502. The previous verified private capsule contains 65 of the 67 locked inputs. The GBA source checks passed; the previous mGBA job was cancelled and has been requested again. Driving Balance remains the latest verified complete playable release. No new game physics, donor bytes, fixture contents, build flags or release locks are changed here.

Missing exact files:

- `rd_cow_placements.h`: `9badd1be1a293526aaee1a190ee0997c117743ba080c41a79685ba29a6ebcebc`
- `vrd32x_race_fixture.h`: `1be5a00a1bc5faf3ed4db31808b45e57e1906fc7e1ee8664604ef3fc3d9c75bd`

Both are still required. The full owner-private archive `NoTracin_ContactFidelity_Recovery_2026-11-29.zip` is the earlier complete checkpoint; newer complete packages may nest it. The 60.5 MB Deluxe Control capsule does **not** contain these two files. Do not recreate the fixture bytes by guessing values. Do not copy private assets into Git or alter the lock.

## Recover just the missing files

On a local machine with the complete archive and this repository checked out, run:

```sh
python3 tools/recover_locked_inputs.py /path/to/NoTracin_ContactFidelity_Recovery_2026-11-29.zip \\
  --data build/fixture-recovery \\
  --capsule NoTracin_MissingLockedFixtures.zip \\
  --names rd_cow_placements.h vrd32x_race_fixture.h
```

The tool searches all direct ZIP members first, then nested ZIPs (up to five levels, a default cumulative 4 GiB nested-member expansion budget, and a 1 GiB individual nested ZIP limit). It reads scratch streams, not archive-controlled filesystem paths. Each candidate must match the exact name and SHA-256; symlink entries are ignored. Existing conflicting files block recovery rather than being overwritten. The optional capsule is produced only after all requested files match, checked again by SHA-256 and ZIP CRC, and capped at 90 MiB to fit common recovery transfer limits. Its receipt explicitly identifies a selected subset; it is not a complete release.

If the archive is not available in the current runtime, run the command on the machine that has the original file, or upload only the two matching original headers or the resulting small capsule. Do not upload the private capsule to GitHub.

## Restore and validate the full build

Retain the complete recovery archive separately. Recover all locked inputs into the existing Deluxe Control restored workspace, using both the 65-file capsule and the two-file capsule:

```sh
python3 tools/recover_locked_inputs.py --data PrivateBuildData \\
  /path/to/NoTracin_DeluxeControl_Recovery_Capsule_2026-12-01.zip \\
  /path/to/NoTracin_MissingLockedFixtures.zip
bash dev.sh verify
bash dev.sh build all
bash dev.sh test
bash dev.sh smoke integrated
bash dev.sh smoke classic
```

A complete result requires 67 matching inputs and the original donor/auxiliary recovery manifest, not just the two-file receipt. Mode 4 remains a separately selectable brake-priority experiment as documented in DELUXE_CONTROL_EVALUATION_20261201.md. Compare both candidate cartridges and the default with the full private regressions, real emulator controller tests, audio, memory and preservation gates before promoting or replacing a ROM.

The new recovery tests use synthetic tiny archives to cover direct-member preference, nested and corrupt ZIPs, size/depth limits, exact hash matching, selected capsules, no overwrite and symlink rejection. Public CI cannot certify the missing private files. No new private ROM was built in this pass.
