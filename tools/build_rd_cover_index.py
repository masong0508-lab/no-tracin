#!/usr/bin/env python3
"""Lossless per-face source coverage lookup. Preserve exactly the old
set of triangles marked for each instance/face, including far LOD."""
import argparse, collections
from pathlib import Path
from build_rd_render_metadata import body, ints, rows, array

def build(data):
    model=(data/'racedrivin_models.h').read_text(); runtime=(data/'racedrivin_scene_runtime.h').read_text()
    report=[]
    with (data/'racedrivin_cover_index.h').open('w') as f:
        f.write('/* Derived exact per-face coverage index. */\n')
        for slot in range(3):
            oldoff=ints(runtime,f'rd_cover_off_{slot}'); refs=rows(runtime,f'rd_cover_ref_{slot}')
            inst=[l.strip().strip(',').strip('{}').split(',') for l in body(model,f'rd_scene_{slot}').splitlines() if '{' in l]
            offsets=[]; faceoff=[]; values=[]; oldwork=0; newwork=0
            for i,row in enumerate(inst):
                by=collections.defaultdict(set)
                for tri,face in refs[oldoff[i]:oldoff[i+1]]: by[face].add(tri)
                offsets.append(len(faceoff)); nf=max(int(row[5]),int(row[7]))
                for j in range(nf):
                    faceoff.append(len(values)); vals=sorted(by[j]);values.extend(vals)
                    assert vals==sorted({t for t,k in refs[oldoff[i]:oldoff[i+1]] if k==j})
                    if vals:oldwork+=oldoff[i+1]-oldoff[i];newwork+=len(vals)
                faceoff.append(len(values))
            assert max(faceoff+offsets)<65536
            array(f,'u16',f'rd_cover_instance_{slot}',offsets)
            array(f,'u16',f'rd_cover_faces_{slot}',faceoff)
            array(f,'u16',f'rd_cover_tris_{slot}',values)
            report.append((slot,oldwork,newwork))
        for kind in ('instance','faces','tris'): f.write(f'static const u16 *const rd_cover_{kind}[]={{'+','.join(f'rd_cover_{kind}_{i}' for i in range(3))+'};\n')
    print('slot, full covered-face scans, direct entries:',report)
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('data',type=Path);build(p.parse_args().data)
