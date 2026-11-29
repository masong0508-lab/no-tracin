#!/usr/bin/env python3
"""Regenerate conservative consecutive eight-triangle bounds; preserve face order."""
import argparse, json, math
from pathlib import Path

def build(manifest):
    lines=['/* Immutable conservative unions of the original RdBounds; source triangle order retained. */\n']
    for i, m in enumerate(manifest['maps']):
        bounds=[]
        for t in m['triangles']:
            xs=[v[0] for v in t['p']]; zs=[v[2] for v in t['p']]
            cx=(min(xs)+max(xs))//2; cz=(min(zs)+max(zs))//2
            rad=math.isqrt(max((x-cx)**2+(z-cz)**2 for x,z in zip(xs,zs)))+8
            bounds.append((cx,cz,rad))
        lines.append(f'static const RdDrawGroup rd_draw_groups_{i}[]={{\n')
        for j in range(0,len(bounds),8):
            group=bounds[j:j+8]
            v=(min(x-r for x,z,r in group),max(x+r for x,z,r in group),min(z-r for x,z,r in group),max(z+r for x,z,r in group))
            assert all(-32768<=k<=32767 for k in v)
            lines.append('{%d,%d,%d,%d},\n'%v)
        lines.append('};\n')
    lines.append('static const RdDrawGroup *const rd_draw_groups[]={rd_draw_groups_0,rd_draw_groups_1,rd_draw_groups_2};\n')
    return ''.join(lines)

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('manifest',type=Path);p.add_argument('output',type=Path);a=p.parse_args()
    a.output.write_text(build(json.loads(a.manifest.read_text())))
