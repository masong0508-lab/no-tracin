#!/usr/bin/env python3
"""Drive the linked ROM through its menus and inspect PCM/DMA control.
Functional ARM probe, not physical audio or hardware FPS emulation.
"""
import os,re,subprocess,sys,tempfile
from pathlib import Path
elf,rom,idx=map(Path,sys.argv[1:4]);sy={l.split()[2]:int(l.split()[0],16) for l in subprocess.check_output(['nm',str(elf)],text=True).splitlines() if len(l.split())==3}
# Verify exact linked payload prior to running the controller test.
with tempfile.TemporaryDirectory() as td:
    raw=Path(td)/'raw.gba';exe=Path(td)/'probe'
    subprocess.run(['llvm-objcopy','-O','binary',str(elf),str(raw)],check=True)
    assert raw.read_bytes()[192:]==rom.read_bytes()[192:],'ELF/ROM mismatch'
    subprocess.run(['cc','-O3','-Wall','-Wextra','-Werror','tools/arm_checked_smoke.c','-o',str(exe)],check=True)
    title_off=int(re.search(r'\{157,(\d+),\d+\}',idx.read_text())[1]);env=dict(os.environ,NT_MENU_MUSIC_TEST='1',NT_MUSIC_PCM=hex(sy['source_music_pcm']),NT_MUSIC_SELECTED=hex(sy['selected']),NT_MUSIC_ACTIVE=hex(sy['active']),NT_MUSIC_REQUEST=hex(sy['auto_request']),NT_MUSIC_STARTED=hex(sy['started']),NT_TITLE_CUE_OFFSET=hex(title_off))
    if 'SOURCE_MENU_ARCADE_LOOP' in idx.read_text():
        select_off=int(re.search(r'\{160,(\d+),\d+\}',idx.read_text())[1]);env.update(NT_MENU_CUE='0xa0',NT_MENU_CUE_OFFSET=hex(select_off))
    if 'SOURCE_MENU_ARCADE_RIGHT_OFFSET' in idx.read_text():env['NT_MENU_RIGHT_OFFSET']=hex(int(re.search(r'#define SOURCE_MENU_ARCADE_RIGHT_OFFSET (\d+)',idx.read_text())[1]))
    args=[str(exe),str(rom),*[hex(sy[n]) for n in ('g_frames','g_race','g_car','g_track','g_tracks','__bss_end','__ewram_end','__stack_bottom','__stack_top')],'3','1']
    subprocess.run(args,env=env,check=True)
