#!/usr/bin/env python3
"""Extract the source Genesis bitmap material pattern bank and CRAM colors.

Source 68000 code at $6DD72/$6E992/$74332 multiplies material by four,
loads a long from $402 and places the packed fill pattern at $FF2684.
$73CB0/$73D84 load CRAM banks from $522. The gameplay bitmap tile-map
setup at $73B72 uses palette 0 for its tile numbers, and the gameplay setup
at $6989E explicitly selects source palette 0 for CRAM bank 0. Course HUD
palette 3 differs by track; we do not claim to clone the Genesis HUD.
"""
import argparse,hashlib,json,struct
from pathlib import Path
from import_racedrivin_roads import SHA

def convert(w):
    return sum((((w>>shift)&7)*31+3)//7<<pos for shift,pos in ((1,0),(5,5),(9,10)))

def generate(rom,data):
    assert hashlib.sha256(rom).hexdigest()==SHA
    patterns=[]
    for i in range(72):
        raw=rom[0x402+i*4:0x406+i*4];assert len(raw)==4 and len(set(raw))==1
        patterns.append((raw[0]>>4,raw[0]&15))
    raw_colors=struct.unpack_from('>16H',rom,0x522);rgb=[convert(w) for w in raw_colors]
    assert all((w&~0xeee)==0 for w in raw_colors)
    blends=[];pairs=[]
    for a,b in patterns:
        blend=sum((((rgb[a]>>k)&31)+((rgb[b]>>k)&31)+1)//2<<k for k in (0,5,10));blends.append(blend)
        pair=(176+a)|((176+b)<<8);pairs.append(pair|(pair<<16))
    def array(name,typ,values):return 'static const '+typ+' '+name+'[]={'+','.join(hex(v) for v in values)+'};\n'
    (data/'racedrivin_materials.h').write_text('/* Donor-private original polygon fill patterns and CRAM bank 0. */\n'+array('rd_material_cram','u16',rgb)+array('rd_material_blend','u16',blends)+array('rd_material_pair','u32',pairs))
    (data/'racedrivin_materials.json').write_text(json.dumps(dict(source_sha256=SHA,pattern_offset=hex(0x402),palette_offset=hex(0x522),patterns=patterns,raw_cram=raw_colors,gba_rgb555=rgb,material_count=72,source_bitmap_palette_bank=0,limitations='GBA 2-pixel span rounding, projection and source background selection differ from Genesis. Native HUD palette and time-varying events not replicated.'),indent=2)+'\n')
    print('PASS: all 72 source fill patterns repeat exactly over each 32-bit native word; 16 source palette entries')
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--data',type=Path,required=True);a=p.parse_args();generate(a.rom.read_bytes(),a.data)
