#!/usr/bin/env python3
"""Exact old/new fixed-point hit comparison (order, height, flags, cap), and
measured candidate reduction over the owner's original 2.7 runtime data."""
import bisect, ctypes as C, json, pathlib, random, subprocess, sys, tempfile
from build_airborne_acceleration import block,nums,rows
from verify_airborne_runtime import AirBank,Hit

def verify(data,src):
    geo=(data/'airborne_geometry_data.c').read_text();ix=(data/'airborne_y_index.h').read_text();rng=random.Random(270811)
    with tempfile.TemporaryDirectory() as d:
        so=pathlib.Path(d)/'air.so';subprocess.run(['cc','-shared','-fPIC','-O2','-fsanitize=undefined','-fno-sanitize-recover=all','-DWITH_AIRBORNE_PREVIEW','-I'+str(src),'-I'+str(data),str(src/'airborne_geometry.c'),str(data/'airborne_geometry_data.c'),'-o',str(so)],check=True)
        dll=C.CDLL(str(so));banks=(AirBank*6).in_dll(dll,'air_banks');base=dll.air_height_query;fast=dll.air_height_query_fast
        base.argtypes=[C.POINTER(AirBank),C.c_int32,C.c_int32,C.POINTER(Hit),C.c_uint32];fast.argtypes=[C.c_uint,C.c_int32,C.c_int32,C.POINTER(Hit),C.c_uint32];base.restype=fast.restype=C.c_uint32
        out=[]
        for i,b in enumerate(banks):
            face=rows(geo,f'f{i}');verts=rows(geo,f'v{i}');cuts=nums(block(geo,f'cut{i}'));off=nums(block(geo,f'off{i}'));fo=nums(block(ix,f'air_y_offsets{i}'));ymin=min(f[3] for f in face);ymax=max(f[5] for f in face);shift=21;y0=(ymin>>shift)<<shift;nrows=((ymax-y0)>>shift)+1
            xmin=min(f[2] for f in face);xmax=max(f[4] for f in face)
            pts=[(sum(v[0] for v in verts[f[0]:f[0]+f[9]])//f[9],sum(v[1] for v in verts[f[0]:f[0]+f[9]])//f[9]) for f in face]
            pts += [(rng.randint(xmin,xmax),rng.randint(ymin,ymax)) for _ in range(3000)]
            for x in cuts:
                for offset in [-17,-16,-1,0,1,16,17]:
                    for _ in range(5):pts.append((x+offset,rng.randint(ymin,ymax)))
            for y in range(y0,ymax+1,1<<shift):
                for e in [-1,0,1]:pts.extend((rng.randint(xmin,xmax),y+e) for _ in range(5))
            pts += [(x,y) for x in (-2147483648,2147483647) for y in (-2147483648,2147483647,0)]
            a=(Hit*128)();c=(Hit*128)();old_count=new_count=hits=0
            for x,y in pts:
                n=base(C.byref(b),x,y,a,128);m=fast(i,x,y,c,128);assert n==m and n<=128,(i,x,y,n,m)
                f=lambda buf,n:[(p.face,p.z,p.flags) for p in buf[:n]]
                assert f(a,n)==f(c,m),(i,x,y,f(a,n),f(c,m))
                assert fast(i,x,y,None,0)==n
                assert fast(i,x,y,c,1)==n and (n==0 or f(a,1)==f(c,1))
                hits+=n
                lo=bisect.bisect_left(cuts,x-16);hi=bisect.bisect_left(cuts,x+16);row=(y-y0)>>shift
                for t in range(lo,min(hi+1,len(cuts))):
                    old_count+=off[t+1]-off[t]
                    if 0<=row<nrows:new_count+=fo[t*nrows+row+1]-fo[t*nrows+row]
            out.append(dict(bank=i,queries=len(pts),hits=hits,exact_ordered_matches=len(pts),old_candidates=old_count,new_candidates=new_count,reduction_pct=round(100*(1-new_count/old_count),2)))
        assert fast(6,0,0,None,0)==0
    return out
if __name__=='__main__':
    result=verify(pathlib.Path(sys.argv[1]).resolve(),pathlib.Path(sys.argv[2]).resolve());pathlib.Path(sys.argv[3]).write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result,indent=2))
