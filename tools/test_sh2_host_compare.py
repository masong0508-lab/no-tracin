#!/usr/bin/env python3
"""Compare actual C rasterizers with only DMA/palette shims. Not a GBA emulator."""
import argparse, ctypes, hashlib, json, math, re, shutil, subprocess, tempfile
from pathlib import Path
import numpy as np
from PIL import Image,ImageDraw

HOST='''#include "gba.h"
#include "vrd32x_sh2_scene.h"
u16 host_palette[256];
static int slot;
unsigned long host_transforms;
s32 vrd32x_study_slot(void){return slot;}
void hspan(volatile u16 *p,s32 count,u32 value){while(count-->0)*p++=(u16)value;}
static u32 buf32[240*160/4];
#define buf ((u16*)buf32)
int capture(int course,int x,int y,int z,int yaw,int pitch,int fx,int fz,int far,int tick,unsigned char *rgb){
    slot=course;static int started=0;if(!started){r_init();started=1;}
    r_set_scene(course==0?SCENE_FOREST:course==1?SCENE_BAY:course==2?SCENE_MOUNTAINS:course==3?SCENE_HIGHLAND:SCENE_DESERT);
    r_init_palette(THEME_DAY,RGB15(31,5,3));r_set_far(far,far,550,850);
    SET_TICK
    Camera c={x,y,z,yaw,pitch};r_begin(buf,&c);host_transforms=0;vrd32x_sh2_draw(slot,fx,fz);int n=640-r_faces_free();r_flush();
    const u8 *b=(const u8*)buf;for(int i=0;i<240*160;i++){u16 v=host_palette[b[i]];rgb[i*3]=(v&31)*255/31;rgb[i*3+1]=((v>>5)&31)*255/31;rgb[i*3+2]=((v>>10)&31)*255/31;}return n;
}
unsigned long transforms(void){return host_transforms;}
'''

def compile_harness(src,data,build,indexed):
    build.mkdir(parents=True,exist_ok=True)
    for f in ['gba.h','sintab.h','vrd32x_study.h','vrd32x_sh2_scene.h','vrd32x_sh2_scene.c','render.c']:
        shutil.copyfile(src/f,build/f)
    h=build/'gba.h';s=h.read_text();s=re.sub(r'^#define IWRAM_CODE.*$', '#define IWRAM_CODE',s,flags=re.M);s=re.sub(r'^#define EWRAM_BSS.*$', '#define EWRAM_BSS',s,flags=re.M);s=re.sub(r'^#define PAL_BG.*$', 'extern u16 host_palette[256];\n#define PAL_BG host_palette',s,flags=re.M);h.write_text(s)
    p=build/'render.c';s=p.read_text();s=re.sub(r'(static void fill32\([^\n]*\)\n\{).*?\n\}',r'\1\n    volatile u32 *p=dst; while(words--) *p++=value;\n}',s,count=1,flags=re.S);s=re.sub(r'(static void copy16\([^\n]*\)\n\{).*?\n\}',r'\1\n    while(halfwords--) *dst++=*src++;\n}',s,count=1,flags=re.S)
    s='extern unsigned long host_transforms;\n'+s
    needle='for(s32 i=0;i<count;i++)to_camera(v[i].x,v[i].y,v[i].z,&cv[i]);' if indexed else 'Vec3 cv[MAXV];s32 near=32767,far=-32768;'
    assert needle in s
    s=s.replace(needle,('host_transforms+=count; ' if indexed else 'host_transforms+=n; ')+needle)
    p.write_text(s);(build/'host.c').write_text(HOST.replace('SET_TICK','vrd32x_sh2_set_tick(tick);' if indexed else '(void)tick;'))
    out=build/'host.so';subprocess.run(['cc','-shared','-fPIC','-O2','-DWITH_VRD_SH2_SCENE','-I'+str(data.resolve()),str(build/'render.c'),str(build/'vrd32x_sh2_scene.c'),str(build/'host.c'),'-o',str(out)],check=True)
    lib=ctypes.CDLL(str(out.resolve()));lib.capture.argtypes=[ctypes.c_int]*10+[ctypes.c_void_p];lib.capture.restype=ctypes.c_int;lib.transforms.restype=ctypes.c_ulong;return lib

