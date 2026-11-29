#!/usr/bin/env python3
"""Owner-private host rasterizer comparison; no hardware FPS claim."""
import argparse,ctypes,json,math,re,shutil,subprocess,tempfile
from pathlib import Path
import numpy as np
from PIL import Image,ImageDraw
from test_sh2_host_compare import routes

HOST=r'''
#include "gba.h"
#include "vrd32x_sh2_scene.h"
#include "vrd32x_vehicle.h"
u16 host_palette[256]; static int slot;
s32 vrd32x_study_slot(void){return slot;}
void hspan(volatile u16 *p,s32 count,u32 value){while(count-->0)*p++=(u16)value;}
static u32 buf[240*160/4];
int capture(int course,int x,int y,int z,int yaw,int tick,int view,int paint,unsigned char *rgb){
    slot=course;static int ready=0;if(!ready){r_init();ready=1;}
    r_set_scene(course==0?SCENE_FOREST:course==1?SCENE_BAY:course==2?SCENE_MOUNTAINS:course==3?SCENE_HIGHLAND:SCENE_DESERT);
    r_init_palette(THEME_DAY,paint);
    static const int farmax[]={1900,1600,1650,1800,2400};
    r_set_far(farmax[slot],farmax[slot],550,850);vrd32x_sh2_set_tick(tick);
    int si=isin(yaw),co=icos(yaw),back=view==0?168:view==1?270:view==2?210:400;
    int height=view==0?74:view==1?110:view==2?440:110;
    Camera cam={x-si*back/16384,y+height,z-co*back/16384,yaw,iatan2(height-18,back)};
    if(view==3){cam.x=x+si*back/16384;cam.z=z+co*back/16384;cam.yaw=(yaw+512)&1023;}
    r_begin((u16*)buf,&cam);
    s32 m[9]={co,0,-si,0,16384,0,si,0,co};
    vrd32x_vehicle_draw(slot,x,y,z,m,-1,0);
    // Draw four source color rows in separate lanes for stress coverage.
    for(int i=0;i<7;i++){
        int lat=(i&1)?40:-40, ahead=110+100*(i/2);
        int rx=x+(lat*co+ahead*si)/16384,rz=z+(-lat*si+ahead*co)/16384;
        vrd32x_vehicle_draw(slot,rx,y,rz,m,i,back+ahead);
    }
    vrd32x_sh2_draw(slot,x,z);int n=640-r_faces_free();r_flush();
    const u8 *b=(const u8*)buf;
    for(int i=0;i<240*160;i++){u16 c=host_palette[b[i]];rgb[3*i]=(c&31)*255/31;rgb[3*i+1]=((c>>5)&31)*255/31;rgb[3*i+2]=((c>>10)&31)*255/31;}
    return n;
}
'''

def compile_host(src,data,d,old=None,camera_guard=False,source_background=False,race_garage=False,native_scale=False,fractional_poses=False):
    d.mkdir();names=['gba.h','sintab.h','vrd32x_study.h','vrd32x_sh2_scene.h','vrd32x_sh2_scene.c','vrd32x_vehicle.h','vrd32x_vehicle.c','render.c']
    for name in names:
        f=old/name if old and (old/name).exists() else src/name
        shutil.copyfile(f,d/name)
    for name in ['vrd32x_sh2_scene_data.h','vrd32x_vehicle_data.h']:
        f=old/name if old and (old/name).exists() else data/name
        shutil.copyfile(f,d/name)
    p=d/'gba.h';s=p.read_text();s=re.sub(r'^#define IWRAM_CODE.*$','#define IWRAM_CODE',s,flags=re.M);s=re.sub(r'^#define EWRAM_BSS.*$','#define EWRAM_BSS',s,flags=re.M);s=re.sub(r'^#define PAL_BG.*$','extern u16 host_palette[256];\n#define PAL_BG host_palette',s,flags=re.M);p.write_text(s)
    p=d/'render.c';s=p.read_text();s=re.sub(r'(static void fill32\([^\n]*\)\n\{).*?\n\}',r'\1\n    volatile u32 *p=dst;while(words--)*p++=value;\n}',s,count=1,flags=re.S);s=re.sub(r'(static void copy16\([^\n]*\)\n\{).*?\n\}',r'\1\n    while(halfwords--)*dst++=*src++;\n}',s,count=1,flags=re.S);p.write_text(s)
    host=HOST
    extra=[]
    if camera_guard:
        extra=['-DWITH_VRD_SH2_CAMERA','-I'+str(data.resolve())]
        host=host.replace('    r_begin((u16*)buf,&cam);',"""    int hide=0;
    Vec3 a={x,y+30,z},eye={cam.x,cam.y,cam.z};
    int f=vrd32x_sh2_camera_fraction(course,&a,&eye);
    if(f<96){cam.x=a.x;cam.y=a.y;cam.z=a.z;cam.yaw=yaw;cam.pitch=0;hide=1;}
    else if(f<1024){
        cam.x=a.x+(eye.x-a.x)*f/1024;cam.y=a.y+(eye.y-a.y)*f/1024;cam.z=a.z+(eye.z-a.z)*f/1024;
        int dx=x-cam.x,dz=z-cam.z;cam.yaw=iatan2(dx,dz);cam.pitch=iatan2(cam.y-y-18,isqrt(dx*dx+dz*dz));
    }
    r_begin((u16*)buf,&cam);""").replace('    vrd32x_vehicle_draw(slot,x,y,z,m,-1,0);','    if(!hide)vrd32x_vehicle_draw(slot,x,y,z,m,-1,0);')
    if source_background:
        shutil.copyfile(data/'vrd32x_background_data.h',d/'vrd32x_background_data.h')
        extra+=['-DWITH_VRD_SH2_BACKGROUND']
    if race_garage:
        for name in ['vrd32x_stunt_vehicle_data.h','vrd32x_race_vehicle_data.h']:
            shutil.copyfile(data/name,d/name)
        extra+=['-DWITH_VRD_STUNT_GARAGE','-DWITH_VRD_RACE_GARAGE']
        if native_scale:
            shutil.copyfile(data/'vrd32x_native_scale_data.h',d/'vrd32x_native_scale_data.h')
            extra+=['-DWITH_VRD_NATIVE_SCALE']
            host=host.replace('int height=view==0?74:view==1?110:view==2?440:110;', 'int height=view==0?37:view==1?55:view==2?220:55;back/=2;').replace('y+30,z','y+11,z').replace('height-18','height-6').replace('cam.y-y-18','cam.y-y-6')
        # Exercise the full source model banks and actual animated axle path.
        host=host.replace('vrd32x_vehicle_draw(slot,x,y,z,m,-1,0);',
            'vrd32x_vehicle_draw_animated(slot,x,y,z,m,-1,0,(tick%101)-50,(s32)vrd32x_wheels_advance(0,g_vrd_race_vehicle,(tick%200)*71));')
        if native_scale: host=host.replace('vrd32x_wheels_advance(0,g_vrd_race_vehicle,','vrd32x_race_wheels_advance(0,g_vrd_race_vehicle,')
        host+='\nvoid select_class(int kind){g_vrd_race_vehicle=kind;}\n'
    if fractional_poses:
        if not (native_scale and race_garage):raise ValueError('fractional poses require the native race models')
        host=host.replace('vrd32x_vehicle_draw_animated(slot,x,y,z,m,-1,0,',
            'vrd32x_vehicle_draw_animated_q8(slot,x*256+(tick&255),y*256+((tick*31)&255),z*256+((tick*17)&255),m,-1,0,')
        host=host.replace('vrd32x_vehicle_draw(slot,rx,y,rz,m,i,back+ahead);',
            'vrd32x_vehicle_draw_animated_q8(slot,rx*256,y*256+((tick*31)&255),rz*256,m,i,back+ahead,0,0);')
    (d/'host.c').write_text(host)
    subprocess.run(['cc','-O2','-fPIC','-shared','-DWITH_VRD_SH2_SCENE','-DWITH_VRD_SH2_VEHICLES',*extra,*[str(d/n) for n in ['host.c','render.c','vrd32x_sh2_scene.c','vrd32x_vehicle.c']],'-o',str(d/'host.so')],check=True)
    lib=ctypes.CDLL(str(d/'host.so'));lib.capture.argtypes=[ctypes.c_int]*8+[ctypes.c_void_p];lib.capture.restype=ctypes.c_int;return lib

