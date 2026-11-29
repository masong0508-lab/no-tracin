#!/usr/bin/env python3
"""Exact ROM-only sampled-road cache with one-sample tile halos.

No new road geometry. Each original 16x16 tile acquires its east/south
neighbors' actual samples (including the unsupported sentinel). Highland
stores both original height layers in one word for per-corner selection.
The compact cache avoids repeated tile lookups at interpolation boundaries.
"""
import argparse,re,json
from pathlib import Path

def array(text,name):
    m=re.search(r'\b'+name+r'\[\d+\]\s*=\s*\{(.*?)\};',text,re.S)
    if not m:raise ValueError(name)
    return list(map(int,re.findall(r'\d+',m[1])))
def generate(text,out):
    assert '#define VRD_SAMPLE_SHIFT 4' in text and '#define VRD_TILE_SHIFT 4' in text
    report=[]
    with out.open('w') as f:
        f.write('// PRIVATE derived source sample cache. Never publish generated data.\n')
        def emit(typ,name,values):
            f.write(f'static const {typ} {name}[{len(values)}]={{\n')
            for i in range(0,len(values),16):f.write(','.join(map(str,values[i:i+16]))+',\n')
            f.write('};\n')
        for slot in range(5):
            lo=array(text,f'vrd_study_tile_{slot}');lh=array(text,f'vrd_study_height_{slot}')
            up=array(text,'vrd_native_overpass_lookup') if slot==3 else [0]*4096
            uh=array(text,'vrd_native_overpass_heights') if slot==3 else []
            def get(lookup,heights,x,z):
                if not 0<=x<1024 or not 0<=z<1024:return 65535
                t=lookup[(z>>4)*64+(x>>4)]
                return heights[(t-1)*256+(z&15)*16+(x&15)] if t else 65535
            offsets=[];values=[0xffffffff if slot==3 else 65535]
            for t in range(4096):
                if not (lo[t] or up[t]):offsets.append(0);continue
                offsets.append(len(values));x0=(t&63)*16;z0=(t>>6)*16
                for z in range(z0,z0+17):
                    for x in range(x0,x0+17):
                        v=get(lo,lh,x,z)
                        if slot==3:v|=get(up,uh,x,z)<<16
                        values.append(v)
            emit('u32',f'halo_index_{slot}',offsets)
            emit('u32' if slot==3 else 'u16',f'halo_height_{slot}',values)
            report.append(dict(slot=slot,tiles=sum(bool(i) for i in offsets),samples=len(values),bytes=len(values)*(4 if slot==3 else 2)+len(offsets)*4))
        f.write('static const u32 *const halo_indexes[5]={'+','.join(f'halo_index_{i}' for i in range(5))+'};\n')
        f.write('static const u16 *const halo_heights[5]={halo_height_0,halo_height_1,halo_height_2,0,halo_height_4};\n')
    return report
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--data',type=Path,required=True);a=p.parse_args();print(json.dumps(generate((a.data/'vrd32x_study_data.h').read_text(),a.data/'vrd32x_height_halo_data.h'),indent=2))
