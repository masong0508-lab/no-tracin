#!/usr/bin/env python3
"""Derive safe staging corridors and lossless render caches from private
Airborne geometry. No original game start semantics are inferred. Requires a
host C compiler to evaluate the exact production collision lookup.
"""
import argparse, ctypes as C, json, math, pathlib, subprocess, tempfile
from build_airborne_acceleration import rows,block,nums
Q=8192
NO_HIT=-2147483648

def build(data,src,report):
    geo=(data/'airborne_geometry_data.c').read_text();play=(data/'airborne_play_data.h').read_text()
    # AirScene has nested initializers; use its numeric data, not guessed maps.
    import re
    scenes=[]
    for l in re.search(r'air_scenes\[6\]\s*=\s*\{(.*?)\};',play,re.S).group(1).splitlines():
        if not l.strip():continue
        a=nums(re.sub(r'air_[vpg]\d+','',l));assert len(a)==11,a
        scenes.append(a)
    assert len(scenes)==6
    with tempfile.TemporaryDirectory() as td:
        so=pathlib.Path(td)/'air.so'
        subprocess.run(['cc','-shared','-fPIC','-O2','-DWITH_AIRBORNE_PREVIEW','-I'+str(src),'-I'+str(data),str(src/'airborne_geometry.c'),str(data/'airborne_geometry_data.c'),'-o',str(so)],check=True)
        dll=C.CDLL(str(so));f=dll.air_support_height
        f.argtypes=[C.c_uint,C.c_int32,C.c_int32,C.c_int32,C.c_int32,C.c_int32,C.c_int];f.restype=C.c_int32
        output=['/* Owner-private staging and exact render vertex reuse. */'];stats=[];staging=[]
        def arr(typ,name,vals):
            output.append(f'static const {typ} {name}[]={{');output.extend('{'+','.join(map(str,r))+'},' for r in vals);output.append('};')
        for bank,sc in enumerate(scenes):
            _,ox,oz,*rest=sc;spawn=rest[:4]
            # Select a longer source-backed corridor where the original
            # or strict binary preview failed to land. Preserve other starts.
            best=None
            if bank==0:
                # Audited clear road corridor (see verify_bank1_start.py).
                spawn=[-251445,1767,-260855,640]
            if bank in (3,5):
                faces=rows(geo,f'f{bank}');verts=rows(geo,f'v{bank}')
                for k,r in enumerate(faces):
                    first,flag,x0,y0,x1,y1,az,sx,sy,n,has=r
                    if flag or not has or abs(sx)>65536//3 or abs(sy)>65536//3:continue
                    v=verts[first:first+n];cx=sum(t[0] for t in v)//n;cz=sum(t[1] for t in v)//n
                    for a,b in zip(v,v[1:]+v[:1]):
                        dx=b[0]-a[0];dz=b[1]-a[1];length=math.hypot(dx,dz)
                        if length<20*Q:continue
                        h=round(math.atan2(dx,dz)*1024/(2*math.pi))%1024
                        for heading in (h,(h+512)%1024):
                            xx=math.sin(heading*2*math.pi/1024);zz=math.cos(heading*2*math.pi/1024)
                            for offset in (0,-length*.2,-length*.4):
                                x=round(cx+offset*xx);z=round(cz+offset*zz);floor=f(bank,x,z,-1000000,1000000,-az//32,0)
                                if floor==NO_HIT:continue
                                if any(f(bank,round(x+Q*(t*xx+w*zz)),round(z+Q*(t*zz-w*xx)),floor-512,floor+512,floor,0)==NO_HIT for t in (-30,-4,0,4) for w in (-3,3)):continue
                                prev=floor;steps=0
                                for t in range(16,2001,16):
                                    p=f(bank,round(x+t*Q*xx),round(z+t*Q*zz),prev-12*256,prev+12*256,prev,0)
                                    if p==NO_HIT:break
                                    prev=p;steps=t
                                candidate=(steps,length,k,x,z,floor,heading)
                                if best is None or candidate>best:best=candidate
                assert best and best[0]>=1000,(bank,best)
                spawn=[round((best[3]-ox*256)/32),best[5],round((best[4]-oz*256)/32),best[6]]
            # Verify the actual rounded Q8 spawn, not just the floating sample.
            floor=f(bank,spawn[0]*32+ox*256,spawn[2]*32+oz*256,spawn[1]-512,spawn[1]+512,spawn[1],0)
            assert floor!=NO_HIT,(bank,spawn)
            if bank==0:assert abs(floor-spawn[1])<=1
            else:spawn[1]=floor
            v=rows(play,f'air_v{bank}');p=rows(play,f'air_p{bank}');g=rows(play,f'air_g{bank}')
            ymin=math.floor(min(t[1] for t in v)/16);ymax=math.ceil(max(t[1] for t in v)/16)
            staging.append((*spawn,ymin,ymax))
            # The same face order, colors, and exact Q4 coordinates. Cache
            # each distinct position once per group instead of per face.
            cache_v=[];cache_f=[];cache_g=[]
            for first,count,x,z,radius in g:
                start=len(cache_v);ids={};ys=[]
                for ix in range(first,first+count):
                    fp,n,col=p[ix];idx=[]
                    for q in v[fp:fp+n]:
                        t=tuple(q);ys.append(t[1]);key=ids.get(t)
                        if key is None:key=len(ids);ids[t]=key;cache_v.append(t)
                        idx.append(key)
                    cache_f.append(tuple(idx+[idx[-1]]*(4-n)))
                assert len(ids)<=192 and start<65536
                cy=(min(ys)+max(ys))//32
                hy=math.ceil(max(abs(y/16-cy) for y in ys))+3
                cache_g.append((start,len(ids),cy,hy))
            assert len(cache_f)==len(p) and len(cache_v)<65536
            arr('Vec3',f'air_cache_v{bank}',cache_v);arr('AirCacheFace',f'air_cache_f{bank}',cache_f);arr('AirCacheGroup',f'air_cache_g{bank}',cache_g)
            stats.append(dict(bank=bank,old_spawn=rest[:4],new_spawn=spawn,forward_corridor_sampled_units=None if best is None else best[0],staging_face=None if best is None else best[2],min_y=ymin,max_y=ymax,original_vertex_submissions=len(v),cached_unique_vertices=len(cache_v),faces=len(p),groups=len(g)))
        arr('AirStage','air_staging',staging)
        output.append('static const AirCacheBank air_cache_banks[6]={'+','.join(f'{{air_cache_v{i},air_cache_f{i},air_cache_g{i}}}' for i in range(6))+'};')
        (data/'airborne_staging_cache.h').write_text('\n'.join(output)+'\n');report.write_text(json.dumps(stats,indent=2)+'\n')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('data',type=pathlib.Path);p.add_argument('src',type=pathlib.Path);p.add_argument('report',type=pathlib.Path);a=p.parse_args();build(a.data.resolve(),a.src.resolve(),a.report)
