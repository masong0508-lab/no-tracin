#!/usr/bin/env python3
"""Precompute immutable face sort and cover flags from protected placed geometry."""
import argparse,re
from pathlib import Path

def body(src,name):
    m=re.search(r'\b'+re.escape(name)+r'\[\]\s*=\s*\{(.*?)\};',src,re.S)
    if not m:raise ValueError(name)
    return m.group(1)
def ints(src,name):return list(map(int,re.findall(r'-?\d+',body(src,name))))
def rows(src,name):return [list(map(int,re.findall(r'-?\d+',l))) for l in body(src,name).splitlines() if '{' in l]
def array(f,typ,name,seq):
    f.write(f'static const {typ} {name}[]={{\n')
    for i in range(0,len(seq),32):f.write(','.join(map(str,seq[i:i+32]))+',\n')
    f.write('};\n')
def main(data):
    model=(data/'racedrivin_models.h').read_text();runtime=(data/'racedrivin_scene_runtime.h').read_text();total=depth=cover=0
    with (data/'racedrivin_render_metadata.h').open('w') as f:
        f.write('/* Derived from protected placed geometry and coverage refs; no geometry changes. */\n')
        for slot in range(3):
            flags=ints(runtime,f'rd_scene_flags_{slot}');off=ints(runtime,f'rd_cover_off_{slot}');refs=rows(runtime,f'rd_cover_ref_{slot}');values=[];offsets=[]
            inst=[l.strip().strip(',').strip('{}').split(',') for l in body(model,f'rd_scene_{slot}').splitlines() if '{' in l]
            assert len(inst)==len(flags)==len(off)-1
            for i,row in enumerate(inst):
                covered={r[1] for r in refs[off[i]:off[i+1]]}
                for d in range(2):
                    offsets.append(len(values));v=rows(model,row[2*d]);faces=rows(model,row[2*d+1]);assert len(v)==int(row[4+2*d]) and len(faces)==int(row[5+2*d])
                    for j,face in enumerate(faces):
                        assert len(face)==6 and face[4] in (3,4)
                        pts=[v[k] for k in face[:face[4]]];span=[max(x[k] for x in pts)-min(x[k] for x in pts) for k in range(3)]
                        h=4 if flags[i]&(2|16|32) and span[1]<=8 and max(span[0],span[2])>=100 else 0
                        c=int(j in covered);values.append(h|c);total+=1;depth+=bool(h);cover+=c
            assert len(values)<65536
            array(f,'u16',f'rd_render_offsets_{slot}',offsets);array(f,'u8',f'rd_render_values_{slot}',values)
        for kind,typ in [('offsets','u16'),('values','u8')]:f.write(f'static const {typ} *const rd_render_{kind}[]={{'+','.join(f'rd_render_{kind}_{i}' for i in range(3))+'};\n')
    print(f'{total} source near/far faces: {depth} depth flags, {cover} coverage flags')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--data',type=Path,required=True);main(p.parse_args().data)
