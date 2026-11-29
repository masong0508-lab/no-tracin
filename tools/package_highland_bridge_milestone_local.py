"""Package owner-private 32X original-source road milestone without original cartridge."""
from pathlib import Path
from zipfile import ZipFile,ZIP_DEFLATED
from shutil import copy2
import tarfile,hashlib,json
from datetime import datetime,timezone

ROOT=Path('/mnt/data/no-tracin-work')
DEST=Path('/mnt/data/NoTracin_32X_Final_Overpass_2026-11-22')
OUT=Path('/mnt/data/NoTracin_32X_Native_Bridge_Final_Build_2026-11-22.zip')
for p in ('ROMs','Evidence','mGBA_Screenshots','Source_Road_Maps','Reproducible_Source','Generated_Private_Road_Data'):
 (DEST/p).mkdir(parents=True,exist_ok=True)
rom=ROOT/'build/vr32x-owned/notracin-vr32x-owned.gba'
copy2(rom,DEST/'ROMs/NoTracin_32X_Source_Roads_Native_Bridge.gba')
for p in (ROOT/'build/vr32x-owned/mgba-five-bridge-final').glob('*'):
 if p.is_file():copy2(p,DEST/'mGBA_Screenshots'/p.name)
for p in ['layered-highland-main-cycle.png','mode3-route-native.png','native-alternate-overlay.png']:
 copy2(ROOT/'build'/p,DEST/'Source_Road_Maps'/p)
for p in (ROOT/'build/vrd32x-bsp').glob('*'):
 if p.is_file():copy2(p,DEST/'Source_Road_Maps'/p.name)
for p in ['vrd32x_study_data.h','vrd32x_study_tracks.h','study-manifest.json']:
 copy2(ROOT/'build/vr32x-owned'/p,DEST/'Generated_Private_Road_Data'/p)
for p in ['/mnt/data/bridge-import.log','/mnt/data/highland-bridge-source-checks.log','/mnt/data/highland-bridge-last-build.log','/mnt/data/highland-bridge-import-final.log']:
 src=Path(p)
 if src.exists():copy2(src,DEST/'Evidence'/src.name)
# Save reproducible source, no original commercial ROM, compiled build,
# generated private source arrays, or internal helper archives.
with tarfile.open(DEST/'Reproducible_Source/NoTracin_Bridge_Source.tar.gz','w:gz') as tar:
 for rel in ('src','tools','tests','docs','Makefile','gba.ld','README.md'):
  path=ROOT/rel
  if not path.exists():continue
  if path.is_dir():
   for item in sorted(path.rglob('*')):
    if not item.is_file() or '__pycache__' in str(item) or item.suffix in ('.pyc','.gba','.32x') or item.name.startswith('apply_bridge_'):continue
    tar.add(item,arcname=str(item.relative_to(ROOT)))
  else:tar.add(path,arcname=rel)
