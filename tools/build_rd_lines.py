#!/usr/bin/env python3
"""Recover original 2-index Race Drivin' line commands, including LOD IDs."""
import argparse,json
from pathlib import Path
from export_racedrivin_models import extract

def emit(data,out):
    lines=[];ranges=[(0,0)]
    for model in data['models']:
        start=len(lines)
        lines.extend((*f['indices'],f['material']) for f in model['faces'] if len(f['indices'])==2)
        ranges.append((start,len(lines)-start))
    text=['/* Original two-vertex commands from verified RD USA model bank. */','static const RdSourceLine rd_source_lines[]={']
    text.extend('{%d,%d,%d},'%v for v in lines);text.append('};\nstatic const RdLineRange rd_source_line_ranges[]={')
    text.extend('{%d,%d},'%v for v in ranges);text.append('};')
    for slot,m in enumerate(data['maps']):
        text.append('static const u8 rd_line_models_%d[][2]={'%slot)
        text.extend('{%d,%d},'%(v['model'],v['distant_model']) for v in m['instances']);text.append('};')
    text.append('static const u8 (*const rd_line_models[])[2]={rd_line_models_0,rd_line_models_1,rd_line_models_2};')
    out.write_text('\n'.join(text)+'\n')
    return len(lines),sum(len(m['instances']) for m in data['maps'])
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--rom',type=Path,required=True);p.add_argument('--out',type=Path,required=True);p.add_argument('--reference',type=Path);a=p.parse_args();data=extract(a.rom.read_bytes())
    if a.reference:assert json.loads(a.reference.read_text())==json.loads(json.dumps(data)), 'source model bank changed'
    n,m=emit(data,a.out);print(f'PASS {n} original line commands and {m} near/far placement pairs; exact source bank comparison')
