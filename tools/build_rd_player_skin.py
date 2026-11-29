#!/usr/bin/env python3
"""Bind the exact decoded Genesis player meshes to the existing stunt chassis.

The rest mesh is uniformly scaled 5/4 to fit No Tracin's existing physics
units (not an assertion about Sega/Atari world units). Source wheel and rim
index ranges come from the decoded models 68, 69 and 70. Shared wheel-arch
vertices remain connected to the body; isolated wheel details follow the hubs.
All polygon indices/material IDs are preserved, with only the existing convex
fan conversion for convex >4 corners and ear clipping for concave faces.
Colours and the deformation rig are port work.
"""
import argparse, hashlib, json, math
from pathlib import Path
from rd_polygon_topology import tessellate
REST=((-20,5,40),(20,5,40),(-20,5,0),(20,5,0),(-20,5,-42),(20,5,-42),
      (-19,11,42),(19,11,42),(-20,17,4),(20,17,4),(-20,17,-42),(20,17,-42),
      (-15,29,-2),(15,29,-2),(15,29,-18),(-15,29,-18),(-20,26,-41),(20,26,-41),
      (-17,7,30),(17,7,30),(-17,7,-30),(17,7,-30))
# Half-open source index spans. The 68/70 bodies share the same tyre topology.
WHEEL_RANGES={68:((51,86),(88,94),(98,109)),69:((66,132),),70:((51,86),(88,94),(98,109))}
RIM_RANGES={68:((63,86),(98,109)),69:((73,81),(88,96),(106,114),(121,129)),70:((63,86),(98,109))}
def contains(ranges,i):return any(a<=i<b for a,b in ranges)

def build_skin(model):
    mid=model['id'];v=model['vertices'];faces=model['faces']
    if mid not in WHEEL_RANGES or len(v)!={68:181,69:152,70:182}[mid]:raise ValueError('unexpected original player model')
    center_x=0 if mid==69 else 3
    # Pivots determined from the source wheel silhouette, relative to the
    # corresponding existing physical hub. Quarter unit precision is retained.
    pivot=[]
    for w in range(4):
        px=(-17 if w%2==0 else 17) if mid==69 else (-13 if w%2==0 else 19)
        py=6 if mid==69 else 5.5
        pz=(20 if w<2 else -23) if mid==69 else (17 if w<2 else -24)
        pivot.append([round((px-center_x)*320-REST[18+w][0]*256),round(py*320-REST[18+w][1]*256),round(pz*320-REST[18+w][2]*256)])
    vertices=[]
    for i,p in enumerate(v):
        coords=[(p[0]-center_x)*320,p[1]*320,p[2]*320]
        wheel=-1;rim=False
        if contains(WHEEL_RANGES[mid],i):
            wheel=(2 if p[2]<0 else 0)+(p[0]>center_x)
            a=b=18+wheel;w=256
            rim=contains(RIM_RANGES[mid],i)
        else:
            nearest=sorted(range(16),key=lambda k:(sum((coords[j]-REST[k][j]*256)**2 for j in range(3)),k))[:2]
            a,b=nearest;da,db=(math.dist(coords,[r*256 for r in REST[k]]) for k in (a,b))
            w=round(256*db/(da+db)) if da+db else 128
        offset=[coords[k]-REST[b][k]*256-(REST[a][k]-REST[b][k])*w for k in range(3)]
        if any(not -32768<=q<32768 for q in coords+offset):raise ValueError('skin coordinates outside signed short')
        vertices.append(dict(coords=coords,offset=offset,nodes=[a,b,w],wheel=wheel,rim=rim))
    polys=[]
    for f in faces:
        ix=f['indices'];n=len(ix)
        if not 3<=n<=9 or min(ix)<0 or max(ix)>=len(v):raise ValueError('unexpected player face')
        for q in tessellate(v,ix):
            # Normal metadata is original; cull only consistent nondegenerate
            # winding. Preserve the rare contrary-wound detail as two-sided.
            a,b,c=[v[j] for j in q[:3]];u=[b[k]-a[k] for k in range(3)];t=[c[k]-a[k] for k in range(3)]
            normal=(u[1]*t[2]-u[2]*t[1],u[2]*t[0]-u[0]*t[2],u[0]*t[1]-u[1]*t[0])
            raw=model['auxiliary'][f['auxiliary_index']-len(v)]
            cull=16 if sum(x*y for x,y in zip(normal,raw))>0 else 0
            # A material can be reused on body and hub details. Treat as rim
            # only when every corner is explicitly part of the same wheel rim.
            rim=all(vertices[j]['rim'] for j in q) and len({vertices[j]['wheel'] for j in q})==1
            polys.append((q,f['material'],cull,int(rim)))
    return dict(id=mid,center_x=center_x,vertices=vertices,pivots=pivot,faces=polys)

def generate(data,out):
    src=json.loads(data.read_text());ids=src['player_model_ids'];assert ids==[68,69,70]
    skins=[build_skin(src['models'][mid-1]) for mid in ids]
    with out.open('w') as f:
        f.write('/* Generated privately from authenticated source model bank. */\n')
        for s in skins:
            mid=s['id'];f.write(f'static const RdSkinVertex rd_skin_{mid}[]={{\n')
            for v in s['vertices']:
                a,b,w=v['nodes'];f.write('{{'+','.join(map(str,v['coords']))+'},{'+','.join(map(str,v['offset']))+'},'+f'{w},{a},{b},{v["wheel"]},{int(v["rim"])}'+'},\n')
            f.write('};\n');f.write(f'static const RdPlayerFace rd_player_faces_{mid}[]={{\n')
            for ix,material,cull,rim in s['faces']:
                f.write('{{'+','.join(map(str,ix+[0]*(4-len(ix))))+'},'+f'{len(ix)},{material},{cull},{rim}'+'},\n')
            f.write('};\n')
        f.write('static const RdPlayerModel rd_player_models[]={\n')
        for s in skins:
            mid=s['id'];f.write(f'{{rd_skin_{mid},rd_player_faces_{mid},{len(s["vertices"])},{len(s["faces"])},'+'{'+','.join('{'+','.join(map(str,p))+'}' for p in s['pivots'])+'}},\n')
        f.write('};\n')
    print('Bound source model IDs',ids,'vertices',sum(len(s['vertices']) for s in skins),'render polygons',sum(len(s['faces']) for s in skins),'SHA256',hashlib.sha256(out.read_bytes()).hexdigest())

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--models',type=Path,required=True);p.add_argument('--out',type=Path,required=True);a=p.parse_args();generate(a.models,a.out)
