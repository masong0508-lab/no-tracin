#!/usr/bin/env python3
"""Host raster smoke for source scenery, player rest pose and moving traffic.

Uses production RD scene/traffic draw and raster functions. Only hardware DMA,
GBA palette and the inactive soft-body rest-pose branch are shimmed. This is
not an emulator, driving playthrough or GBA frame-rate measurement.
"""
import argparse, ctypes, json, math, re, shutil, subprocess, tempfile
from pathlib import Path

HOST=r'''
#include "gba.h"
#include "rd_surface.h"
#include "softbody.h"
u16 host_palette[256];
s32 vrd32x_study_slot(void){return -1;}
const u16 *vrd32x_sh2_colors(s32 slot,s32 *count){(void)slot;*count=0;return 0;}
void hspan(volatile u16 *p,s32 count,u32 value){while(count-->0)*p++=(u16)value;}
s32 sb_valid(const Car *c){(void)c;return 0;}
void sb_rd_project(const Car *c,const RdSkinVertex*v,s32 count,const s16 pivot[4][3]){(void)c;(void)v;(void)count;(void)pivot;__builtin_trap();}
static u32 guarded[240*160/4+8];
int capture(int slot,int x,int y,int z,int yaw,int view,int kind,unsigned char *image){
    static int ready=0,oldslot=-1;if(!ready){r_init();ready=1;}
    rd_current_slot=slot;rd_vehicle_kind=kind;rd_scene_enabled=1;rd_practice=0;
    if(slot!=oldslot){rd_traffic_begin(slot,1);oldslot=slot;}
    r_set_scene(SCENE_CITY);r_init_palette(THEME_DAY,RGB15(31,5,3));
    r_set_far(1500,1500,550,850);
    for(int i=0;i<4;i++)guarded[i]=guarded[240*160/4+4+i]=0xdecafbad;
    int back=view==0?126:view==1?203:135,height=view==0?53:view==1?83:56;
    int ang=view==2?(yaw+512)&1023:yaw;
    Camera cam={x-isin(ang)*back/16384,y+height,z-icos(ang)*back/16384,ang,iatan2(height-7,back)};
    Car player={0};player.x=x*256+128;player.y=y*256+128;player.z=z*256+128;player.heading=yaw*64;
    s32 pose[9];car_pose_axes(&player,pose);
    rd_traffic_step(slot,&player);
    r_begin((u16*)(guarded+4),&cam);rd_draw(slot,x,z);rd_player_draw(&player,pose);rd_traffic_draw(slot);
    int faces=640-r_faces_free();r_flush();
    for(int i=0;i<4;i++)if(guarded[i]!=0xdecafbad||guarded[240*160/4+4+i]!=0xdecafbad)return -1;
    const u8 *b=(const u8*)(guarded+4);
    for(int i=0;i<240*160;i++)image[i]=b[i];return faces;
}
'''

def compile_host(src,data,build):
    for p in src.iterdir():
        if p.suffix in ('.c','.h'):shutil.copyfile(p,build/p.name)
    p=build/'gba.h';s=p.read_text();s=re.sub(r'^#define IWRAM_CODE.*$','#define IWRAM_CODE',s,flags=re.M);s=re.sub(r'^#define EWRAM_BSS.*$','#define EWRAM_BSS',s,flags=re.M);s=re.sub(r'^#define PAL_BG.*$','extern u16 host_palette[256];\n#define PAL_BG host_palette',s,flags=re.M);p.write_text(s)
    p=build/'render.c';s=p.read_text();s=re.sub(r'(static void fill32\([^\n]*\)\n\{).*?\n\}',r'\1\n    volatile u32 *p=dst;while(words--)*p++=value;\n}',s,count=1,flags=re.S);s=re.sub(r'(static void copy16\([^\n]*\)\n\{).*?\n\}',r'\1\n    while(halfwords--)*dst++=*src++;\n}',s,count=1,flags=re.S);p.write_text(s)
    (build/'host.c').write_text(HOST)
    flags=['WITH_RD_SOURCE','WITH_RD_MODELS','WITH_RD_SCENE_RUNTIME','WITH_RD_FINE_GRID','WITH_RD_RENDER_METADATA','WITH_RD_SCALE_PRECISION','WITH_VRD_SH2_SCENE']
    path=build/'host.so';subprocess.run(['cc','-O2','-fPIC','-shared','-Wl,-z,defs','-I'+str(data.resolve()),*['-D'+x for x in flags],*[str(build/n) for n in ['host.c','render.c','rd_surface.c']],'-o',str(path)],check=True)
    lib=ctypes.CDLL(str(path));lib.capture.argtypes=[ctypes.c_int]*7+[ctypes.c_void_p];lib.capture.restype=ctypes.c_int;return lib


def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--data',type=Path,required=True);p.add_argument('--out',type=Path,required=True);a=p.parse_args()
    maps=json.loads((a.data/'racedrivin_manifest.json').read_text())['maps'];report=[]
    with tempfile.TemporaryDirectory() as td:
        lib=compile_host(Path('src'),a.data,Path(td));image=(ctypes.c_ubyte*(240*160))()
        for slot,m in enumerate(maps):
            row=dict(slot=slot,name=m['name'],views=0,blank=0,overflow=0,guard_errors=0,max_faces=0)
            for route in m['source_sections']:
                for i in range(0,len(route),3):
                    p=route[i];q=route[(i+1)%len(route)];origin=m['transform_origin']
                    x,y,z=[round(((p[k]+p[k+3])/2-origin[k])/2) for k in range(3)]
                    dx=q[0]+q[3]-p[0]-p[3];dz=q[2]+q[5]-p[2]-p[5];yaw=round(math.atan2(dx,dz)*1024/math.tau)&1023
                    for kind in range(3):
                        for view in range(3):
                            n=lib.capture(slot,x,y,z,yaw,view,kind,image)
                            row['views']+=1;row['guard_errors']+=n<0;row['overflow']+=n>=640;row['blank']+=len(set(image))<4;row['max_faces']=max(row['max_faces'],n)
            print(row,flush=True);report.append(row)
    a.out.write_text(json.dumps(report,indent=2)+'\n')
    assert all(not(r['guard_errors'] or r['overflow'] or r['blank']) for r in report)
if __name__=='__main__':main()
