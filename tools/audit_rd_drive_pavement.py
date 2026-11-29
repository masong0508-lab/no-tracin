#!/usr/bin/env python3
"""Audit actual RD road pixels from representative chase views in both directions.
Uses the host rasterizer with CPU copies replacing hardware DMA. Does not
measure GBA FPS, establish exact original artwork, or drive a full lap.
"""
import argparse, pathlib, re, subprocess, tempfile
ROOT=pathlib.Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--data',type=pathlib.Path,required=True);a=p.parse_args();data=a.data.resolve()
with tempfile.TemporaryDirectory() as td:
    td=pathlib.Path(td)
    (td/'gba_host.h').write_text((ROOT/'src/gba.h').read_text().replace('target("arm"), ',''))
    render=(ROOT/'src/render.c').read_text()
    render=re.sub(r'(static void fill32\([^\n]*\)\n\{).*?\n\}',r'\1\n    volatile u32 *p=dst;while(words--)*p++=value;\n}',render,count=1,flags=re.S)
    render=re.sub(r'(static void copy16\([^\n]*\)\n\{).*?\n\}',r'\1\n    while(halfwords--)*dst++=*src++;\n}',render,count=1,flags=re.S)
    (td/'render_host.c').write_text(render)
    subprocess.run(['python3',str(ROOT/'tools/build_rd_vertical_bounds.py'),str(data/'racedrivin_models.json'),str(td/'rd_vertical_bounds.h')],check=True)
    flags='RD_SOURCE RD_MODELS RD_SCENE_RUNTIME RD_DRAW_GROUPS RD_PITCH_CULL RD_SCALE_PRECISION RD_ROAD_PRECISION RD_RENDER_METADATA RD_COVER_INDEX PRESENTATION VRD_SH2_SCENE'.split()
    exe=td/'audit'
    subprocess.run(['cc','-O2','-D_GNU_SOURCE','-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-Wno-pointer-to-int-cast','-include',str(td/'gba_host.h'),'-I'+str(ROOT/'src'),'-I'+str(data),'-I'+str(td),*('-DWITH_'+f for f in flags),str(ROOT/'tests/rd_drive_pavement_host.c'),'-lm','-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
