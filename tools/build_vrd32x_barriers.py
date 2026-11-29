#!/usr/bin/env python3
"""Owner-private broadphase for steep static original source display faces.
This is an independent GBA collision adaptation, not a decode of Sega's
wall-response state machine. No commercial source bytes in public GitHub.
"""
import argparse,json,re
from pathlib import Path
from build_vrd32x_camera import extract_rows
from build_vrd32x_vehicle import make_models,convert
from export_vrd32x_sh2_scene import ROM_SHA256
import hashlib

def hull(pts):
    pts=sorted(set(pts));lo=[];hi=[]
    def cross(a,b,c):return (b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0])
    for dst,seq in [(lo,pts),(hi,reversed(pts))]:
        for p in seq:
            while len(dst)>=2 and cross(dst[-2],dst[-1],p)<=0:dst.pop()
            dst.append(p)
    return lo[:-1]+hi[:-1]

def build(header,rom):
    assert hashlib.sha256(rom).hexdigest()==ROM_SHA256
    vertices,_=convert(make_models(rom)[0][1],True)
    outline=hull([(x,z) for x,y,z in vertices]);assert len(outline)==8
    lines=['// Owner-private source barrier candidates and Formula footprint.', '#define VRD_WALL_FAST_BOUNDS 1',
           'static const s16 barrier_hull[][2]={'+','.join('{%d,%d}'%p for p in outline)+'};'];report=[]
    margin=max(abs(x)+abs(z) for x,z in outline)+1
    for slot in range(5):
        vertices=extract_rows(header,'sh2_vertices',slot);groups=extract_rows(header,'sh2_groups',slot)
        fs=re.search(rf'\bsh2_faces_{slot}\[\] = \{{(.*?)\}};',header,re.S)[1]
        faces=[([int(x) for x in ids.split(',')],int(n)) for ids,n in re.findall(r'\{\{([^}]+)\},(\d+),\d+,\d+\}',fs)]
        bins=[[] for _ in range(4096)];count=0
        mask=bytearray(512*512//8)
        for gi,(start,num,vs,vc,*rest,anim,motion) in enumerate(groups):
            if anim or motion:continue
            for fi in range(num):
                ids,n=faces[start+fi];v=[vertices[vs+i] for i in ids[:n]]
                if max(p[1] for p in v)-min(p[1] for p in v)<3:continue
                # Reject roads and reasonably walkable slopes; keep steep
                # source walls, guard rails, and building/terrain cliff faces.
                def steep(a,b,c):
                    x,y,z=[b[k]-a[k] for k in range(3)];u,w,t=[c[k]-a[k] for k in range(3)]
                    nx,ny,nz=y*t-z*w,z*u-x*t,x*w-y*u
                    return abs(nx)+abs(nz)>0 and abs(nx)+abs(nz)>=4*abs(ny)
                if not any(steep(v[0],v[j],v[j+1]) for j in range(1,n-1)):continue
                x0=max(0,min(p[0] for p in v)//256);x1=min(63,max(p[0] for p in v)//256)
                z0=max(0,min(p[2] for p in v)//256);z1=min(63,max(p[2] for p in v)//256)
                if x0>x1 or z0>z1:continue
                count+=1
                # The runtime hull AABB is contained in center +/- margin
                # for every Q14 sine/cosine rotation (includes +/-1 padding).
                # Mark every 32-unit center cell that could touch this face.
                bx0=max(0,(min(p[0] for p in v)-margin)//32);bx1=min(511,(max(p[0] for p in v)+margin)//32)
                bz0=max(0,(min(p[2] for p in v)-margin)//32);bz1=min(511,(max(p[2] for p in v)+margin)//32)
                for bz in range(bz0,bz1+1):
                    for bx in range(bx0,bx1+1):
                        k=bz*512+bx;mask[k>>3]|=1<<(k&7)
                for z in range(z0,z1+1):
                    for x in range(x0,x1+1):bins[z*64+x].append((gi<<8)|fi)
        offsets=[0];refs=[]
        for b in bins:refs.extend(b);offsets.append(len(refs))
        assert len(refs)<65536
        lines += [f'static const u16 wall_offsets_{slot}[] = {{'+','.join(map(str,offsets))+'};',f'static const u32 wall_refs_{slot}[] = {{'+','.join(map(str,refs))+'};']
        lines.append(f'static const u8 wall_possible_{slot}[] = {{'+','.join(map(str,mask))+'};')
        report.append(dict(slot=slot,static_steep_faces=count,cell_references=len(refs),max_bin=max(map(len,bins)),possible_center_cells=sum(x.bit_count() for x in mask),center_margin=margin))
    for typ,name in [('u16','offsets'),('u32','refs')]:lines.append(f'static const {typ} *const wall_{name}[5] = {{'+','.join(f'wall_{name}_{i}' for i in range(5))+'};')
    lines.append('static const u8 *const wall_possible[5] = {'+','.join(f'wall_possible_{i}' for i in range(5))+'};')
    return '\n'.join(lines)+'\n',dict(hull=outline,slots=report)
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--scene-header',type=Path,required=True);p.add_argument('--out',type=Path,required=True);p.add_argument('--report',type=Path,required=True);a=p.parse_args();data,report=build(a.scene_header.read_text(),a.rom.read_bytes());a.out.write_text(data);a.report.write_text(json.dumps(report,indent=2)+'\n');print(report)
