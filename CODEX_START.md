# Continue No Tracin from current main

The canonical source is https://github.com/masong0508-lab/no-tracin on `main`. The user explicitly requires verified direct updates to main and no new pull requests. Read `AGENTS.md`, `docs/CONTACT_FIDELITY_20261129.md`, `docs/PERFORMANCE_REFINEMENT_20261129.md`, `docs/ACCURACY_REFINEMENT_20261128.md` and the earlier `docs/MAIN_CONTINUATION_20261128.md` first. Keep the original recovery archives separately.

## Deluxe Brake playable build — December 1, 2026

Read `docs/DELUXE_BRAKE_REBUILD_20261201.md` and the split-package README first. The new parts contain all 67 build inputs. The two previously missing headers were reconstructed from verified earlier source and source-plane data, with the previous lock retained. Both default cartridges reproduced their earlier SHA-256 exactly. The tested full brake-priority cartridges use mode 4, not the default mode 0. Keep the complete historical archives separately; full historical verification and remaining release recertification are not implied by the split receipt.

## Deluxe control evaluation — December 1, 2026

Read `docs/DELUXE_CONTROL_EVALUATION_20261201.md`. The newest private handoff includes a size-bounded capsule of 65 verified locked inputs, source and actual map host evidence. It is not the complete historical recovery archive; restore the two missing exact fixture headers from the original checkpoint, and keep all donor and history files. `tools/recover_locked_inputs.py` matches the immutable lock across owner-supplied ZIP files. `tools/compare_deluxe_handling.py` runs the matched actual-map comparison without requiring unrelated audio/flight inputs. Mode 4 tests grounded Deluxe brake priority independently; normal builds remain mode 0.

## Balanced Settle experiment — December 1, 2026

Read `docs/LOCKED_FIXTURE_RECOVERY_20261201.md` first if the 65-file capsule is your available workspace. The new nested recovery tool can export just the two exact missing fixtures as a small transport ZIP. This does not replace the complete owner-private recovery archive or the release gate.

Read `docs/MIRROR_FRAME_EXPERIMENT_20261201.md` for the newest mode-3 candidate and the prior measured three-mode results. All four modes remain separate; use fresh build directories and keep the current release default.

Read `docs/SETTLE_FRAME_CONSERVATION_20261201.md` for the measured prior synthetic driving matrix and the separately selectable mode-2 candidate. Preserve mode 0 as the default. Compare all three variants before changing a release.

Read `docs/SETTLE_BOUNDED_ARITHMETIC_20261201.md` for the latest candidate arithmetic and synthetic chassis matrix. The wide reference and the prior diagnostic remain part of the test suite. Do not equate synthetic endpoint results with private map measurements.

Read `docs/BALANCED_SETTLE_EXPERIMENT_20261201.md`. The default builds still use the Driving Balance solver. The candidate is enabled only by an explicit experimental build command and must use a fresh, separately named output directory. Do not substitute it for the latest playable ROMs or relax private validation gates.

## Driving Balance continuation — November 30, 2026

Read `docs/DRIVING_BALANCE_20261130.md`. The latest complete private handoff is `NoTracin_DrivingBalance_Recovery_2026-11-30.zip`; it contains the preceding Native Projection recovery intact, the current source snapshot, both cartridges and matching linked files, evidence and a restore helper. Run the helper with a new destination, then read AGENTS.md and verify the inputs. Current source history belongs to GitHub main; use its exact recorded commit. Keep the previous archives. The ordinary automatic gearbox's shift/RPM corrections and adapted Deluxe steering response are separate from the untouched native donor arithmetic. The current standard custom-course ROM should be built from source or downloaded from exact-head CI; the historical root binary is not the full game.

## Native Projection continuation — November 30, 2026

Read `docs/NATIVE_PROJECTION_20261130.md` before editing. The latest private recovery archive is `NoTracin_NativeProjection_Recovery_2026-11-30.zip`. Its README and restore helper recover the new build-source snapshot and the private inputs from the intact nested Contact Fidelity archive. The exact current GitHub commit and tree are recorded in its verification record. Previous releases remain preserved. The new builds use Swift LLVM 17.0.0; the previous Contact Fidelity cartridges used 17.0.6, so do not expect cross-compiler byte identity. Generate the private native offset table only from the locked original skin and model inputs.

