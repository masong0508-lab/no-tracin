#!/usr/bin/env python3
"""Run the actual linked ROM under a narrow checked ARMv4T instruction probe.

This is not cycle-accurate hardware/PPU emulation. It checks the actual
binary's control flow, stack region, immediate DMA and memory accesses, and
controller-driven menu/race transitions. Never use its timings as GBA FPS.
"""
import argparse, concurrent.futures, hashlib, json, os, pathlib, re, subprocess, tempfile
ROOT=pathlib.Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--rom',type=pathlib.Path,required=True);p.add_argument('--elf',type=pathlib.Path,required=True)
p.add_argument('--output',type=pathlib.Path,required=True);p.add_argument('--maps',type=int,nargs='+',default=list(range(3,11)))
p.add_argument('--drive-frames',type=int,default=210);p.add_argument('--jobs',type=int,default=2)
p.add_argument('--source-clock',action='store_true',help='verify native 20Hz clock at compiled function boundaries');p.add_argument('--pit',action='store_true',help='select pit intro in source course selector');p.add_argument('--crew-class',type=int,choices=range(3),default=0);p.add_argument('--free',action='store_true');p.add_argument('--wide',action='store_true');p.add_argument('--expect-pit',type=int,choices=range(2));p.add_argument('--boot-only',action='store_true');p.add_argument('--pause',action='store_true');p.add_argument('--preview-only',action='store_true');p.add_argument('--sram-in',type=pathlib.Path);p.add_argument('--sram-out',type=pathlib.Path);p.add_argument('--expect-motion',type=int,choices=range(3));p.add_argument('--expect-stack-failure',action='store_true');a=p.parse_args()
a.output.mkdir(parents=True,exist_ok=True)
sy={line.split()[2]:int(line.split()[0],16) for line in subprocess.check_output(['nm',str(a.elf)],text=True).splitlines() if len(line.split())==3}
# Check that the ELF-derived ROM payload and actual test cartridge agree. The
# GBA header is finalized after objcopy; ignore that 192-byte header only.
with tempfile.TemporaryDirectory() as td:
    td=pathlib.Path(td);raw=td/'raw.gba';exe=td/'probe'
    subprocess.run(['llvm-objcopy','-O','binary',str(a.elf),str(raw)],check=True)
    assert raw.read_bytes()[192:]==a.rom.read_bytes()[192:],'ELF and ROM do not match'
    subprocess.run(['cc','-O3','-Wall','-Wextra','-Werror',str(ROOT/'tools/arm_checked_smoke.c'),'-o',str(exe)],check=True)
    env=dict(os.environ,NT_PRESENT=hex(sy['present']),NT_WORLD=hex(sy['world_draw']),NT_RD_MAP=hex(sy['rd_map']),NT_VRD_MAP=hex(sy['vrd32x_study_map']),NT_OPT=hex(sy['g_opt']),NT_MOTION=hex(sy['car_motion_profile']))
    if 'source_music_pcm' in sy:env['NT_HAS_MUSIC']='1'
    env['NT_RANGE']=hex(sy['r_far'])
    if env.get('NT_RD_NATIVE_START'):env['NT_RD_RESET']=hex(sy['car_rd_reset'])
    if a.source_clock:
        env['NT_SOURCE_CLOCK']=hex(sy['vrd32x_sh2_set_tick']);env['NT_SOURCE_CLOCK_STORAGE']=hex(sy['source_tick'])
    if a.pit:
        env['NT_PIT']='1';env['NT_PIT_POSES']=hex(sy['source_pit_poses'])
        if 'vrd32x_pit_crew_draw' in sy:
            env['NT_CREW']=hex(sy['vrd32x_pit_crew_draw']);env['NT_CREW_FACE']=hex(sy['r_source_indexed_face']);env['NT_EXACT_PIT']=hex(sy['pit_exact_poses']);env['NT_CREW_PALETTE']=hex(sy['pit_palette_slots']);env['NT_CREW_CLASS']=str(a.crew_class)
    if a.free:env['NT_FREE']='1'
    if a.wide:env['NT_WIDE']='1'
    if a.expect_pit is not None:env['NT_EXPECT_PIT']=str(a.expect_pit)
    if a.boot_only:env['NT_BOOT_ONLY']='1'
    if a.pause:env['NT_PAUSE']='1'
    else:env.pop('NT_PAUSE',None)
    if a.preview_only:env['NT_PREVIEW_ONLY']='1'
    else:env.pop('NT_PREVIEW_ONLY',None)
    if a.sram_in:env['NT_SRAM_IN']=str(a.sram_in.resolve())
    if a.sram_out:
        assert len(a.maps)==1, 'one writer per SRAM file'
        env['NT_SRAM_OUT']=str(a.sram_out.resolve())
    if a.expect_motion is not None:env['NT_EXPECT_MOTION']=str(a.expect_motion)
    addresses=[sy[name] for name in ('g_frames','g_race','g_car','g_track','g_tracks','__bss_end','__ewram_end')]+[sy.get('__stack_bottom',sy['__bss_end']),sy.get('__stack_top',0x03007f00)]
    def run(index):
        localenv=dict(env)
        if 'NT_CREW' in localenv:localenv['NT_CREW_CAPTURE']=str((a.output/f'map-{index}').resolve())
        result=subprocess.run([str(exe),str(a.rom),*[hex(v) for v in addresses],str(index),str(a.drive_frames)],env=localenv,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=120)
        (a.output/f'arm-map-{index}.log').write_text(result.stdout)
        if a.expect_stack_failure:
            assert result.returncode==2 and 'system stack crossed reserved boundary' in result.stdout,result.stdout
            return dict(map=index,expected_failure=True,detail=result.stdout.splitlines()[-1])
        assert result.returncode==0,result.stdout
        if a.expect_pit is not None:assert f'PASS SAVED_PIT_BOOT pit={a.expect_pit}' in result.stdout,result.stdout
        if a.boot_only:
            print(result.stdout,flush=True);return dict(map=index,boot=True)
        summary=next(l for l in result.stdout.splitlines() if l.startswith('PASS PREVIEW map=' if a.preview_only else 'PASS ROM map='));preview=next(l for l in result.stdout.splitlines() if l.startswith('PASS map preview'))
        fields=lambda line:{k:int(v) for k,v in re.findall(r'([a-z_]+)=(-?\d+)(?:\s|$)',line)}
        row=fields(summary);row.update(preview=fields(preview),pause_reentry='PASS LIVE_SWITCH_RESTART' in result.stdout)
        if a.pause:assert row['pause_reentry'],result.stdout
        if a.pit:
            assert 'PASS PIT_INTRO' in result.stdout,result.stdout
            if 'NT_CREW' in env:
                crew=next(l for l in result.stdout.splitlines() if l.startswith('PASS ORIGINAL_CREW'))
                row['crew']=fields(crew);print(crew,flush=True)
        if a.source_clock:
            clock=next(l for l in result.stdout.splitlines() if l.startswith('PASS SOURCE_CLOCK'))
            row['source_clock']=fields(clock);print(clock,flush=True)
        if a.expect_motion is not None:assert f'PASS SAVED_MOTION_BOOT motion={a.expect_motion}' in result.stdout,result.stdout
        print(summary,flush=True);print(preview,flush=True)
        return row
    with concurrent.futures.ThreadPoolExecutor(max_workers=a.jobs) as pool:rows=list(pool.map(run,a.maps))
    (a.output/'summary.json').write_text(json.dumps(dict(rom_sha256=hashlib.sha256(a.rom.read_bytes()).hexdigest(),functional_arm_probe=True,cycle_accurate=False,expected_saved_motion=a.expect_motion,rows=rows),indent=2)+'\n')
    print(f'PASS {len(rows)} controller-driven ARM binary checks',flush=True)
