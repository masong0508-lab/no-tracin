#!/usr/bin/env python3
"""Bin the existing owner-only original display faces for camera ray tests.
No approximated scenery, no extra geometry; index exact generated world-space
vertices. Alternate gate poses and local-space animated parts are not static.
"""
import argparse,json,re
from pathlib import Path

GRID=64
CELL=256

def extract_rows(header, name, slot):
    match=re.search(rf'\b{name}_{slot}\[\] = \{{(.*?)\}};',header,re.S)
    if not match: raise ValueError(name)
    return [[int(x) for x in r.split(',')] for r in re.findall(r'\{([^{}]+)\}',match[1])]

def build(header):
    for slot in range(5):
        vertices=extract_rows(header,'sh2_vertices',slot)
        groups=extract_rows(header,'sh2_groups',slot)
        ftext=re.search(rf'\bsh2_faces_{slot}\[\] = \{{(.*?)\}};',header,re.S)[1]
        faces=[([int(x) for x in ids.split(',')],int(n)) for ids,n in re.findall(r'\{\{([^}]+)\},(\d+),\d+,\d+\}',ftext)]
        bins=[[] for _ in range(GRID*GRID)]; included=0
        bounds=[[0]*6 for _ in faces]
        for gi,(fs,fc,vs,vc,*rest,anim,motion) in enumerate(groups):
            if anim==255 or motion:continue
            for fi in range(fc):
                ids,n=faces[fs+fi];p=[vertices[vs+i] for i in ids[:n]]
                bounds[fs+fi]=[k for axis in (1,0,2) for k in (min(v[axis] for v in p),max(v[axis] for v in p))]
                # Each source polygon is double-sided for camera obstruction.
                # Keep horizontal roofs/decks as well as vertical walls.
                x0=max(0,min(v[0] for v in p)//CELL);x1=min(GRID-1,max(v[0] for v in p)//CELL)
                z0=max(0,min(v[2] for v in p)//CELL);z1=min(GRID-1,max(v[2] for v in p)//CELL)
                if x0>x1 or z0>z1:continue
                key=(gi<<8)|fi
                assert gi<512 and fi<256
                included+=1
                for z in range(z0,z1+1):
                    for x in range(x0,x1+1):bins[z*GRID+x].append(key)
        offsets=[0];refs=[]
        for b in bins:refs.extend(b);offsets.append(len(refs))
        assert len(refs)<65536
        yield offsets,refs,bounds,dict(slot=slot,source_faces=included,cell_references=len(refs),max_bin=max(map(len,bins)),occupied_cells=sum(bool(b) for b in bins))

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--scene-header',type=Path,required=True);p.add_argument('--out',type=Path,required=True);p.add_argument('--report',type=Path);a=p.parse_args()
    lines=['// PRIVATE generated spatial index of original source geometry.','#define VRD_CAMERA_FACE_BOUNDS 1'];report=[]
    for i,(offsets,refs,bounds,stats) in enumerate(build(a.scene_header.read_text())):
        # 32-bit key because Sand Park contains more than 256 groups.
        lines.append(f'static const u16 cam_offsets_{i}[] = {{'+','.join(map(str,offsets))+'};')
        lines.append(f'static const u32 cam_refs_{i}[] = {{'+','.join(map(str,refs))+'};')
        lines.append(f'static const s16 cam_bounds_{i}[][6] = {{'+','.join('{'+','.join(map(str,b))+'}' for b in bounds)+'};')
        report.append(stats)
    lines.extend('static const '+typ+' *const cam_'+name+'[5] = {'+','.join('cam_'+name+'_'+str(i) for i in range(5))+'};' for name,typ in [('offsets','u16'),('refs','u32')]);a.out.write_text('\n'.join(lines)+'\n')
    with a.out.open('a') as f:f.write('static const s16 (*const cam_bounds[5])[6] = {'+','.join('cam_bounds_'+str(i) for i in range(5))+'};\n')
    if a.report:a.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
if __name__=='__main__':main()
