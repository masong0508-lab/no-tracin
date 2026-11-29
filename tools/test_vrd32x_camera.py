#!/usr/bin/env python3
"""Compare production source camera ray with an independent full-map reference."""
import argparse,ctypes,json,math,re,subprocess,tempfile
from pathlib import Path
import numpy as np
from build_vrd32x_camera import extract_rows
from test_sh2_host_compare import routes

class V(ctypes.Structure):
    _fields_=[(n,ctypes.c_int) for n in ('x','y','z')]

def triangles(h,i):
    verts=extract_rows(h,'sh2_vertices',i);groups=extract_rows(h,'sh2_groups',i)
    block=re.search(rf'\bsh2_faces_{i}\[\] = \{{(.*?)\}};',h,re.S)[1]
    faces=[(list(map(int,ids.split(','))),int(n)) for ids,n in re.findall(r'\{\{([^}]+)\},(\d+),\d+,\d+\}',block)]
    out=[]
    for fs,fc,vs,vc,*rest,anim,motion in groups:
        if anim==255 or motion:continue
        for ids,n in faces[fs:fs+fc]:
            p=[verts[vs+j] for j in ids[:n]]
            if any(max(v[k] for v in p)<0 or min(v[k] for v in p)>=16384 for k in (0,2)):continue
            out.append(p[:3])
            if n==4:out.append([p[0],p[2],p[3]])
    return np.array(out,np.int64)

class Ref:
    def __init__(self,t):
        self.a=t[:,0];self.e1=t[:,1]-self.a;self.e2=t[:,2]-self.a;self.lo=t.min(1);self.hi=t.max(1)
    def hit(self,a,b):
        d=b-a;reach=int(max(abs(d)));assert 0<reach<=1024
        # Full-map AABB reference, independent of the generated cell index.
        ids=np.flatnonzero(((self.hi>=np.minimum(a,b))&(self.lo<=np.maximum(a,b))).all(1))
        if not len(ids):return 1024
        e1=self.e1[ids];e2=self.e2[ids];t=a-self.a[ids];p=np.cross(d,e2);det=np.sum(e1*p,1);nz=det!=0
        if not nz.any():return 1024
        e1=e1[nz];e2=e2[nz];t=t[nz];p=p[nz];det=det[nz].astype(float)
        u=np.sum(t*p,1)/det;q=np.cross(t,e1);v=np.sum(q*d,1)/det;hit=np.sum(e2*q,1)/det
        valid=(u>=-1e-12)&(v>=-1e-12)&(u+v<=1+1e-12)&(hit>0)&(hit<=1+1e-12)
        if not valid.any():return 1024
        return max(0,min(1023,math.floor(float(hit[valid].min())*1024+1e-9))-math.ceil(20*1024/reach))

def main():
    p=argparse.ArgumentParser();p.add_argument('--data',type=Path,required=True);p.add_argument('--src',type=Path,default=Path('src'));p.add_argument('--out',type=Path,required=True);a=p.parse_args();a.out.mkdir(exist_ok=True,parents=True)
    h=(a.data/'vrd32x_sh2_scene_data.h').read_text();report=[]
    with tempfile.TemporaryDirectory() as td:
        d=Path(td);(d/'gba.h').write_text((a.src/'gba.h').read_text().replace('target("arm"), ','').replace('target("arm")',''));(d/'vrd32x_sh2_scene.h').write_text((a.src/'vrd32x_sh2_scene.h').read_text());(d/'vrd32x_sh2_scene.c').write_text((a.src/'vrd32x_sh2_scene.c').read_text());(d/'vrd32x_timing.h').write_text((a.src/'vrd32x_timing.h').read_text());(d/'stub.c').write_text('''#include "vrd32x_sh2_scene.h"
Vec3 r_source_cache[R_SOURCE_MAX_VERTICES];
void r_source_static_prepare(const Sh2Vertex *v,Vec3 *c,s32 n){}
void r_source_prepare(const Vec3 *c,s32 n){}
u8 *r_source_indexed_face(const u16 *i,s32 n,u8 c,u32 h){return 0;}
s32 r_visible(s32 x,s32 z,s32 r){return 0;} s32 r_faces_free(void){return 0;}
void r_xform(s32 x,s32 y,s32 z,Vec3 *p){} void r_source_vertices_cam(const Sh2Vertex *v,Vec3 *c,s32 n){} void r_source_face_cam(const Vec3 *v,s32 n,u8 c,u32 h){}
''')
        subprocess.run(['cc','-O2','-fPIC','-shared','-DWITH_VRD_SH2_CAMERA','-I'+str(a.data.resolve()),str(d/'vrd32x_sh2_scene.c'),str(d/'stub.c'),'-o',str(d/'host.so')],check=True)
        lib=ctypes.CDLL(str(d/'host.so'));query=lib.vrd32x_sh2_camera_fraction;query.argtypes=[ctypes.c_int,ctypes.POINTER(V),ctypes.POINTER(V)];query.restype=ctypes.c_int
        for slot,pts in enumerate(routes(a.data)):
            ref=Ref(triangles(h,slot));row=dict(slot=slot,triangles=len(ref.a),rays=0,mismatches=0,max_error=0,shortened=0,forced_driver=0);bad=[]
            for j,pt in enumerate(pts):
                x,z,y,ux,uz=pt[:5];yaw=round(math.atan2(ux,uz)*1024/math.tau)&1023;si=round(math.sin(yaw*math.tau/1024)*16384);co=round(math.cos(yaw*math.tau/1024)*16384);origin=np.array([x,y+30,z],np.int64)
                for view,(back,height,sign) in enumerate([(168,74,-1),(270,110,-1),(210,440,-1),(400,110,1)]):
                    dest=np.array([x+sign*int(si*back/16384),y+height,z+sign*int(co*back/16384)],np.int64)
                    f=query(slot,ctypes.byref(V(*map(int,origin))),ctypes.byref(V(*map(int,dest))));expected=ref.hit(origin,dest);err=abs(f-expected)
                    row['rays']+=1;row['max_error']=max(row['max_error'],err);row['mismatches']+=err>1;row['shortened']+=f<1024;row['forced_driver']+=f<96
                    if err>1:bad.append([j,view,f,expected])
                    if slot==1 and j==43 and view==3:row['previously_occluded_bay_pose']={'fraction':f,'reference':expected}
            row['mismatch_examples']=bad[:10];report.append(row);print(row,flush=True)
    (a.out/'camera-reference.json').write_text(json.dumps(report,indent=2)+'\n')
    assert not any(r['mismatches'] for r in report),report
if __name__=='__main__':main()
