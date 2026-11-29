#!/usr/bin/env python3
"""Compare native compiled ARM-friendly fixed-point code to float source oracle."""
from __future__ import annotations
import argparse, ctypes as c, json, math, pathlib, random
from airborne_extract import load,regions,road_banks,require
from airborne_collision import Bank
class AirBank(c.Structure):
    _fields_=[(n,c.c_void_p) for n in ('vertices','faces','indices','offsets','cuts')]+[('face_count',c.c_uint16),('strip_count',c.c_uint16)]
class Hit(c.Structure):_fields_=[('face',c.c_uint16),('z',c.c_int32),('flags',c.c_uint32)]
def edge_distance(v,x,y):
    ans=math.inf
    for a,b in zip(v,v[1:]+v[:1]):
        dx,dy=b[0]-a[0],b[1]-a[1];l=dx*dx+dy*dy
        t=max(0.,min(1.,((x-a[0])*dx+(y-a[1])*dy)/l)) if l else 0.
        ans=min(ans,math.hypot(x-a[0]-t*dx,y-a[1]-t*dy))
    return ans

def verify(rom,lib):
    rev,ch=load(rom);road,_,_=regions(rev,ch);src=road_banks(road,rev);dll=c.CDLL(str(lib));banks=(AirBank*6).in_dll(dll,'air_banks');fn=dll.air_height_query;fn.argtypes=[c.POINTER(AirBank),c.c_int32,c.c_int32,c.POINTER(Hit),c.c_uint32];fn.restype=c.c_uint32;rng=random.Random(2707);reports=[]
    for bank,cb in zip(src,banks):
        b=Bank(road,bank);bb=b.index['boxes'];queries=[];faces=bank['faces'];buf=(Hit*128)()
        for f in faces:
            v=f['vertices'];queries.append((sum(p[0] for p in v)/len(v),sum(p[1] for p in v)/len(v)))
        xmin,ymin,xmax,ymax=min(v[0] for v in bb),min(v[1] for v in bb),max(v[2] for v in bb),max(v[3] for v in bb)
        queries.extend((rng.uniform(xmin,xmax),rng.uniform(ymin,ymax)) for _ in range(250));queries.extend((x,rng.uniform(ymin,ymax)) for x in b.index['cuts'] if xmin<=x<=xmax)
        checked=0;matched=0;edge=0;maxerr=0.;multi=0;hits=0
        for xx,yy in queries:
            qx,qy=round(xx*256),round(yy*256);x,y=qx/256,qy/256
            n=fn(c.byref(cb),qx,qy,buf,len(buf));require(n<=len(buf),'test output capacity exceeded');actual={v.face:(v.z/256,v.flags) for v in buf[:n]};require(len(actual)==n,'duplicate hit');expected={i:(z,flags) for i,z,flags in b.query(x,y)}
            if actual.keys()!=expected.keys():
                diff=actual.keys()^expected.keys();require(all(edge_distance(faces[i]['vertices'],x,y)<=.006 for i in diff),f'non-edge membership mismatch: bank {bank["bank"]}, {diff}');edge+=1
            else:matched+=1
            for i in actual.keys()&expected.keys():
                require(actual[i][1]==expected[i][1],'source flag mismatch');err=abs(actual[i][0]-expected[i][0]);require(err<1.,f'height deviation {err}');maxerr=max(maxerr,err);hits+=1
            checked+=1;multi+=n>1
            # Output truncation must preserve total count and not write through null.
            require(fn(c.byref(cb),qx,qy,None,0)==n,'zero-capacity count mismatch')
        reports.append(dict(bank=bank['bank'],queries=checked,exact_face_set_matches=matched,quantization_boundary_queries=edge,compared_hit_heights=hits,max_height_error_native_units=maxerr,multiple_hits=multi))
    return dict(revision=rev,banks=reports,arm_cycle_performance_verified=False,full_game_link_verified=False)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('rom',type=pathlib.Path);p.add_argument('library',type=pathlib.Path);p.add_argument('output',type=pathlib.Path);a=p.parse_args();a.output.write_text(json.dumps(verify(a.rom,a.library),indent=2)+'\n')
