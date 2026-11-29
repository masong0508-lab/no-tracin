from pathlib import Path
from PIL import Image, ImageOps, ImageDraw, ImageFont
import json, hashlib, shutil, zipfile, os, tarfile, io, datetime
ROOT=Path('/mnt/data/no-tracin-work')
DATA=Path('/mnt/data')
RELEASE=DATA/'NoTracin_32X_Owner_Release_2026-11-22'
RELEASE.mkdir(exist_ok=True)
# ROMs: authenticated user ROM-derived *game*, no commercial original cartridge in ZIP.
ROM_DIR=RELEASE/'ROMs';ROM_DIR.mkdir(exist_ok=True)
roms={
  'NoTracin_32X_HighDetail_Recommended.gba':ROOT/'build/vr32x-owned/notracin-vr32x-owned.gba',
  'NoTracin_32X_BSP_Polygon_Experimental.gba':ROOT/'build/vr32x-owned-exact/notracin-vr32x-owned.gba',
}
rom_metadata={}
for name,p in roms.items():
  assert p.exists(),p
  shutil.copy2(p,ROM_DIR/name)
  blob=p.read_bytes()
  assert blob[0xa0:0xac]==b"NO TRACIN'  "
  rom_metadata[name]={'size_bytes':len(blob),'sha256':hashlib.sha256(blob).hexdigest(), 'role':'recommended' if 'Recommended' in name else 'experimental_polygon'}

# Source-backed, user-private polygon evidence generated from owned original.
MAP_DIR=RELEASE/'Source_32X_Geometry_PRIVATE';MAP_DIR.mkdir(exist_ok=True)
for p in sorted((ROOT/'build/vrd32x-bsp').iterdir()):
  if p.suffix in ('.svg','.obj','.json'):shutil.copy2(p,MAP_DIR/p.name)
# Owner-private imported GBA data headers (not public GitHub source).
HEAD=RELEASE/'Private_Generated_Build_Data';HEAD.mkdir(exist_ok=True)
for nickname,source in [('HiDetail_16perTile','vr32x-owned'),('BSP_Polygons_16perTile','vr32x-owned-exact')]:
  dest=HEAD/nickname;dest.mkdir(exist_ok=True)
  for p in sorted((ROOT/'build'/source).iterdir()):
    if p.suffix in ('.h','.json'):shutil.copy2(p,dest/p.name)
# Evidence screenshots and manifest.
SCREEN=RELEASE/'mGBA_Screenshots';SCREEN.mkdir(exist_ok=True)
for nickname,source in [('Recommended','vr32x-owned'),('Polygon_Experimental','vr32x-owned-exact')]:
  d=SCREEN/nickname;d.mkdir(exist_ok=True)
  source_dir=ROOT/'build'/source/'emulator-five'
  for p in source_dir.glob('slot*.png'):shutil.copy2(p,d/p.name)
  shutil.copy2(source_dir/'evidence.json',d/'evidence.json')
# Create a readable comparison contact sheet (original pixels retained in screenshots).
thumbs=[]
for slot in range(5):
  left=Image.open(SCREEN/'Recommended'/f'slot{slot}-preview.png').convert('RGB')
  right=Image.open(SCREEN/'Recommended'/f'slot{slot}-driving.png').convert('RGB')
  thumbs.append((slot,left,right))
W=1000;H=5*224+62
sheet=Image.new('RGB',(W,H),'#f6f5f2')
d=ImageDraw.Draw(sheet)
try:font=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',18);small=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',13)
except:font=ImageFont.load_default();small=font
d.text((24,14),'NO TRACIN  |  Source-derived 32X road modes',fill='#1b1f27',font=font)
d.text((24,38),'Five verified ROM-backed Free Drive environments — course names/race routes not verified',fill='#666',font=small)
for idx,(slot,a,b) in enumerate(thumbs):
  y=66+idx*224
  d.text((24,y+6),f'MODE {slot}',fill='#151e2d',font=font)
  sheet.paste(a.resize((480,320),Image.Resampling.NEAREST).resize((432,192)),(130,y+3))
  sheet.paste(b.resize((480,320),Image.Resampling.NEAREST).resize((432,192)),(574,y+3))
  d.text((135,y+199),'Course preview',fill='#343434',font=small)
  d.text((580,y+199),'Controller-driven screenshot',fill='#343434',font=small)
sheet.save(SCREEN/'Five_32X_Modes_Contact_Sheet.png',optimize=True)
# Keep exact source plus tests and documentation to stop losing track. Excludes .git or compiled proprietary original game.
SRC=RELEASE/'Reproducible_Source'; SRC.mkdir(exist_ok=True)
for f in ('Makefile','gba.ld','README.md'):
  shutil.copy2(ROOT/f,SRC/f)
for folder in ('src','tools','tests','docs'):
  shutil.copytree(ROOT/folder,SRC/folder,dirs_exist_ok=True,ignore=shutil.ignore_patterns('__pycache__','*.pyc'))
# Remove local-only scripting utilities accidentally included under public tools.
for f in list((SRC/'tools').glob('*_local.py')):
  f.unlink()
for f in list((SRC/'tools').glob('private_*.py')):
  # Include an exact emulator automation helper since it is donor-free source.
  pass
