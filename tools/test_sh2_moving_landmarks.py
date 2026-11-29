#!/usr/bin/env python3
"""Owner-private source-backed motion and C rasterizer checks; not emulation."""
import argparse,ctypes,hashlib,json,math,struct,tempfile,subprocess
from pathlib import Path
import numpy as np
from PIL import Image,ImageDraw
from test_sh2_host_compare import compile_harness,routes
from build_vrd32x_sh2_scene import build_scene,ROM_SHA256
FAR=(1900,1600,1650,1800,2400)
VIEWS=((168,74,44),(270,122,92),(210,452,422),(-4,30,0))

def shot(lib,slot,p,view,tick,far=None):
    x,z,y,ux,uz=p[:5]; back,height,drop=VIEWS[view]
    yaw=round(math.atan2(ux,uz)*1024/math.tau)%1024
    pitch=round(math.atan2(drop,max(1,back))*1024/math.tau)
    a=np.empty((160,240,3),np.uint8)
    n=lib.capture(slot,x-round(ux*back/16384),y+height,z-round(uz*back/16384),yaw,pitch,x,z,far or FAR[slot],tick,a.ctypes.data)
    return n,a

def probe_motion(src,data,rom,manifest,d):
    # Compile production moving_vertices with identity world->camera transform.
    # The independent Python reference uses the original donor's raw coordinates
    # and exact fixed-point sine words; do not trust screenshots alone.
    source=(src/'vrd32x_sh2_scene.c').read_text()
    extra='''
void r_xform(s32 x,s32 y,s32 z,Vec3 *v){v->x=x;v->y=y;v->z=z;}
s32 r_visible(s32 x,s32 z,s32 r){return 1;}
s32 r_faces_free(void){return 640;}
void r_source_vertices_cam(const Sh2Vertex *v,Vec3 *cv,s32 n){}
void r_source_face_cam(const Vec3 *cv,s32 n,u8 c,u32 h){}
__attribute__((visibility("default"))) int motion_probe(int slot,int id,unsigned tick,int *out){
    for(int i=0;i<sh2_group_counts[slot];i++){
        const Sh2Group *g=&sh2_groups[slot][i];if(g->motion!=id)continue;
        Vec3 p[300];vrd32x_sh2_set_tick(tick);moving_vertices(sh2_vertices[slot]+g->vertex_start,p,g->vertex_count,&sh2_motion[slot][id-1]);
        for(int j=0;j<g->vertex_count;j++){out[j*3]=p[j].x;out[j*3+1]=p[j].y;out[j*3+2]=p[j].z;}
        out[900]=g->x;out[901]=g->z;out[902]=g->radius;
        return g->vertex_count;
    }return 0;
}
__attribute__((visibility("default"))) int angle_probe(int kind,unsigned tick){
    vrd32x_sh2_set_tick(tick);
    return motion_angle(kind,source_tick);
}
'''
    p=d/'probe.c';p.write_text(source+extra)
    # Strip ARM-only declaration attributes in header (runtime code unchanged).
    import re
    for f in ['gba.h','vrd32x_sh2_scene.h']:
        t=(src/f).read_text();t=re.sub(r'^#define IWRAM_CODE.*$', '#define IWRAM_CODE',t,flags=re.M);(d/f).write_text(t)
    out=d/'probe.so'
    subprocess.run(['cc','-O2','-fPIC','-shared','-fvisibility=hidden',
                    '-ffunction-sections','-fdata-sections','-Wl,--gc-sections',
                    '-fsanitize=undefined','-fno-sanitize-recover=undefined',
                    '-I'+str(src),'-I'+str(data),str(p),'-o',str(out)],check=True)
    lib=ctypes.CDLL(str(out));lib.motion_probe.argtypes=[ctypes.c_int,ctypes.c_int,ctypes.c_uint,ctypes.c_void_p];lib.angle_probe.argtypes=[ctypes.c_int,ctypes.c_uint]
    sine=struct.unpack_from('>4096h',rom,0x25b84);quarter=struct.unpack_from('>257h',rom,0x130000)
    def trig(a):return sine[(a&8190)//2]/16384
    def swing(a):
        q,i=divmod(a&1023,256)
        return [quarter[i],quarter[256-i],-quarter[i],-quarter[256-i]][q]
    # Source code fingerprints checked directly against the verified cartridge.
    witnesses = (
        (0x3872, 4, '92f5f6e04e256864c80ba3ae2484d2c110f4426c913e57a9ab79c6800e983bb8'),
        (0x389c, 6, '0251f5d2460da80033d34b7e46312ace17ef9eca172ddf5d2157115877da143a'),
        (0x3988, 6, '8d1ef907310383e0b7edd1928e442e5f4445e0ede39b8dc271c1c6aa662179aa'),
        (0x3abe, 6, 'f0a2079193c0f166339f964e5e1285086962ac78e59086e637c7505fa4309c2c'),
        (0x3ada, 4, '15ee340c926ecdfe098bec6af874f7da6a3008c5c1667d1a7edff5d095330317'),
    )
    for offset, length, expected_digest in witnesses:
        actual_digest = hashlib.sha256(rom[offset:offset+length]).hexdigest()
        if actual_digest != expected_digest:
            raise AssertionError((hex(offset), actual_digest, expected_digest))
    report=[]
    for slot in (0,1,3):
        scene=build_scene(rom,slot,manifest['slots'][slot]['min_raw_plane_height'],animated=True)
        for id,(i,(kind,pivot,parent)) in enumerate(scene['motions'].items(),1):
            role,faces=scene['groups'][i];verts=np.array(list(dict.fromkeys(p for f in faces for p in f['points'])),dtype=np.float64)
            x,y,z=verts.T; n=len(x);raw=np.zeros(903,np.int32);prev=None;distinct=set();error=0.;worst_bound=0.;period={1:8192,2:256,3:4096,4:2048}[kind]
            pc,ps=trig(parent+2048),trig(parent)
            for step in range(period):
                tick=step*3; a={1:step*3&8191,2:swing(step*12)*4,3:step*30&8191,4:step*60&8191}[kind]
                assert lib.angle_probe(kind,tick)==a
                assert lib.angle_probe(kind,tick+1)==a
                assert lib.angle_probe(kind,tick+2)==a
                c,s=trig(a+2048),trig(a)
                if kind==4: wx,wy,wz=x*c-z*s,y,x*s+z*c
                else:
                    rx,ry=x*c+y*s,y*c-x*s
                    wx,wy,wz=rx*pc-z*ps,ry,rx*ps+z*pc
                ideal=(np.stack([wx,wy,wz],axis=1)+np.array(pivot))/128
                got=lib.motion_probe(slot,id,tick,raw.ctypes.data);assert got==n
                p=raw[:3*n].reshape(n,3)
                error=max(error,float(np.max(np.abs(p-ideal))))
                worst_bound=max(worst_bound,float(np.max(np.hypot(p[:,0]-raw[900],p[:,2]-raw[901])-raw[902])))
                distinct.add(hashlib.sha256(p.tobytes()).digest())
            assert error<=0.52,(role,error)
            assert worst_bound<=0,(role,worst_bound)
            report.append(dict(slot=slot,role=role,unique_local_vertices=n,source_update_states=period,distinct_rounded_poses=len(distinct),max_world_coordinate_error=error,max_outside_bound=worst_bound))
            print(report[-1],flush=True)
    return report

def main():
    p=argparse.ArgumentParser()
    p.add_argument('--package',type=Path,required=True)
    p.add_argument('--old',type=Path)
    p.add_argument('--motion-only',action='store_true',help='Check source landmark motion without a historical raster comparison')
    p.add_argument('--rom',type=Path,required=True)
    p.add_argument('--out',type=Path,required=True)
    a=p.parse_args()
    if not a.motion_only and a.old is None:
        p.error('--old is required for the historical raster comparison')
    a.package=a.package.resolve()
    a.out.mkdir(exist_ok=True,parents=True)
    src=a.package/'Source/src'
    if not src.is_dir():
        src=a.package/'src'
    data=a.package/'PrivateBuildData';rom=a.rom.read_bytes();assert hashlib.sha256(rom).hexdigest()==ROM_SHA256;manifest=json.loads((data/'study-manifest.json').read_text())
    with tempfile.TemporaryDirectory() as td:
        d=Path(td);(d/'probe').mkdir();motion=probe_motion(src,data,rom,manifest,d/'probe')
        if a.motion_only:
            (a.out/'moving-landmark-motion.json').write_text(json.dumps(motion,indent=2)+'\n')
            return
        a.old=a.old.resolve()
        old=compile_harness(a.old/'Source/src',a.old/'PrivateBuildData',d/'old',True);new=compile_harness(src,data,d/'new',True)
        report=[];previews=[]; names=['Big Forest','Bay Bridge','Acropolis','Highland','Sand Park'];
        # At each original route node exercise every camera at 3 distinct times.
        # All multiples of 36 preserve the same original gate frame, isolating
        # landmark motion from previously implemented gantry animation.
        times=(0,144,1368)
        for slot,pts in enumerate(routes(data)):
            cap=blank=maximum=changed=unchanged_course_diffs=0;best=None;maxdiff=0;old_diffs=0
            for index,pt in enumerate(pts):
                for view in range(4):
                    n0,f0=shot(new,slot,pt,view,0)
                    nold,fold=shot(old,slot,pt,view,0)
                    diff=int(np.count_nonzero(np.any(fold!=f0,axis=2)));old_diffs+=diff>0
                    if slot in (2,4):unchanged_course_diffs+=diff>0
                    for tick in times:
                        n,f=(n0,f0) if tick==0 else shot(new,slot,pt,view,tick)
                        cap+=n>=560;maximum=max(maximum,n);blank+=int(f.min()==f.max())
                        if tick:
                            delta=int(np.count_nonzero(np.any(f!=f0,axis=2)));changed+=delta>0
                            if delta>maxdiff:maxdiff=delta;best=(index,view,tick)
                            if slot in (2,4):unchanged_course_diffs+=delta>0
            assert not cap and not blank,(slot,cap,blank)
            assert not unchanged_course_diffs,(slot,unchanged_course_diffs)
            report.append(dict(course=names[slot],nodes=len(pts),camera_views=4,phases=len(times),rendered_views=4*len(pts)*len(times),max_queued=maximum,cap_hits=cap,blank_frames=blank,old_phase0_changed_views=old_diffs,moving_phase_changed_views=changed,largest_phase_changed_pixels=maxdiff,best_route_camera_phase=best))
            if best:
                i,v,t=best;previews.append((names[slot],i,v,[shot(new,slot,pts[i],v,j)[1] for j in (0,72,144,1368)]))
            print(report[-1],flush=True)
        out={'motion':motion,'raster':report,'comparison_note':'Original gate phase fixed at 0. Host C rasterizer; not a GBA emulator.'};(a.out/'moving-landmark-validation.json').write_text(json.dumps(out,indent=2))
        im=Image.new('RGB',(960,182*len(previews)),'#171717');dr=ImageDraw.Draw(im)
        for k,(name,i,v,frames) in enumerate(previews):
            dr.text((5,k*182+3),f'{name}: source landmark motion, route node {i}, camera {v} (host rasterizer)',fill='white')
            for j,f in enumerate(frames):im.paste(Image.fromarray(f),(j*240,k*182+22))
        im.save(a.out/'Original_Moving_Landmarks_Preview.png')
if __name__=='__main__':main()