## Complete private game (preceding Contact Fidelity checkpoint)


Extract the latest `NoTracin_ContactFidelity_Recovery_2026-11-29.zip` and run its `restore_game.sh` script. It creates a new checkout at the exact source commit and tree recorded in the package and adds the matching private inputs without modifying an existing checkout. Open the resulting `NoTracin-Work` folder. Alternatively, clone current main and add the matching private folders from the checkpoint's `NoTracin-Main` directory. Current source and its history are preserved in GitHub; the recovery package carries the private inputs, ROMs, evidence and source identity. Integrated contains 11 driving courses and six Airborne environments. Classic retains all 11 driving courses without Airborne. The optional Genesis/SVP bank remains in source but is not enabled in these two builds. The preceding Performance and Accuracy cartridges and earlier releases remain preserved.

Use Bash, a host C compiler, GNU binutils (`nm`), Clang/LLD/LLVM objcopy 17 and Python 3.11 or newer. Verified complete builds use LLVM 17.0.6. Install dependencies in a virtual environment:

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install -r requirements-codex.txt
bash dev.sh verify
bash dev.sh build all
bash dev.sh test
bash dev.sh smoke integrated
bash dev.sh smoke classic
```

Outputs are `build/integrated/NoTracin_Original_SH2_Maps.gba` and `build/classic/NoTracin_Original_SH2_Maps.gba`. Preserve the original reference ROMs in `ROMs/`. Complete builds verify private hashes, 142 linked sizes, 50 feature symbols, the ROM limit and memory reservations.

For actual audio checks, install mGBA 0.10.5 headers and library. If outside system locations, set `MGBA_INCLUDE_DIR`, `MGBA_LIBRARY_DIR` and the runtime library path. Choose a fresh output directory:

```sh
python3 tools/run_mgba_private_checks.py \
  --rom build/integrated/NoTracin_Original_SH2_Maps.gba \
  --elf build/integrated/notracin.elf \
  --rd-manifest PrivateBuildData/racedrivin_manifest.json \
  --out Evidence/new-integrated-audio
```

Repeat for Classic. The tool records stereo PCM, controller traces and hashes. Native idle comparisons use predetermined simulation ticks and a fresh-session timing preflight. The cow comparison uses a shared driven prefix and actual pause/options controls before the two sound treatments. Preserve its exact state, geometry, waveform and silence checks. Full course playthroughs and physical hardware measurements remain separate tasks.

## Public checkout and GitHub

The public repository includes implementation, tools, tests and historical documentation. It excludes original cartridges, extracted assets, music and complete private ROMs. With GNU ARM GCC/binutils and the Python dependencies installed, run `make test` and `make -j2` for the standard custom-course cartridge. Private tests explicitly skip absent inputs. A standard build does not establish that the complete game was built.

The tracked root `notracin.gba` is only the standard cartridge. Fetch current main before editing, preserve later commits, validate changes and push without force. Confirm the remote SHA and exact-head Actions results. Do not create another repository or pull request. CI uses `git archive HEAD` to exclude private directories and untracked generated inputs.

## Preservation and checkpoints

The lock contains 57 core, seven Airborne and three music entries: all 64 original inputs are unchanged and three extracted fixtures were added. All 641 original project files were recovered, including Stunt Garage and Map Fidelity. The private checkpoint includes their inventory and preservation audit.

`Recovery/RECOVERED_RELEASE.md` and its manifests document the earlier release. `bash dev.sh snapshot` applies only to an untouched original archive; edited current source is expected to differ. Use `bash dev.sh verify` for current input preservation.

Keep `Historical`, `Extraction`, `Audio`, `Previews`, `Evidence`, `Recovery/MasterAssets` and the separate master recovery ZIP. Save a private checkpoint before long validation, then refresh it with the delivered source commit, ROM hashes, commands, evidence and limitations. Keep current GitHub-backed source in GitHub; record its exact commit and tree in private checkpoints. The Contact Fidelity continuation verified all 5,612 prior recovery payloads, restored 5,610 private files, and reproduced the preceding Integrated cartridge and ELF byte-for-byte in an isolated LLVM build. Current and older evidence, original failures, rejected experiments and matching ELFs remain under the dated private Evidence and Recovery directories.
