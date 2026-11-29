#!/usr/bin/env python3
"""Extract the native position initializer separately from gate coordinates.
Only the authenticated USA donor and existing 1/2 world transform are used.
"""
import argparse, hashlib, json, struct
from pathlib import Path
SHA='bd86c32fba134c64c9698d939b9d679ad93b77a2864019b63effad1be96002e5'

def extract(rom,data):
    assert hashlib.sha256(rom).hexdigest()==SHA, 'unsupported donor'
    maps=json.loads((data/'racedrivin_manifest.json').read_text())['maps']
    out=[]
    for i,offset in enumerate((0x73904,0x7738e,0x775cc)):
        vals=[]
        for j,address in enumerate((0xffc5cc,0xffc5ca,0xffc5c8,0xff32fc,0xff32fa,0xff32f8)):
            op,val,dest=struct.unpack_from('>HHI',rom,offset+j*8)
            assert op==0x33fc and dest==address
            vals.append(val if j%3!=1 or val<32768 else val-65536)
        assert vals[3:]==maps[i]['source_spawn_candidate']
        origin=maps[i]['transform_origin']; cv=lambda xyz:[(a-b+1)//2 for a,b in zip(xyz,origin)]
        out.append(dict(course=maps[i]['name'],loader_offset=offset,source_start=vals[:3],source_gate=vals[3:],start=cv(vals[:3]),gate=cv(vals[3:]),gate_q8=[(a-b)*128 for a,b in zip(vals[3:],origin)]))
    return out

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--rom',type=Path,required=True);p.add_argument('--data',type=Path,required=True);a=p.parse_args()
    out=extract(a.rom.read_bytes(),a.data)
    (a.data/'racedrivin_start.json').write_text(json.dumps(dict(rom_sha256=SHA,maps=out),indent=2)+'\n')
    rows=lambda key:',\n'.join('    {'+','.join(map(str,r[key]))+'}' for r in out)
    (a.data/'racedrivin_start_data.h').write_text('/* Private native loader positions; 1/2 world scale. */\nstatic const s16 rd_start_positions[3][3] = {\n'+rows('start')+'\n};\nstatic const s32 rd_gate_positions_q8[3][3] = {\n'+rows('gate_q8')+'\n};\n')
    print(json.dumps(out,indent=2))
if __name__=='__main__':main()
