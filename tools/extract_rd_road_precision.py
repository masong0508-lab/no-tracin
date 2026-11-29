#!/usr/bin/env python3
"""Reconstruct visual half-unit residuals from the exact private road manifest.
Rounded coordinates and all original/inferred join topology remain unchanged.
"""
import argparse,json
from pathlib import Path
from import_racedrivin_roads import normal,SHA

def generate(path):
    manifest=json.loads(path.read_text())
    assert manifest['rom_sha256']==SHA
    result=[]; half=components=0
    for m in manifest['maps']:
        origin=m['transform_origin'];routes=m['source_sections'];masks=[]
        def join(a,b,extra=False):
            nonlocal half,components
            a0,a1,b0,b1=a[:3],a[3:6],b[:3],b[3:6]
            for raw in ((a0,b0,b1),(a0,b1,a1)):
                rounded=tuple(tuple((p[i]-origin[i]+1)//2 for i in range(3)) for p in raw)
                try:normal(*rounded)
                except ValueError:
                    if extra:continue
                    raise
                expected=m['triangles'][len(masks)]['p']
                assert [list(p) for p in rounded]==expected
                mask=0
                for j,p in enumerate(raw):
                    for k in range(3):
                        bit=rounded[j][k]*2-(p[k]-origin[k]);assert bit in (0,1)
                        assert rounded[j][k]*16-8*bit==(p[k]-origin[k])*8
                        mask|=bit<<(3*j+k);half+=bit;components+=1
                masks.append(mask)
        for ri,route in enumerate(routes):
            for a,b in zip(route,route[1:]):join(a,b)
            if ri==0:join(route[-1],route[0])
            else:
                start,end=m['branch_seams'][ri-1];join(routes[0][start],route[0],True);join(route[-1],routes[0][end],True)
        assert len(masks)==len(m['triangles']);result.append(masks)
    lines=['/* Original half-unit residuals, owner-private derived data. */','#ifndef RD_ROAD_PRECISION_H','#define RD_ROAD_PRECISION_H']
    for slot,m in enumerate(result):
        lines.append(f'static const u16 rd_road_precision_{slot}[]={{')
        for i in range(0,len(m),16):lines.append(','.join(map(str,m[i:i+16]))+',')
        lines.append('};')
    lines+=['static const u16 *const rd_road_precision[]={rd_road_precision_0,rd_road_precision_1,rd_road_precision_2};','#endif']
    print(f'{sum(map(len,result))} triangles: {half}/{components} fractional coordinate components preserved; {2*sum(map(len,result))} bytes of masks')
    return '\n'.join(lines)+'\n'
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('manifest',type=Path);p.add_argument('output',type=Path);a=p.parse_args();a.output.write_text(generate(a.manifest))
