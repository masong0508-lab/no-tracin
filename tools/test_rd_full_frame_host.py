#!/usr/bin/env python3
"""Integrated host smoke, not mGBA. No original assets changed."""
import argparse, pathlib, re, subprocess, tempfile
ROOT=pathlib.Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser();p.add_argument('--data',type=pathlib.Path,required=True);a=p.parse_args()
with tempfile.TemporaryDirectory() as td:
    td=pathlib.Path(td);header=td/'gba_host.h';header.write_text((ROOT/'src/gba.h').read_text().replace('target("arm"), ',''))
    render=(ROOT/'src/render.c').read_text()
    render=re.sub(r'(static void fill32\([^\n]*\)\n\{).*?\n\}',r'\1\n    volatile u32 *p=dst;while(words--)*p++=value;\n}',render,count=1,flags=re.S)
    render=re.sub(r'(static void copy16\([^\n]*\)\n\{).*?\n\}',r'\1\n    while(halfwords--)*dst++=*src++;\n}',render,count=1,flags=re.S)
    (td/'render.c').write_text(render)
    flags=re.findall(r'-DWITH_\w+', (ROOT/'tools/build_sh2_gba_llvm.sh').read_text().split('FLAGS=')[1].splitlines()[0])
    subprocess.run(['python3',str(ROOT/'tools/build_vrd32x_vertical_bounds.py'),str(a.data/'vrd32x_sh2_scene_data.h'),str(td/'vrd32x_vertical_bounds.h')],check=True)
    subprocess.run(['python3',str(ROOT/'tools/build_rd_vertical_bounds.py'),str(a.data/'racedrivin_models.json'),str(td/'rd_vertical_bounds.h')],check=True)
    modules='world car hud fx sound game menu vr_cheats track race softbody props edit tune vrd32x_study vrd32x_sh2_scene vrd32x_race vrd32x_vehicle vrd32x_pit_crew rd_surface rd_classic'.split()
    exe=td/'probe';subprocess.run(['cc','-O2','-D_GNU_SOURCE','-ffunction-sections','-fdata-sections','-Wno-pointer-to-int-cast','-Wno-int-to-pointer-cast','-include',str(header),'-I'+str(ROOT/'src'),'-I'+str(a.data.resolve()),'-I'+str(td),*flags,'-Wl,--gc-sections',str(ROOT/'tests/rd_full_frame_host.c'),str(td/'render.c'),*[str(ROOT/'src'/f'{m}.c') for m in modules],'-o',str(exe)],check=True,timeout=60)
    subprocess.run([str(exe)],check=True,timeout=60)
