#!/usr/bin/env python3
"""Reproduce the owner-private post-intro USA start header, using the
same authenticated donor instruction fixture as test_rd_playable_start.
Does not modify the original ROM or the old intro/gate data.
"""
import argparse,json,sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tests'))
from test_rd_playable_start import native_starts
from build_rd_map_preview import rasterize

def generate(rom,data):
    rows=native_starts(rom,data)
    us=[r for r in rows if r['side']==1]
    maps=json.loads((data/'racedrivin_manifest.json').read_text())['maps']
    starts=json.loads((data/'racedrivin_start.json').read_text())['maps']
    marks=[]
    for m,s,r in zip(maps,starts,us):
        _,mark=rasterize(m,s,[(v+128)//256 for v in r['q8']]);marks.append(mark[0])
    header='/* USA player start: native 0x68a9e -> 0x6bebe, half-world precision. */\nstatic const s32 rd_playable_start_q8[3][4]={\n'
    header+=''.join('    {'+','.join(map(str,r['q8']+[r['heading']]))+'},\n' for r in us)+'};\n'
    header+='static const u8 rd_playable_start_marks[3][2]={'+','.join('{%d,%d}'%p for p in marks)+'};\n'
    return header,rows

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--rom',type=Path,required=True);p.add_argument('--data',type=Path,required=True);p.add_argument('--output',type=Path,required=True);p.add_argument('--trace',type=Path);a=p.parse_args()
    header,rows=generate(a.rom.read_bytes(),a.data);a.output.write_text(header)
    if a.trace:a.trace.write_text(json.dumps(rows,indent=2)+'\n')
    print('Generated 3 USA start poses and map markers from 6 native executions.')
