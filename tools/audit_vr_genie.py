#!/usr/bin/env python3
"""Read-only audit of supplied US Genesis Game Genie ROM-word codes.
The verified donor is not modified or exported. Descriptions remain distinct
from decoded machine words and the No Tracin' gameplay adaptations.
"""
import argparse, hashlib, json, re
from pathlib import Path
try:
    from tools.patch_vr_response import ORIGINAL_SHA256, ROM_SIZE, checksum
except ModuleNotFoundError:
    from patch_vr_response import ORIGINAL_SHA256, ROM_SIZE, checksum
ALPHABET='ABCDEFGHJKLMNPRSTVWXYZ0123456789'

def decode(code):
    if not re.fullmatch(r'[A-HJ-NPR-TV-Z0-9]{4}-[A-HJ-NPR-TV-Z0-9]{4}',code):
        raise ValueError('invalid Genesis Game Genie code')
    a,b,c,d,e,f,g,h=(ALPHABET.index(x) for x in code.replace('-',''))
    value=(a<<3)|(b>>2)|((e&1)<<12)|((f&1)<<15)|((f>>1)<<8)|((g>>3)<<13)
    address=((b&3)<<14)|(c<<9)|((d&15)<<20)|((d>>4)<<8)|((e>>1)<<16)|((g&7)<<5)|h
    return address,value

def audit(rom,text):
    if len(rom)!=ROM_SIZE or hashlib.sha256(rom).hexdigest()!=ORIGINAL_SHA256:
        raise ValueError('unverified USA Genesis donor')
    if int.from_bytes(rom[0x18e:0x190],'big')!=checksum(rom):raise ValueError('donor checksum differs')
    count=int(re.search(r'^cheats\s*=\s*(\d+)\s*$',text,re.M).group(1))
    fields=re.findall(r'^cheat(\d+)_(desc|code|enable)\s*=\s*(.*?)\s*$',text,re.M)
    records={}
    for i,key,val in fields:
        row=records.setdefault(int(i),{})
        if key in row:raise ValueError('duplicate cheat field')
        row[key]=val
    if set(records)!=set(range(count)) or any(set(r)!={'desc','code','enable'} for r in records.values()):raise ValueError('incomplete cheat catalogue')
    rows=[]
    for i in range(count):
        r=records[i];code=json.loads(r['code']);address,value=decode(code)
        if address&1 or address+2>len(rom):raise ValueError('code is not an aligned in-ROM word')
        rows.append(dict(index=i,description=json.loads(r['desc']),code=code,address=f'0x{address:06X}',original=f'0x{int.from_bytes(rom[address:address+2],"big"):04X}',replacement=f'0x{value:04X}',implemented=i not in (0,27)))
    return dict(donor_sha256=ORIGINAL_SHA256,rows=rows,native_patches_applied=False,scope='US donor only; JP code is not applied to a US or GBA image')

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('rom',type=Path);p.add_argument('cheats',type=Path);p.add_argument('--out',type=Path,required=True);a=p.parse_args()
    report=audit(a.rom.read_bytes(),a.cheats.read_text());a.out.write_text(json.dumps(report,indent=2)+'\n');print(f'PASS {len(report["rows"])} aligned donor-word code decodes; original unchanged')
