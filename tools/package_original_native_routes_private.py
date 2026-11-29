#!/usr/bin/env python3
"""Create a private source + game release WITHOUT distributing the source 32X cartridge."""
from pathlib import Path
import hashlib, json, shutil, zipfile

ROOT=Path('/mnt/data/no-tracin-work')
RELEASE=Path('/mnt/data/NoTracin_32X_Original_Source_Routes_2026-11-22')
ZIP=Path('/mnt/data/NoTracin_32X_Original_Source_Routes_2026-11-22.zip')
ROM=ROOT/'build/vr32x-native-route/notracin-vr32x-owned.gba'
SOURCE_ROM=Path('/mnt/data/Virtua Racing Deluxe (USA).32x')
assert len(SOURCE_ROM.read_bytes())==3145728
assert hashlib.sha256(SOURCE_ROM.read_bytes()).hexdigest()=='cc2917895842ba42ce871a07a327c5467a5b5df8b7999ccc4b7b5bea9d4caf6b'
if RELEASE.exists():shutil.rmtree(RELEASE)
(RELEASE/'ROM').mkdir(parents=True)
(RELEASE/'Private_Owner_Rebuild_Inputs').mkdir(parents=True)
(RELEASE/'Emulator_Evidence').mkdir(parents=True)
(RELEASE/'Source').mkdir(parents=True)
game_name='NoTracin_32X_Five_Original_Source_Roads.gba'
shutil.copy2(ROM,RELEASE/'ROM'/game_name)
for p in ['vrd32x_study_tracks.h','vrd32x_study_data.h','study-manifest.json']:
    shutil.copy2(ROOT/'build/vr32x-native-route'/p,RELEASE/'Private_Owner_Rebuild_Inputs'/p)
for p in sorted((ROOT/'build/vr32x-native-route/mgba-five').glob('*')):
    if p.is_file() and p.suffix in ('.json','.png'):
        shutil.copy2(p,RELEASE/'Emulator_Evidence'/p.name)
# Public source only; no original ROM or donor-generated data in this tree.
for folder in ('src','tools','tests','docs'):
    target=RELEASE/'Source'/folder;target.mkdir(parents=True)
    for p in (ROOT/folder).iterdir():
        if p.is_file() and p.suffix in ('.c','.h','.s','.py','.md','.txt'):
            shutil.copy2(p,target/p.name)
for p in ('Makefile','gba.ld','README.md'):
    shutil.copy2(ROOT/p,RELEASE/'Source'/p)
man=json.loads((ROOT/'build/vr32x-native-route/study-manifest.json').read_text())
evidence=json.loads((ROOT/'build/vr32x-native-route/mgba-five/evidence.json').read_text())
romsha=hashlib.sha256(ROM.read_bytes()).hexdigest()
summary={
 'release_type':'PRIVATE_OWNER_VERIFIED_32X_ORDERED_SOURCE_ROAD_FREE_DRIVES',
 'source_cartridge_sha256':'cc2917895842ba42ce871a07a327c5467a5b5df8b7999ccc4b7b5bea9d4caf6b',
 'source_cartridge_included':False,
 'gba_bytes':ROM.stat().st_size,
 'gba_sha256':romsha,
 'original_source_identity_verified':man['named_course_ids_verified'],
 'original_ordered_main_road_geometry_verified':man['authentic_ordered_main_road_geometry_verified'],
 'original_sh2_scenery_meshes_recovered':False,
 'original_start_finish_and_official_laps_verified':False,
 'source_name_and_road_counts':[{ 'course':s['original_course_name'],
                                 'source_ordered_points':s['route_points'],
                                 'gba_route_length':s['staging_route_length']}
                                for s in man['slots']],
 'owner_68000_source_loop_quarter_sample_checks':sum(s['original_68000_ordered_main_road']['original_source_chord_quarter_samples_verified'] for s in man['slots']),
 'mGBA_results':evidence,
 'github_pull_request':'https://github.com/masong0508-lab/no-tracin/pull/3',
 'milestone_source_commit':'a476b1622df5f7d9d5b3622582703bc7d3efa040',
 'ci_final_fix_commit':'81f0eeb644eabc4e85d4da8e88785318e66fcd3a',
}
(RELEASE/'VERIFIED_RELEASE_REPORT.json').write_text(json.dumps(summary,indent=2)+'\n')
(RELEASE/'README-FIRST.txt').write_text('''NO TRACIN - FIVE ORIGINAL 32X ROAD-COORDINATE COURSES\n\nRECOMMENDED ROM: ROM/NoTracin_32X_Five_Original_Source_Roads.gba\n\nPLAY: START -> FREE RUN -> press L/R to choose 32X original roads.\nChoose Big Forest, Bay Bridge, Acropolis, Highland or Sand Park, then press A.\n\nNEW IN THIS RELEASE: verified original 68000 course names, full ordered\nsource road coordinate loops, correct multi-height Highland bridge and\nunderpass, moving course-select map location dot, denser road collision,\ncontinued custom racing and save compatibility.\n\nOriginal full route node counts: Big Forest 163, Bay Bridge 199,\nAcropolis 235, Highland 203, Sand Park 191.\nThese routes match the owner's authentic, SHA256-verified U.S. 32X cartridge.\n\nSOURCE contains editable source/tests/docs from the GitHub development PR.\nPrivate_Owner_Rebuild_Inputs contains original-ROM-derived header files for\nfuture owner-only rebuilds. THESE GENERATED ASSETS ARE PRIVATE; DO NOT\nCOMMIT THEM TO PUBLIC GITHUB. The commercial 32X ROM IS NOT INCLUDED.\nEmulator_Evidence contains controller-driven captures and FPS reports.\n\nREMAINING: Original source SH-2 scenery/mesh assets, official start/finish,\ncheckpoint, AI, pit routing, and full-length gameplay parity are not finished.\nThese are authentic original ROAD GEOMETRY Free Drives, not official Sega\nrace emulations. Keep the branch's no-reset milestone documents for future.\n''')
if ZIP.exists():ZIP.unlink()
with zipfile.ZipFile(ZIP,'w',compression=zipfile.ZIP_DEFLATED,compresslevel=8) as z:
    for p in sorted(RELEASE.rglob('*')):
        if p.is_file():z.write(p,p.relative_to(RELEASE.parent))
with zipfile.ZipFile(ZIP) as z:
    err=z.testzip()
    assert err is None,err
    assert not any(x.endswith('.32x') for x in z.namelist()),'original cartridge accidentally packaged'
print('ROM',ROM.stat().st_size,romsha)
print('ZIP',ZIP,ZIP.stat().st_size)
print('Files',len([p for p in RELEASE.rglob('*') if p.is_file()]))