def routes(data):
    t=(data/'vrd32x_study_tracks.h').read_text()
    for slot in range(5):
        block=re.search(r'vrd_study_'+str(slot)+r'_pts\[\d+\] = \{(.*?)\n\};',t,re.S).group(1)
        yield [[int(x) for x in row.split(',')] for row in re.findall(r'\{([^}]+)\}',block)]

def capture(lib,slot,pt,far=1500,tick=0):
    x,z,y,ux,uz=pt[:5];yaw=round(math.atan2(ux,uz)*1024/math.tau)%1024
    a=np.zeros((160,240,3),np.uint8)
    n=lib.capture(slot,x-round(ux*168/16384),y+74,z-round(uz*168/16384),yaw,round(math.atan2(44,168)*1024/math.tau),x,z,far,tick,a.ctypes.data)
    return n,lib.transforms(),a

def main():
    p=argparse.ArgumentParser();p.add_argument('--old',type=Path,required=True);p.add_argument('--new',type=Path,required=True);p.add_argument('--out',type=Path,required=True);a=p.parse_args();a.out.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory() as td:
        d=Path(td);old=compile_harness(a.old/'Source/src',a.old/'PrivateBuildData',d/'old',False);new=compile_harness(a.new/'Source/src',a.new/'PrivateBuildData',d/'new',True)
        reports=[];gate_images=[]
        for slot,pts in enumerate(routes(a.new/'PrivateBuildData')):
            mismatch=changed=oldtx=newtx=oldmax=newmax=cap=blank=phase_changed=worst=0;best=None
            for i,pt in enumerate(pts):
                n0,t0,r0=capture(old,slot,pt);n1,t1,r1=capture(new,slot,pt);diff=int(np.count_nonzero(np.any(r0!=r1,axis=2)));mismatch+=diff>0;changed+=diff;worst=max(worst,diff);oldtx+=t0;newtx+=t1;oldmax=max(oldmax,n0);newmax=max(newmax,n1)
                cap+=n1>=560;blank+=len(np.unique(r1[:,:,0].astype(np.uint32)*65536+r1[:,:,1].astype(np.uint32)*256+r1[:,:,2]))<4
                for tick in (4,12,20):
                    n,t,r=capture(new,slot,pt,tick=tick);cap+=n>=560;blank+=len(np.unique(r[:,:,0].astype(np.uint32)*65536+r[:,:,1].astype(np.uint32)*256+r[:,:,2]))<4
                    delta=int(np.count_nonzero(np.any(r!=r1,axis=2)));phase_changed+=delta>0
                    if best is None or delta>best[0]:best=(delta,i)
            assert not cap and not blank,(slot,cap,blank)
            i=best[1];frames=[capture(new,slot,pts[i],tick=4*j)[2] for j in range(6)];gate_images.append(frames)
            reports.append(dict(slot=slot,route_nodes=len(pts),phase0_different_frames=mismatch,phase0_changed_pixels=changed,phase0_worst_changed_pixels=worst,old_vertex_transforms=oldtx,new_vertex_transforms=newtx,transform_reduction_percent=round(100*(1-newtx/oldtx),2),old_max_queued=oldmax,new_max_queued=newmax,additional_animation_views=len(pts)*3,animation_visible_changes=phase_changed,cap_hits=cap,blank=blank,best_animation_route_node=i,distinct_animation_frames=len({hashlib.sha256(f.tobytes()).hexdigest() for f in frames})))
            print(reports[-1],flush=True)
        (a.out/'indexed-host-comparison.json').write_text(json.dumps(reports,indent=2))
        names=['Big Forest','Bay Bridge','Acropolis','Highland','Sand Park'];im=Image.new('RGB',(240*6,182*5),'#181818');draw=ImageDraw.Draw(im)
        for i,frames in enumerate(gate_images):
            draw.text((5,i*182+3),names[i]+' — actual source animation frames 0 to 5 (host rasterizer)',fill='white')
            for j,f in enumerate(frames):im.paste(Image.fromarray(f),(j*240,i*182+22))
        im.save(a.out/'Original_Gate_Animation_Preview.png')
if __name__=='__main__':main()
