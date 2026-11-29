#!/usr/bin/env python3
"""Controller-driven optional Airborne mode smoke, actual linked ARM binary."""
import argparse,concurrent.futures,os,pathlib,subprocess,tempfile,json
p=argparse.ArgumentParser();p.add_argument('--rom',type=pathlib.Path,required=True);p.add_argument('--elf',type=pathlib.Path,required=True);p.add_argument('--output',type=pathlib.Path,required=True);p.add_argument('--banks',type=int,nargs='+',default=list(range(6)));p.add_argument('--free',action='store_true');p.add_argument('--require-landing',action='store_true');p.add_argument('--preset-by-bank',action='store_true');p.add_argument('--jobs',type=int,default=3);p.add_argument('--benchmark-only',action='store_true');p.add_argument('--preset',type=int,choices=range(6));a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True)
sy={l.split()[2]:int(l.split()[0],16) for l in subprocess.check_output(['nm',str(a.elf)],text=True).splitlines() if len(l.split())==3}
with tempfile.TemporaryDirectory() as d:
    raw=pathlib.Path(d)/'raw.gba';subprocess.run(['llvm-objcopy','-O','binary',str(a.elf),str(raw)],check=True);assert raw.read_bytes()[192:]==a.rom.read_bytes()[192:],'ELF and ROM mismatch'
    exe=pathlib.Path(d)/'probe';subprocess.run(['cc','-O3','-Wall','-Wextra','-Werror','tools/arm_checked_smoke.c','-o',str(exe)],check=True)
    env=dict(os.environ,NT_AIR_PREVIEW='1',NT_AIR_STATE=hex(sy['g_air_preview']),NT_AIR_CAPTURE=str((a.output/'flight').resolve()),NT_PRESENT=hex(sy['present']),NT_RANGE=hex(sy['r_far']))
    if 'source_music_pcm' in sy:env['NT_HAS_MUSIC']='1'
    if a.free:env['NT_FREE']='1'
    if a.require_landing:env['NT_AIR_REQUIRE_LANDING']='1'
    if a.benchmark_only:env['NT_AIR_BENCH_ONLY']='1'
    if a.preset is not None:env['NT_AIR_PRESET']=str(a.preset)
    env['NT_OPT']=hex(sy['g_opt'])
    addresses=[sy[name] for name in ('g_frames','g_race','g_car','g_track','g_tracks','__bss_end','__ewram_end','__stack_bottom','__stack_top')]
    def run(i):
        local=dict(env)
        if a.preset_by_bank:local['NT_AIR_PRESET']=str(i)
        r=subprocess.run([str(exe),str(a.rom),*[hex(x) for x in addresses],str(i),'1'],env=local,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=120)
        (a.output/f'bank-{i}.log').write_text(r.stdout)
        line=r.stdout.splitlines()[-1];print(i,line,flush=True);return dict(bank=i,returncode=r.returncode,summary=line)
    with concurrent.futures.ThreadPoolExecutor(max_workers=a.jobs) as e:rows=list(e.map(run,a.banks))
    (a.output/'summary.json').write_text(json.dumps(rows,indent=2)+'\n');assert all(r['returncode']==0 for r in rows),rows