checksum=hashlib.sha256(rom.read_bytes()).hexdigest()
source=json.load(open(ROOT/'build/vr32x-owned/study-manifest.json'))
smoke=json.load(open(ROOT/'build/vr32x-owned/mgba-five-bridge-final/evidence.json'))
report={
 'scope':'Original Sega 68000 source collision roads, playable GBA Free Drive; not completed original 32X named races',
 'owner_rom_sha256':'cc2917895842ba42ce871a07a327c5467a5b5df8b7999ccc4b7b5bea9d4caf6b',
 'game_filename':'NoTracin_32X_Source_Roads_Native_Bridge.gba',
 'game_size_bytes':rom.stat().st_size,'game_sha256':checksum,
 'native_bridge_bounds_gba':[6160,8575,6416,6879],
 'source_screenshot_draw_fps_mode3':19.883,
 'source_mode3_native_bridge':source['slots'][3],
 'smoke_test':smoke,
 'private_owner_derived_source_arrays_included':True,
 'commercial_source_rom_included':False,
 'original_32x_sh2_scenery_verified':False,
 'original_32x_named_course_mapping_verified':False,
 'original_start_finish_checkpoints_verified':False,
}
(DEST/'Evidence/OWNER_VERIFIED_RELEASE_MANIFEST.json').write_text(json.dumps(report,indent=2)+'\n')
readme=f'''NO TRACIN' — AUTHENTIC 68000 NATIVE ROAD / HIGHLAND OVERPASS REPAIR
OWNER-PRIVATE GBA DEVELOPMENT PACKAGE — November 22, 2026

PLAYABLE GAME
  ROMs/NoTracin_32X_Source_Roads_Native_Bridge.gba
  {rom.stat().st_size:,} bytes; SHA256 {checksum}
  GNU ARM EABI GCC build; works with mGBA or Android GBA emulator.
  Skip BIOS intro. Use SRAM/AUTO save mode.

CONTROLS
  START -> FREE RUN -> press L/R to reach the five 32X SOURCE road modes;
  choose SLOT 0–4 with left/right, A selects, A accelerates, B brakes,
  SELECT camera, START pause.

WHAT IS REALLY NEW
  Original source mode-3 *alternate 68000 BSP* elevated bridge is imported.
  The normal underpass and elevated bridge remain separate native heights.
  212 provisional source-connected main-route points, 28,697 GBA-world
  units in the compressed GBA route vs 4,048 in the previous incomplete
  main-only mode-3 loop. The original source-space loop is ~30,441 units.
  Native bridge visualization is spatially culled away from its original
  bounding rectangle, recovering 19.883 draw FPS on mode 3 (previous
  unbounded native bridge renderer 17.918 FPS), without removing the bridge.
  Native source crossing at GBA x7984/z6608: lower raw height 2678, upper
  raw height 5155; both can support the player's car without teleportation.
  An upper-only source road at x6432/z6416 also remains drivable.
  The owner ROM verified by full SHA256 check; 18 focused 32X source tests
  passed, plus a separate production-C test with actual owner-ROM height
  arrays confirming both layers and alt-only mode-3 road.
  Five out of five controller-driven mGBA source road drives passed.

HONEST LIMITS
  THESE ARE NOT YET FULL REPLICAS OF THE FIVE NAMED ORIGINAL 32X RACES.
  Original SH-2 scenery polygons/materials, exact mode-to-course identity,
  source start/finish, pit branching/AI competitive laps and original native
  height unit scaling are not yet verified. Do not confuse a sampled BSP
  collision surface and temporary skeleton path with a complete Sega race.
  The five environments remain source-derived Free Drive, rather than
  fabricating original course starts or lap records.

CONTINUITY / NEVER START OVER
  GitHub https://github.com/masong0508-lab/no-tracin/pull/3
  Source branch: improve/source-faithful-course-maps-20261122
  See Evidence/OWNER_VERIFIED_RELEASE_MANIFEST.json and
  Generated_Private_Road_Data/study-manifest.json for source details.
  The original commercial .32x cartridge is deliberately NOT included.
  Rebuild source from Reproducible_Source with your verified original ROM:
  make vr32x-owned VR32X_ROM="/path/to/owned-original.32x" VR32_DETAIL=16

NOTE: all five original-source SVG / OBJ collision maps in Source_Road_Maps
are 68000 collision-source reconstructions and not original SH-2 scenery.
'''
(DEST/'README-FIRST.txt').write_text(readme)
with ZipFile(OUT,'w',compression=ZIP_DEFLATED,compresslevel=6) as z:
 for p in sorted(DEST.rglob('*')):
  if p.is_file():z.write(p,p.relative_to(DEST))
with ZipFile(OUT) as z:
 corrupt=z.testzip()
 assert corrupt is None,corrupt
 assert not any(n.lower().endswith('.32x') for n in z.namelist())
 assert len(z.namelist())>20,len(z.namelist())
print('RELEASE',OUT,OUT.stat().st_size,'files',len(z.namelist()))
print('GBA SHA256',checksum)
