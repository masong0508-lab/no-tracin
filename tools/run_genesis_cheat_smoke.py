#!/usr/bin/env python3
"""Check the real menu and configured race through ARMv4T controller input."""
import argparse,concurrent.futures,json,os,pathlib,subprocess,tempfile
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--rom',type=pathlib.Path,required=True);p.add_argument('--elf',type=pathlib.Path,required=True);p.add_argument('--output',type=pathlib.Path,required=True);a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True)
sy={l.split()[2]:int(l.split()[0],16) for l in subprocess.check_output(['nm',str(a.elf)],text=True).splitlines() if len(l.split())==3}
with tempfile.TemporaryDirectory() as td:
    raw=pathlib.Path(td)/'raw.gba';subprocess.run(['llvm-objcopy','-O','binary',str(a.elf),str(raw)],check=True);assert raw.read_bytes()[192:]==a.rom.read_bytes()[192:]
    exe=pathlib.Path(td)/'probe';subprocess.run(['cc','-O3','-Wall','-Wextra','-Werror','tools/arm_checked_smoke.c','-o',str(exe)],check=True)
    env=dict(os.environ,NT_CHEAT_TEST='1',NT_CHEAT_UNLOCK=hex(sy['vr_cheat_unlocked']),NT_CHEAT_SELECTION=hex(sy['vr_cheat_selection']),NT_CHEAT_RUN=hex(sy['vr_cheat_run']),NT_CHEAT_POWER=hex(sy['car_power']),NT_PRESENT=hex(sy['present']))
    args=[hex(sy[x]) for x in ('g_frames','g_race','g_car','g_track','g_tracks','__bss_end','__ewram_end','__stack_bottom','__stack_top')]
    def run(case):
        index,free=case;local=dict(env)
        if free:local['NT_FREE']='1'
        proc=subprocess.run([str(exe),str(a.rom),*args,str(index),'1'],env=local,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=120)
        (a.output/f'map-{index}-free-{int(free)}.log').write_text(proc.stdout)
        summary=proc.stdout.splitlines()[-1];print(summary,flush=True);assert proc.returncode==0,proc.stdout[-3000:];return dict(map=index,free=free,summary=summary)
    with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:rows=list(pool.map(run,[(0,False),(3,False),(8,False),(0,True)]))
    (a.output/'summary.json').write_text(json.dumps(rows,indent=2)+'\n')
