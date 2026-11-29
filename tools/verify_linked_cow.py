#!/usr/bin/env python3
"""Verify real linked sound instructions at explicit cow-position fixtures.

Boot with the ordinary controller-only probe, then separately invoke the
linked sound function with controlled car-position/clock fixtures. This is
not a full driving playthrough or a hardware audio-output test.
"""
import os, subprocess, sys, tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
C=r'''
#define main normal_main
#include "arm_checked_smoke.c"
#undef main
typedef int16_t s16;
#include "rd_cow_placements.h"
static void call(U fn,U arg){
    U ret=pc, ret_thumb=thumb; r[0]=arg; r[14]=ret|ret_thumb;
    jump(fn|1,1); uint64_t start=ops;
    do{step();if(ops-start>1000000)die("sound fixture call budget",fn);}while(pc!=ret||thumb!=ret_thumb);
}
int main(int argc,char **argv){
    if(normal_main(argc,argv))return 1;
    U snd=envaddr("NT_SOUND_STEP"), silence=envaddr("NT_SOUND_SILENCE"), stop=envaddr("NT_MUSIC_STOP"), mode_fn=envaddr("NT_SOUND_MODE");
    U slot=envaddr("NT_RD_SLOT"), active=envaddr("NT_COW_ACTIVE"), latch=envaddr("NT_COW_LATCH"), begin=envaddr("NT_COW_STARTED"), pcm=envaddr("NT_COW_PCM");
    if(!snd||!silence||!stop||!mode_fn||!slot||!active||!latch||!begin||!pcm)die("missing cow fixture symbols",0);
    call(stop,0); call(silence,0); call(mode_fn,0);
    const s16 (*cows)[4]=rd_cow_placements;
    for(U i=0;i<6;i++){
        call(silence,0);write_mem(slot,cows[i][0],4);
        for(U j=0;j<3;j++)write_mem(car_addr+4*j,cows[i][j+1]*256,4);
        call(snd,car_addr);
        if(!readmem(active,1)||!(readmem(latch,1)&(1u<<i))||le(io+0xbc,4)!=pcm+32||le(io+0xc0,4)!=0x040000a0||le(io+0xc4,4)!=0xb6400004||le(io+0x82,2)!=0x0306)die("original cow DMA was not initialized",i);
        ticks+=15304u*1024u;call(snd,car_addr);
        if(readmem(active,1)||le(io+0xc4,4))die("cow DMA did not stop at sample end",i);
        call(snd,car_addr);if(readmem(active,1))die("cow repeated while stationary",i);
        printf("PASS LINKED_COW source_model_instance=%u course=%u PCM=%08x timer_duration=%u\n",i,cows[i][0],pcm,15304u*1024u);
    }
    call(silence,0);call(mode_fn,2);call(snd,car_addr);if(readmem(active,1))die("muted cow played",0);
    call(mode_fn,0);write_mem(slot,2,4);call(snd,car_addr);if(readmem(active,1))die("cow outside RD cow courses",0);
    puts("PASS linked original cow sample, all six placements, one-shot stop and mute; controlled fixtures, not audio emulation");return 0;
}
'''
elf,rom=map(Path,sys.argv[1:3]);sy={l.split()[2]:int(l.split()[0],16) for l in subprocess.check_output(['nm',str(elf)],text=True).splitlines() if len(l.split())==3}
with tempfile.TemporaryDirectory() as t:
    t=Path(t);p=t/'test.c';p.write_text(C);exe=t/'probe';subprocess.run(['cc','-O3','-Wall','-Wextra','-Werror','-I'+str(ROOT/'tools'),'-I'+str(ROOT/'PrivateBuildData'),str(p),'-o',str(exe)],check=True)
    symbols={'SOUND_STEP':'sound_step','SOUND_SILENCE':'sound_silence','MUSIC_STOP':'music_stop','SOUND_MODE':'sound_mode','RD_SLOT':'rd_current_slot','COW_ACTIVE':'cow_active','COW_LATCH':'cow_latched','COW_STARTED':'cow_started','COW_PCM':'rd_cow_pcm'}
    env=dict(os.environ,NT_BOOT_ONLY='1',**{'NT_'+k:hex(sy[v]) for k,v in symbols.items()})
    args=[str(exe),str(rom),*[hex(sy[n]) for n in ('g_frames','g_race','g_car','g_track','g_tracks','__bss_end','__ewram_end','__stack_bottom','__stack_top')],'8','1']
    subprocess.run(args,env=env,check=True)
