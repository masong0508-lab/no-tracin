#!/usr/bin/env python3
"""Rasterize the authenticated source road triangles for the 102x68 menu.
The bitmap is the conservative X/Z union of the existing road triangles,
not a guessed route. It includes branches and both road edges. All geometry
and markers use the same centered, +Z-up projection as the 32X menu.
"""
import argparse, hashlib, json, math
from pathlib import Path
W,H=102,68

def rasterize(m,start,aligned=None):
    tris=[[(p[0],p[2]) for p in t['p']] for t in m['triangles']]
    marks=[(start['start'][0],start['start'][2]),(start['gate'][0],start['gate'][2]),(m['practice_spawn'][0],m['practice_spawn'][2])]
    points=[p for t in tris for p in t]+marks
    lo=[min(p[k] for p in points) for k in range(2)];hi=[max(p[k] for p in points) for k in range(2)]
    # Integer Q8 screen coordinates, with two pixels reserved on all sides.
    scale=max(1,math.ceil((hi[0]-lo[0])*256/(W-6)),math.ceil((hi[1]-lo[1])*256/(H-6)))
    dx=(hi[0]-lo[0])*256//scale; dz=(hi[1]-lo[1])*256//scale
    ox=(W-dx)*128; oy=(H+dz)*128
    def project(p):return (ox+(p[0]-lo[0])*65536//scale,oy-(p[1]-lo[1])*65536//scale)
    def overlap(poly,x,y):
        # SAT test (also works for projected vertical/degenerate triangles).
        # Pixel squares have half-width 128 in Q8.
        cx=x*256+128;cy=y*256+128
        axes=[(1,0),(0,1)]+[(b[1]-a[1],a[0]-b[0]) for a,b in zip(poly,poly[1:]+poly[:1])]
        for ax,ay in axes:
            p=[ax*u+ay*v for u,v in poly];c=ax*cx+ay*cy;r=128*(abs(ax)+abs(ay))
            if min(p)>c+r or max(p)<c-r:return False
        return True
    bits=bytearray((W*H+7)//8)
    for t in tris:
        p=list(map(project,t)); x0=max(0,min(q[0] for q in p)//256-1);x1=min(W-1,max(q[0] for q in p)//256+1);y0=max(0,min(q[1] for q in p)//256-1);y1=min(H-1,max(q[1] for q in p)//256+1)
        for y in range(y0,y1+1):
            for x in range(x0,x1+1):
                if overlap(p,x,y):
                    i=y*W+x;bits[i>>3]|=1<<(i&7)
    if aligned is not None: marks[0]=(aligned[0],aligned[2])
    markers=[tuple(v//256 for v in project(p)) for p in marks]
    assert all(1<=x<W-1 and 1<=y<H-1 for x,y in markers)
    return bits,markers

def main(data):
    a=json.loads((data/'racedrivin_manifest.json').read_text());b=json.loads((data/'racedrivin_start.json').read_text())
    assert a['rom_sha256']==b['rom_sha256']
    with (data/'racedrivin_map_preview.h').open('w') as f:
        f.write('/* Owner-private exact projected triangle union; generated map thumbnails. */\nstatic const u8 rd_map_preview_bits[3][867]={\n')
        markers=[]
        for m,s in zip(a['maps'],b['maps']):
            bits,mark=rasterize(m,s);markers.append(mark)
            f.write('{\n');f.writelines(','.join(map(str,bits[i:i+32]))+',\n' for i in range(0,len(bits),32));f.write('},\n')
            print(m['name'],len(m['triangles']),'triangles;',sum(v.bit_count() for v in bits),'covered pixels; markers',mark)
        f.write('};\nstatic const u8 rd_map_preview_marks[3][3][2]={\n'+',\n'.join('{'+','.join('{%d,%d}'%p for p in row)+'}' for row in markers)+'\n};\n')
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--data',type=Path,required=True);main(p.parse_args().data)
