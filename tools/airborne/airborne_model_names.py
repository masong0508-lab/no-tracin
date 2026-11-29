#!/usr/bin/env python3
"""Recover original name rows and compare corresponding object-ROM metadata.

Name pointers follow a 28-byte stride in main CPU ROM. Both model pointer
variants remain distinct. Some metadata differs between main/object ROM;
retain both rather than changing or silently reconciling them.
"""
from __future__ import annotations
import argparse,json,pathlib,re,struct
from airborne_extract import load,regions,object_meshes,require,OBJECT_COUNTS
NAME_TABLE={'2.0':0x72dea,'2.7':0x7130a}
NAME_PATTERN=re.compile(rb'[A-Z0-9_?\- ]{1,16}')

def extract_names(program,directory,rev):
    start=NAME_TABLE[rev]; n=OBJECT_COUNTS[rev][0];require(len(directory)==n,'unexpected model directory count');out=[]
    for i in range(n+2):
        offset=start+28*i;ptr=struct.unpack_from('>I',program,offset)[0]
        require(0x78000<=ptr<0x7c000,'name pointer out of source bank')
        raw=program[ptr:ptr+24].split(b'\0')[0];require(NAME_PATTERN.fullmatch(raw) is not None,'bad object name')
        name=raw.decode('ascii')
        if i>=n:require(name=='-1','name sentinel missing');continue
        require(name!='-1','premature name sentinel')
        a,b=struct.unpack_from('>2I',program,offset-18);d=directory[i]
        out.append(dict(index=i,name=name,name_pointer=ptr,program_record_offset=offset-24,program_metadata_pair=[a,b],object_metadata_pair=d[1:3],metadata_pair_matches=(a,b)==tuple(d[1:3]),primary_mesh=d[3],secondary_mesh=d[4]))
    require([r['name'] for r in out[:5]]==['CAR1','CAR2','ROAD2','GRASS','HOUSE'],'first model names changed')
    require(sum(r['metadata_pair_matches'] for r in out)==(299 if rev=='2.0' else 383),'name/mesh correspondence metadata changed')
    return out

def report_for(path,out):
    rev,chips=load(path);road,objs,program=regions(rev,chips);directory,meshes=object_meshes(objs,rev);records=extract_names(program,directory,rev);out.mkdir(parents=True,exist_ok=True)
    (out/'named_models.json').write_text(json.dumps(records,indent=2)+'\n')
    # Assign a distinct, source-qualified model label in OBJ output. A mesh
    # referenced by several objects is still emitted exactly once.
    aliases={}
    for row in records:
        for role in ('primary_mesh','secondary_mesh'):
            aliases.setdefault(row[role],[]).append(f'{row["index"]}_{row["name"]}_{role.split("_")[0]}')
    with (out/'named_objects.obj').open('w') as f:
        f.write('# Original object-local geometry. No world placement or source material decoding.\n');index=1
        for m in meshes:
            address=m['address'];names=aliases[address];safe=re.sub(r'[^A-Za-z0-9_\-]','_',names[0]);f.write(f'# aliases: {", ".join(names)}\no {safe}_{address:06x}\n')
            for x,y,z in m['vertices']:f.write(f'v {x} {y} {z}\n')
            for face in m['faces']:f.write(f'usemtl raw_{face["material"]:04x}\nf '+ ' '.join(str(index+k-1) for k in face['indices'])+'\n')
            index+=len(m['vertices'])
    # Source instruction/menu text witnesses establish mechanics and course
    # names, NOT original physics formulas or map bank associations.
    wanted=[b'AIR TRACK DIFFICULTY',b'SUPER STUNT TRACK DIFFICULTY',b'MOUNTAIN TRACK DIFFICULTY',b'WARP TRACK DIFFICULTY',b'MINIMUM GLIDE SPEED',b'TURN ON YOUR WINGS',b'FLY THROUGH THE RED BOXES',b'NOSE UP',b'NOSE DOWN',b'USE THE AIR BRAKES',b'WINGS AT TOUCHDOWN',b'LANDING TARGET',b'OFF ROAD ABORT']
    evidence={s.decode():[m.start() for m in re.finditer(re.escape(s),program)] for s in wanted}
    summary=dict(revision=rev,named_rows=len(records),metadata_matches=sum(r['metadata_pair_matches'] for r in records),metadata_disagreements=[r['index'] for r in records if not r['metadata_pair_matches']],unique_model_names=len({r['name'] for r in records}),mechanics_and_menu_witness_offsets=evidence,world_placement_decoded=False,track_bank_names_verified=False,flight_physics_decoded=False)
    (out/'named_model_report.json').write_text(json.dumps(summary,indent=2)+'\n');return summary
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('rom_zip',type=pathlib.Path);p.add_argument('output',type=pathlib.Path);a=p.parse_args();print(json.dumps(report_for(a.rom_zip,a.output),indent=2))
