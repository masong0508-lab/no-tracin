#!/usr/bin/env python3
"""Owner-private PR7 contact planes; generate a separate header, never rewrite scene assets.
Based on PR #7 b2610313d9a85391f730c8b66304a5c578eb1662's vrd32x_contact.py.
"""
import argparse, json, struct
from pathlib import Path
import numpy as np
try:
    from tools.inspect_vrd_32x_tables import be16, inspect_image
    from tools.decode_vrd_32x_surface import RoadSurface
    from tools.vrd32x_exact_bsp import group_halfplanes
except ModuleNotFoundError:
    from inspect_vrd_32x_tables import be16, inspect_image
    from decode_vrd_32x_surface import RoadSurface
    from vrd32x_exact_bsp import group_halfplanes

def encode(road, name, minimum, f):
    axis = np.arange(256, dtype=np.int32)*2
    x,z=axis,axis[:,None]
    ids,mixed_rows,mixed_blocks={},{},{}
    lookup,first,blocks,planes=[],[],[],[]
    for marker in road.grid:
        if marker==road.background: lookup.append(0);continue
        if marker in ids: lookup.append(ids[marker]);continue
        ids[marker]=len(ids)+1;lookup.append(ids[marker]);first.append(len(planes))
        start=road.bank_start+2*marker;count=be16(road.rom,start)+1
        if not 1<=count<=65 or marker+1+14*count>road.limit_word:raise ValueError('invalid 68000 road group count')
        groups=np.zeros((256,256),np.uint8)
        for i in range(count):
            at=start+2+28*i;inside=groups==0
            for ax,az,bound in group_halfplanes(road.rom,at):inside &= ax*x+az*z<=bound
            groups[inside]=i+1
            ax,az,c,attr=struct.unpack_from('>hhhH',road.rom,at+18);planes.append((ax,az,c,5 if attr&128 else 6))
        for b in groups.reshape(16,16,16,16).transpose(0,2,1,3).reshape(-1,16,16):
            raw=b.tobytes()
            if raw.count(raw[0])==len(raw):blocks.append(raw[0]);continue
            rows=[]
            for i in range(0,256,16):
                r=raw[i:i+16]
                if r.count(r[0])==16:rows.append(r[0])
                else:rows.append(mixed_rows.setdefault(r,128+len(mixed_rows)))
            blocks.append(mixed_blocks.setdefault(tuple(rows),128+len(mixed_blocks)))
    if not planes or len(planes)>65535 or max(blocks)>65535 or len(mixed_rows)+127>65535:raise ValueError('contact index overflow')
    def emit(kind,suffix,values):
        f.write(f'static const {kind} {name}_{suffix}[]={{\n')
        for i in range(0,len(values),24):f.write(','.join(map(str,values[i:i+24]))+',\n')
        if not values:f.write('0,\n')
        f.write('};\n')
    rows=[v for r in mixed_blocks for v in r];pixels=[v for r in mixed_rows for v in r]
    for typ,suf,a in [('u16','lookup',lookup),('u16','first',first),('u16','blocks',blocks),('u16','rows',rows),('u8','pixels',pixels)]:emit(typ,suf,a)
    f.write(f'static const VrdExactPlane {name}_planes[]={{\n')
    for a in planes:f.write('{'+','.join(map(str,a))+'},\n')
    f.write('};\n');f.write(f'static const VrdExactMap {name}={{'+','.join(f'{name}_{s}' for s in ('lookup','first','blocks','rows','pixels','planes'))+f',{minimum}}};\n')
    return 2*(len(lookup)+len(first)+len(blocks)+len(rows))+len(pixels)+8*len(planes)+28

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--rom',type=Path,required=True);p.add_argument('--data',type=Path,required=True);a=p.parse_args()
    rom=a.rom.read_bytes();inspect_image(rom,require_identity=True)
    meta=json.loads((a.data/'study-manifest.json').read_text());out=a.data/'vrd32x_exact_contacts.h';sizes=[]
    with out.open('w') as f:
        f.write('// PRIVATE original contact planes, separate from protected scenery/halo headers.\n')
        for s in range(5):
            m=meta['slots'][s]['min_raw_plane_height'];assert meta['slots'][s]['calibrated_height_divisor']==32
            sizes.append(encode(RoadSurface(rom,s,verify_identity=False),f'exact_{s}',m,f))
            if s==3:sizes.append(encode(RoadSurface(rom,3,True,verify_identity=False),'exact_bridge',m,f))
        f.write('static const VrdExactMap *const exact_maps[5]={&exact_0,&exact_1,&exact_2,&exact_3,&exact_4};\n')
    print('Exact contact bytes by layer:',sizes,'total',sum(sizes))
if __name__=='__main__':main()
