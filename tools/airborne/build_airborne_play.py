#!/usr/bin/env python3
"""Generate the owner-private Airborne road-bank preview geometry.
All positions use a single uniform source scale, with source Z negated to
be height (adapted axis convention, not yet native game-unit calibration).
No original course-name/placement/physics claim. All road polygons retained;
large polygons triangulated in their own dominant plane. Runtime culling is
based on conservative bounds and no geometry is replaced with heightmaps.
"""
import argparse, collections, json, math
from pathlib import Path
from airborne_extract import load, regions, road_banks, object_meshes
from airborne_collision import Bank, plane

SCALE=32

def split(poly):
    # Preserve triangles/quads when convex; ear-clip larger/concave faces.
    n=len(poly)
    if n==3:return [(0,1,2)]
    nn=[sum((a[(k+1)%3]-b[(k+1)%3])*(a[(k+2)%3]+b[(k+2)%3]) for a,b in zip(poly,poly[1:]+poly[:1])) for k in range(3)]
    axis=max(range(3),key=lambda i:abs(nn[i]));uv=[tuple(v[k] for k in range(3) if k!=axis) for v in poly]
    def cross(a,b,c):return (b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0])
    sign=1 if sum(a[0]*b[1]-b[0]*a[1] for a,b in zip(uv,uv[1:]+uv[:1]))>=0 else -1
    if n==4 and all(sign*cross(uv[i-1],uv[i],uv[(i+1)%n])>=0 for i in range(n)):return [(0,1,2,3)]
    left=list(range(n));out=[]
    while len(left)>3:
        for j,b in enumerate(left):
            a,c=left[j-1],left[(j+1)%len(left)]
            if sign*cross(uv[a],uv[b],uv[c])<=1e-8:continue
            if any(all(sign*cross(uv[u],uv[v],uv[k])>1e-8 for u,v in [(a,b),(b,c),(c,a)]) for k in left if k not in (a,b,c)):continue
            out.append((a,b,c));left.pop(j);break
        else:
            # Degenerate/non-simple source face: preserve ordered fan as an
            # explicit render adaptation; never silently discard the record.
            return [(0,j,j+1) for j in range(1,n-1)]
    out.append(tuple(left));return out