# Tests, toolchains, source original commercial ROM itself are NOT in this ZIP.
ident={'verified_original_input_sha256':'cc2917895842ba42ce871a07a327c5467a5b5df8b7999ccc4b7b5bea9d4caf6b',
       'original_cartridge_in_archive':False,
       'development_branch':'improve/source-faithful-course-maps-20261122',
       'stacked_pull_request':'https://github.com/masong0508-lab/no-tracin/pull/3',
       'generation_date':'2026-11-22',
       'game_features':'3 custom No Tracin circuits plus five private 32X source-backed road Free Drives',
       'warning':'32X source BSP road evidence; not authenticated five named original Sega racing courses or SH-2 scene meshes',
       'toolchain':'GNU ARM Embedded GCC 14.2.1 (Debian Trixie);  mGBA portable headless core 0.10.x',
       'source_mode_data_density':'16 samples per 512-unit source BSP tile axis / 16 GBA world-unit pixel',
       'runtime_memories':{'IWRAM_data_bytes':13472,'IWRAM_bss_bytes':13432,'IWRAM_total_bytes':26904,'IWRAM_capacity_bytes':32512,'EWRAM_bytes':228156,'EWRAM_capacity_bytes':262144},
       'roms':rom_metadata}
for key,mode in [('recommended','vr32x-owned'),('polygon_experimental','vr32x-owned-exact')]:
  p=ROOT/'build'/mode/'emulator-five'/'evidence.json'
  ident[key+'_emulator_5_slots']=json.loads(p.read_text())
(RELEASE/'Release_Manifest.json').write_text(json.dumps(ident,indent=2)+'\n')
readme="""NO TRACIN' — OWNER-PRIVATE 32X SOURCE ROAD PACKAGE
Generated 2026-11-22 | Works in a normal GBA emulator using the included .gba ROMs.

START HERE:
 ROMs/NoTracin_32X_HighDetail_Recommended.gba — recommended playable 8-environment GBA.
 ROMs/NoTracin_32X_BSP_Polygon_Experimental.gba — optional more exact source BSP near-road triangles; tested, slightly slower on some views.

HOW TO PLAY:
 Set mGBA/VBA save type Auto or SRAM. Press START, choose FREE RUN,
 press L or R to cycle from CUSTOM COURSES to the 32X source-road set,
 press LEFT/RIGHT to choose SLOT 0..4, press A to drive.
 A accelerate, B brake/reverse; D-pad steering, L handbrake, R nitro.
 Each 32X mode is Free Drive (not timed race). The map outlines are from
 the verified original US 32X collision source, not made-up graphic loops.

VERIFICATION:
 Original user-supplied Virtua Racing Deluxe US .32x SHA256:
 cc2917895842ba42ce871a07a327c5467a5b5df8b7999ccc4b7b5bea9d4caf6b
 The original .32x itself is deliberately NOT copied into this package.
 Both included GBA builds use GNU ARM GCC 14.2.1, not an unverified Clang
 replacement, and all five source map modes passed real local mGBA
 controller-only gameplay smoke tests with correct track IDs and no mGBA
 fatal/error events. FPS, ROM sizes and SHA256s are in Release_Manifest.json.
 Source geometry SVG + 3D OBJ files are in Source_32X_Geometry_PRIVATE.
 The priority-resolved source OBJ is collision reconstruction, not Sega's
 original SH-2 graphical scene meshes. Generated ROM headers are included
 privately in Private_Generated_Build_Data for deterministic local rebuilds.

IMPORTANT LIMITS — DO NOT CALL THE 32X FIVE ORIGINAL RACES FINISHED:
 The imported 32X modes are source collision surfaces / playable Free Drives.
 Original Sega Deluxe track names, scenery polygon meshes, actual start/finish,
 pit/branch race graph, full lap racing and original visual height scale are
 NOT verified. The current gameplay maps use source-based height sampling
 and staging routes only for spawn/preview. No false lap records are awarded.
 Source-verified original Genesis Big Forest/Bay Bridge/Acropolis are a SEPARATE
 optional build requiring your earlier Genesis donor, which was not provided
 in this specific session. Nothing was erased; the existing 11-course source
 and PR remain preserved on GitHub.

REBUILD FROM THIS PACKAGE:
 Install GCC ARM EABI and Python packages (numpy scipy scikit-image networkx).
 cd Reproducible_Source
 make vr32x-owned VR32X_ROM='/path/to/your/Virtua Racing Deluxe (USA).32x' VR32_DETAIL=16
 For experimental BSP polygon overlay additionally set VR32_EXACT=1,
 and use a separate build directory to avoid source asset cross-contamination.

NO MORE LOST MILESTONES:
 See Reproducible_Source/docs/ and the existing draft PR #3 at
 https://github.com/masong0508-lab/no-tracin/pull/3
 Release_Manifest.json contains SHA256 and per-slot emulator results.
 Pending authentic-original milestones are listed in the file
 Reproducible_Source/docs/32X_EXACT_BSP_COLLISION_POLYGON_RECONSTRUCTION_20261122.md.
"""
(RELEASE/'READ_ME_FIRST.txt').write_text(readme)
ZIP=DATA/'NoTracin_32X_Source_Roads_GBA_and_Private_Maps_2026-11-22.zip'
with zipfile.ZipFile(ZIP,'w',compression=zipfile.ZIP_DEFLATED,compresslevel=6) as z:
  for f in sorted(RELEASE.rglob('*')):
    if f.is_file():z.write(f,f.relative_to(RELEASE))
print('RELEASE ZIP',ZIP,'bytes',ZIP.stat().st_size)
print('ROMs',rom_metadata)
print('evidence files',len(list(RELEASE.rglob('*'))))
print('Release exists:',ZIP.exists())
