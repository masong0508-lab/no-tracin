#!/usr/bin/env python3
"""Synthetic-clock consistency on the actual linked ROM, not hardware FPS."""
import os,sys,subprocess,concurrent.futures,json,re
from pathlib import Path
elf,rom,out=map(Path,sys.argv[1:4]);out.mkdir(exist_ok=True,parents=True)
sy={l.split()[2]:int(l.split()[0],16) for l in subprocess.check_output(['nm',str(elf)],text=True).splitlines() if len(l.split())==3}
exe=out/'probe';subprocess.run(['cc','-O3','-Wall','-Wextra','-Werror','tools/arm_checked_smoke.c','-o',str(exe)],check=True)
env=dict(os.environ,NT_TIMING_TEST='1',NT_HAS_MUSIC='1',NT_PRESENT=hex(sy['present']),NT_WORLD=hex(sy['world_draw']),NT_RD_MAP=hex(sy['rd_map']),NT_VRD_MAP=hex(sy['vrd32x_study_map']),NT_OPT=hex(sy['g_opt']),NT_RANGE=hex(sy['r_far']),NT_AIR_STATE=hex(sy['g_air_preview']),NT_GAME_STEP=hex(sy['game_step']))
args=[str(exe),str(rom),*[hex(sy[n]) for n in ('g_frames','g_race','g_car','g_track','g_tracks','__bss_end','__ewram_end','__stack_bottom','__stack_top')]]
# Every bank/course at default speed plus every style on representative
# course families, and normal/turbo/chill for one example from each.
cases=[(f,i,0,0) for f,n in [('circuit',11),('airborne',6)] for i in range(n)]
for f,i in [('circuit',0),('circuit',3),('circuit',8),('airborne',1)]:
    cases += [(f,i,style,0) for style in (1,2,3)]
    cases += [(f,i,1,speed) for speed in (1,2)]
cases += [('city',0,style,0) for style in range(4)]
if len(sys.argv)>4:cases=[(str(sys.argv[4]),int(sys.argv[5]),int(sys.argv[6]),int(sys.argv[7]))]
def run(c):
    f,i,style,speed=c;local=dict(env,NT_STYLE=str(style),NT_SPEED_TEST=str(speed));local.pop('NT_AIR_PREVIEW',None)
    if f=='airborne':local['NT_AIR_PREVIEW']='1'
    if f=='city':local['NT_CITY_TIMING']='1'
    r=subprocess.run([*args,str(i),'1'],env=local,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=120)
    name=f'{f}-{i}-style{style}-speed{speed}';(out/(name+'.log')).write_text(r.stdout)
    line=next((l for l in r.stdout.splitlines() if l.startswith('PASS TIMING')),r.stdout.splitlines()[-1]);print(name,r.returncode,line,flush=True)
    return dict(case=c,returncode=r.returncode,summary=line)
with concurrent.futures.ThreadPoolExecutor(max_workers=4) as e:rows=list(e.map(run,cases))
(out/'summary.json').write_text(json.dumps(rows,indent=2)+'\n');assert all(r['returncode']==0 for r in rows)
