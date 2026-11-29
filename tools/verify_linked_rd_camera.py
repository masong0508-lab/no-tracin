#!/usr/bin/env python3
"""Run the linked ARM camera fraction query at the exact source-scene witness.
This validates instructions and geometry, not cycle-accurate timing or audio.
"""
import os, subprocess, sys, tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
C=r'''
#define main normal_main
#include "arm_checked_smoke.c"
#undef main
static U query(U fn,U x,U y,U z){
    const U a[3]={9258,12,11334};const U b[3]={x,y,z};
    for(U i=0;i<3;i++){write_mem(car_addr+4*i,a[i],4);write_mem(car_addr+12+4*i,b[i],4);}
    U ret=pc,ret_thumb=thumb;r[0]=1;r[1]=car_addr;r[2]=car_addr+12;r[14]=ret|ret_thumb;
    jump(fn,1);uint64_t start=ops;do{step();if(ops-start>1000000)die("camera fixture instruction budget",fn);}while(pc!=ret||thumb!=ret_thumb);
    printf("LINKED camera ray to (%u,%u,%u) clear=%u/1024, instructions=%" PRIu64 "\n",x,y,z,r[0],ops-start);
    if(ops-start>8000)die("camera ray exceeded 8000 instruction regression budget",fn);
    return r[0];
}
int main(int argc,char **argv){
    if(normal_main(argc,argv))return 1;
    U fn=envaddr("NT_CAMERA_RAY");if(!fn)die("missing camera symbol",0);
    if(query(fn,9384,56,11337)!=568)die("source obstruction not detected",0);
    if(query(fn,9384,120,11337)!=1024)die("raised eye incorrectly obstructed",0);
    if(query(fn,9200,100,11334)!=1024)die("unobstructed eye incorrectly clipped",0);
    puts("PASS linked camera geometry witness and clear views");return 0;
}
'''
elf,rom=map(Path,sys.argv[1:3]);sy={l.split()[2]:int(l.split()[0],16) for l in subprocess.check_output(['nm',str(elf)],text=True).splitlines() if len(l.split())==3}
with tempfile.TemporaryDirectory() as td:
    td=Path(td);p=td/'camera.c';p.write_text(C);exe=td/'probe'
    subprocess.run(['cc','-O3','-Wall','-Wextra','-Werror','-I'+str(ROOT/'tools'),str(p),'-o',str(exe)],check=True)
    env=dict(os.environ,NT_BOOT_ONLY='1',NT_CAMERA_RAY=hex(sy['rd_camera_fraction']))
    args=[str(exe),str(rom),*[hex(sy[n]) for n in ('g_frames','g_race','g_car','g_track','g_tracks','__bss_end','__ewram_end','__stack_bottom','__stack_top')],'9','1']
    subprocess.run(args,env=env,check=True)
