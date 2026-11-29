#!/usr/bin/env python3
"""Read-only linked-ROM probe for the actual tabbed options and RD render modes.
Synthetic timer validation, NOT an accurate GBA performance benchmark."""
import os, re, subprocess, sys, tempfile, pathlib, concurrent.futures
elf,rom,out=map(pathlib.Path,sys.argv[1:4]);out=out.resolve();out.mkdir(parents=True,exist_ok=True)
sy={l.split()[2]:int(l.split()[0],16) for l in subprocess.check_output(['nm',str(elf)],text=True).splitlines() if len(l.split())==3}
with tempfile.TemporaryDirectory() as td:
    exe=pathlib.Path(td)/'probe';raw=pathlib.Path(td)/'raw.gba'
    subprocess.run(['llvm-objcopy','-O','binary',str(elf),str(raw)],check=True);assert raw.read_bytes()[192:]==rom.read_bytes()[192:]
    subprocess.run(['cc','-O3','-Wall','-Wextra','-Werror','tools/arm_checked_smoke.c','-o',str(exe)],check=True)
    env=dict(os.environ,NT_HAS_MUSIC='1',NT_PRESENT=hex(sy['present']),NT_WORLD=hex(sy['world_draw']),NT_RD_MAP=hex(sy['rd_map']),NT_VRD_MAP=hex(sy['vrd32x_study_map']),NT_OPT=hex(sy['g_opt']),NT_MOTION=hex(sy['car_motion_profile']),NT_RANGE=hex(sy['r_far']))
    args=[str(exe),str(rom),*[hex(sy[n]) for n in ('g_frames','g_race','g_car','g_track','g_tracks','__bss_end','__ewram_end','__stack_bottom','__stack_top')]]
    def run(case):
        style,index,mode=case;name=f'{mode}-style{style}-map{index}';en=dict(env,NT_STYLE=str(style),NT_DRIVE_CAPTURE=str(out/name),NT_OPTIONS_CAPTURE=str(out/(name+'-options.ppm')));en['NT_RD_BENCH_ONLY' if mode=='bench' else 'NT_TIMING_TEST']='1'
        r=subprocess.run(args+[str(index),'1'],env=en,text=True,capture_output=True,timeout=120);log=r.stdout+r.stderr;(out/(name+'.log')).write_text(log);assert r.returncode==0,log[-2200:];line=next(l for l in log.splitlines() if l.startswith('PASS RD BENCH' if mode=='bench' else 'PASS TIMING'));print(line,flush=True);return case,line
    cases=[(s,i,'bench') for s in (0,3) for i in (8,9,10)]+[(s,8,'timing') for s in (0,1,3)]
    with concurrent.futures.ThreadPoolExecutor(max_workers=3) as pool:result=dict(pool.map(run,cases))
    for i in (8,9,10):
        def value(s,k):return int(re.search(fr'\b{k}=(\d+)',result[s,i,'bench'])[1])
        assert value(0,'framebuffer_hash')!=value(3,'framebuffer_hash'),i
    def renders(s):return int(re.search(r'\brenders=(\d+)',result[s,8,'timing'])[1])
    assert renders(1)<renders(0),result
    print('PASS actual Options navigation, distinct source/remaster framebuffer on all three courses and fewer legacy frame flips in a simulated timer window')