def capture(lib,slot,pt,tick,view,paint=31|(5<<5)|(3<<10)):
    x,z,y,ux,uz=pt[:5];yaw=round(math.atan2(ux,uz)*1024/math.tau)&1023
    img=np.zeros((160,240,3),np.uint8);n=lib.capture(slot,x,y,z,yaw,tick,view,paint,img.ctypes.data);return n,img

def main():
    p=argparse.ArgumentParser();p.add_argument('--old',type=Path,required=True);p.add_argument('--data',type=Path,required=True);p.add_argument('--src',type=Path,default=Path('src'));p.add_argument('--out',type=Path,required=True);a=p.parse_args();a.out.mkdir(exist_ok=True,parents=True)
    report=[];preview=Image.new('RGB',(960,5*344),'#202020');draw=ImageDraw.Draw(preview)
    with tempfile.TemporaryDirectory() as td:
        d=Path(td);old=compile_host(a.src,a.data,d/'old',a.old);new=compile_host(a.src,a.data,d/'new');
        for slot,pts in enumerate(routes(a.data)):
            count=diff=blank=overflow=0;maxfaces=0; low_color_views=[]; reserve_hits=0
            for j,pt in enumerate(pts):
                for view in range(4):
                    n0,img0=capture(old,slot,pt,j*7,view);n1,img1=capture(new,slot,pt,j*7,view)
                    count+=1;diff+=int(n0!=n1 or not np.array_equal(img0,img1));maxfaces=max(maxfaces,n1);overflow+=n1>=640
                    colors=len(np.unique(img1[:,:,0].astype(np.uint32)*65536+img1[:,:,1].astype(np.uint32)*256+img1[:,:,2]))
                    if colors<4:
                        blank+=1;low_color_views.append(dict(route_node=j,view=view,colors=colors,pose=pt[:5]));Image.fromarray(img1).save(a.out/f'low-color-{slot}-{j}-{view}.png')
                    reserve_hits+=n1>=560
            row=dict(slot=slot,views=count,different_frames=diff,blank=blank,overflow=overflow,max_queued_faces=maxfaces,reserve_hits=reserve_hits,low_color_views=low_color_views);report.append(row);print(row,flush=True)
            # First route point, front/back views of imported Formula model.
            draw.text((8,slot*344+4),['Big Forest','Bay Bridge','Acropolis','Highland','Sand Park'][slot]+' — original Formula geometry (host rasterizer)',fill='white')
            for k,v in enumerate([0,3]):
                _,im=capture(new,slot,pts[0],0,v);preview.paste(Image.fromarray(im).resize((480,320),Image.Resampling.NEAREST),(k*480,slot*344+22))
        assert all(not(r['different_frames'] or r['overflow']) for r in report),report
    (a.out/'vehicle-render-comparison.json').write_text(json.dumps(report,indent=2)+'\n');preview.save(a.out/'Original_Formula_Models_Preview.png')

if __name__=='__main__':main()