def generate(path,out,report):
    rev,chips=load(path);road,objects,program=regions(rev,chips);banks=road_banks(road,rev)
    assert rev=='2.7',rev
    from airborne_model_names import extract_names
    directory,meshes=object_meshes(objects,rev);by_address={m['address']:m for m in meshes};names={r['name']:r for r in extract_names(program,directory,rev)}
    text=['/* Owner-private original geometry. Uniform /32 scale; render coordinates Q4. */']
    stats=[]
    def array(typ,name,rows):
        text.append(f'static const {typ} {name}[]={{')
        text.extend('{'+','.join(map(str,r))+'},' for r in rows);text.append('};')
    for b in banks:
        i=b['bank'];faces=b['faces'];source=Bank(road,b)
        allv=[v for face in faces for v in face['vertices']]
        ox=round((min(v[0] for v in allv)+max(v[0] for v in allv))/2/SCALE)*SCALE
        oz=round((min(v[1] for v in allv)+max(v[1] for v in allv))/2/SCALE)*SCALE
        # Every render vertex is independently converted from the same decoded source vertex.
        def q(v):return (round((v[0]-ox)*16/SCALE),round(-v[2]*16/SCALE),round((v[1]-oz)*16/SCALE))
        grouped=collections.defaultdict(list);candidate=[]
        for fi,face in enumerate(faces):
            v=face['vertices'];p=[q(a) for a in v];cx=sum(a[0] for a in p)//len(p)//16;cz=sum(a[2] for a in p)//len(p)//16
            # Visual color classification is explicitly provisional.
            normal=source.planes[fi];flag=face['flags'];shade=0
            if normal:
                a,n=normal;shade=min(3,int(3*abs(n[0]+n[1])/max(1e-9,sum(abs(k) for k in n))))
            mat=16 if flag&8 else 4 if flag==0 else 24 if flag&2 else 8 if flag&3 else 4
            for sub in split(v):grouped[cx//384,cz//384].append(([p[k] for k in sub],mat+shade))
            if flag==0 and normal:
                a,n=normal;cx=sum(t[0] for t in v)/len(v);cz=sum(t[1] for t in v)/len(v)
                if abs(n[2])>=3*max(abs(n[0]),abs(n[1])):
                    for v0,v1 in zip(v,v[1:]+v[:1]):
                        dx,dz=v1[0]-v0[0],v1[1]-v0[1];length=math.hypot(dx,dz)
                        if length>=SCALE*20:candidate.append((length,fi,cx,cz,dx/length,dz/length))
        # Choose a well-supported preview spawn, not an asserted original starting grid.
        best=None
        for length,fi,cx,cz,dx,dz in sorted(candidate,reverse=True)[:1000]:
            base=source.hit(fi,cx,cz)
            if not base:continue
            for sign in (1,-1):
                sx,sz=dx*sign,dz*sign;prev=base[1];score=0
                for step in range(0,241,12):
                    hits=source.query(cx+step*SCALE*sx,cz+step*SCALE*sz)
                    hits=[h for h in hits if h[2]==0 and abs(h[1]-prev)<SCALE*12]
                    if not hits:break
                    prev=min(hits,key=lambda h:abs(h[1]-prev))[1];score+=1
                val=(score,length,fi,cx,cz,sx,sz,base[1])
                if best is None or val[:2]>best[:2]:best=val
        if best is None:raise ValueError(f'bank {i} no spawn')
        score,length,fi,cx,cz,sx,sz,h=best
        spawn=(round((cx-ox)*256/SCALE),round(-h*256/SCALE),round((cz-oz)*256/SCALE),round(math.atan2(sx,sz)*1024/(2*math.pi))%1024)
        vertices=[];polys=[];groups=[]
        for key,items in sorted(grouped.items()):
            # Split dense cells; each chunk retains conservative bounds.
            for st in range(0,len(items),48):
                subset=items[st:st+48];vs=[p for poly,col in subset for p in poly];mx=(min(p[0] for p in vs)+max(p[0] for p in vs))//32;mz=(min(p[2] for p in vs)+max(p[2] for p in vs))//32
                rad=math.ceil(max(math.hypot(p[0]/16-mx,p[2]/16-mz) for p in vs))+3
                first=len(polys)
                for poly,col in subset:
                    polys.append((len(vertices),len(poly),col));vertices.extend(poly)
                groups.append((first,len(subset),mx,mz,rad))
        assert len(vertices)<65536 and len(polys)<65536 and max(g[-1] for g in groups)<65536
        array('Vec3',f'air_v{i}',vertices);array('AirPoly',f'air_p{i}',polys);array('AirGroup',f'air_g{i}',groups)
        bounds=(math.floor(min(v[0] for v in allv)-ox)//SCALE,math.ceil(max(v[0] for v in allv)-ox)//SCALE,math.floor(min(v[1] for v in allv)-oz)//SCALE,math.ceil(max(v[1] for v in allv)-oz)//SCALE)
        stats.append(dict(bank=i,source_faces=len(faces),render_faces=len(polys),groups=len(groups),origin=[ox,oz],spawn_q8=list(spawn),spawn_support_samples=score,spawn_source_face=fi,bounds=list(bounds)))
    text.append('static const AirScene air_scenes[6]={')
    for s in stats:
        i=s['bank'];text.append(f'{{air_v{i},air_p{i},air_g{i},{s["groups"]},{s["origin"][0]},{s["origin"][1]},{{'+','.join(map(str,s['spawn_q8']))+'},{'+','.join(map(str,s['bounds']))+'}},')
    text.append('};')
    # The actual named CAR2 and CAR2WING local mesh records, not a generic box.
    # Materials are mapped provisionally, without claiming original RGB.
    for name in ('CAR2','CAR2WING'):
        m=by_address[names[name]['primary_mesh']];p=m['vertices'];idx=[]
        for f in m['faces']:
            ids=[k-1 for k in f['indices']];poly=[p[k] for k in ids];mat=f['material']&255
            col=60 if mat in (36,54) else 56 if mat in (49,47,51) else 53 if mat in (3,4,5) else 48
            for sub in split(poly):
                v=[ids[k] for k in sub];idx.append((*v,*([v[-1]]*(4-len(v))),len(v),col))
        array('AirModelVertex','air_'+name.lower()+'_v',p);array('AirModelFace','air_'+name.lower()+'_f',idx)
        stats.append(dict(model=name,source_pointer=m['address'],source_vertices=len(p),source_faces=len(m['faces']),render_faces=len(idx)))
    out.write_text('\n'.join(text)+'\n');report.write_text(json.dumps(stats,indent=2)+'\n')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('rom_zip',type=Path);p.add_argument('header',type=Path);p.add_argument('report',type=Path);a=p.parse_args();generate(a.rom_zip,a.header,a.report)
