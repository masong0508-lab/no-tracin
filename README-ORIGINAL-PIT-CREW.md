# No Tracin — Original Pit Crew Edition

ROM: 11,146,624 bytes; SHA256 `bf48fb75a39092fca62195bd970b2ae35c23f449b43eaf80d21abc74dad430ec`. Built twice from the Pit Start & Wide View source with identical output. Original supplied USA 32X cartridge hash checked by extractor. Previous 47 protected asset files, all 142 linked asset/state sizes, and 44 prior feature symbols remain protected; new crew header and renderer added.

## What is original

- 128 unique pit animation meshes, 7,704 source vertices, 3,467 source polygons. Four original lists, 29 stored rows each (up to four models per actor), copied without reordering. The original phase calculation `(counter * 0x3BBB) >> 16` capped to 27 and the 120-step counter are retained; every reachable phase 0–27 appears. Row 28 is stored in the ROM and data archive, but is not selected by the recovered code.
- Original four crew placement offsets for each of three car classes; original local vertex scale 1/128 GBA world unit before rasterization. Face headers, color indices and palette words are extracted. GBA renderer uses its existing fixed-point projection, not the original SH-2 renderer. Twenty-one crew colors use palette slots not assigned to the imported background, custom paint, HUD or car shadow; restored at the end of the intro.
- Original base positions from 68K table at $003C2A are used on Big Forest, Acropolis and Highland after checking actual drivable source surface at nine footprint probes. Bay Bridge and Sand Park have no supported surface at their corresponding table entries, so the previous validated source-side-lane staging positions remain in use with the original relative crew offsets. No fabricated claim of source position on those two maps.
- All 1,096 unique course-grid meshes cover five contiguous cartridge banks ending in padding. The full catalogue identifies 1,409 distinct meshes including those grids, six contiguous vehicle/effect/roadside/pit banks, gate variants, and the pit crew. 75,425 source vertices, 39,832 source polygon records. Full encoded bytes and decoded records are included for independent comparison. The other 2D graphics or unidentified ROM regions and every other dynamic animation behavior are not asserted to be decoded.
- Crew routine references: original $003C2A, $003C4E, $003C7E, $003CCE, $00A034, $00AB88. Format references: the public `matiaszanolli/sega-vr-disasm` 68K disassembly and `PokaMilkTea/VirtuaRacingDeluxeEnhanced` `src/hle.c` at `99b5ff98473d958b4e6d3d987bce0ec16c57a869`; extracted bytes verified against owner cartridge rather than copied from these references.

## Play

In the 32X course-selection screen SELECT toggles PIT/GRID and UP/DOWN selects Formula, Stock or Prototype. The PIT introduction now shows source crew. Race mode subsequently starts at the same existing grid; Free Run starts at the selected safe pit pose. A/B/START can skip the intro. GRID is unchanged. Previous wide-distance presets remain unchanged.

## Limits

The original full pit camera trajectory and car drive-out choreography are not yet recovered. The GBA camera orbit is adapted, and 30 source steps/second is a GBA timing policy, not a verified original 32X frame cadence. Exactness applies to the recovered source models, table records, frame ordering, palette indices and counter arithmetic; it is not a claim of pixel-identical native rendering or complete animation extraction of the entire cartridge. No mGBA or hardware cycle-accurate test in this release. Do not distribute the original donor or generated source assets publicly.

## Build and test privately

Use the same donor header bundle in `PrivateBuildData` and build script. To reproduce the extraction:

```
python tools/extract_vrd32x_pit_crew.py --rom /path/to/your-original.32x --output ../Extraction --data ../PrivateBuildData
bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/nt-pit-build
```

The exact original record archive is in `Extraction`. Raw `.bin` entries are indexed with original offsets, lengths and SHA-256. Full compiled GBA asset protection, stack bounds and reproducibility tests passed. Evidence includes the source-level full test suite, both exact donor checks, and actual ARM/Thumb controller-driven functional tests for all five 32X tracks and three vehicle classes, five Free Run pit starts, and eleven normal race-grid starts. The functional probe is not a cycle-accurate GBA emulator; frame captures are raw BG framebuffers without sprite-HUD compositing. No FPS claim.
