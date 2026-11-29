#!/usr/bin/env python3
"""Derive conservative visibility bounds from unchanged owner-private road faces."""
import argparse,json,math
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('data',type=Path);a=p.parse_args()
maps=json.loads((a.data/'racedrivin_manifest.json').read_text())['maps']
with (a.data/'racedrivin_bounds.h').open('w') as f:
    f.write('/* Generated from exact road triangles; no geometry replacement. */\n')
    for i,m in enumerate(maps):
        f.write(f'static const RdBounds rd_bounds_{i}[]={{\n')
        for t in m['triangles']:
            x=[v[0] for v in t['p']];z=[v[2] for v in t['p']];cx=(min(x)+max(x))//2;cz=(min(z)+max(z))//2
            r2=max((a-cx)**2+(b-cz)**2 for a,b in zip(x,z));r=math.isqrt(r2)+8
            assert all((a-cx)**2+(b-cz)**2<=r*r for a,b in zip(x,z)) and 0<r<65536
            f.write(f'{{{cx},{cz},{r}}},\n')
        f.write('};\n')
    f.write('static const RdBounds *const rd_bounds[]={rd_bounds_0,rd_bounds_1,rd_bounds_2};\n')
