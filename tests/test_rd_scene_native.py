#!/usr/bin/env python3
"""Direct donor execution for source material selection and traffic counter."""
import argparse,hashlib,json,struct
from pathlib import Path
from rd_native_cpu import CPU
SHA='bd86c32fba134c64c9698d939b9d679ad93b77a2864019b63effad1be96002e5'

import os, unittest

def main(rom_path,data):
    rom=rom_path.read_bytes();assert hashlib.sha256(rom).hexdigest()==SHA
    mat=json.loads((data/'racedrivin_materials.json').read_text());actors=json.loads((data/'racedrivin_scene_runtime.json').read_text());n=0
    for i in range(72):
        cpu=CPU(rom);cpu.a[6]=0xffe000;cpu.write(0xffdffe,2,i);cpu.run(0x6dd6e,0x6dd84)
        pattern=cpu.read(0xff2684,4);assert pattern==int.from_bytes(rom[0x402+i*4:0x406+i*4],'big');assert mat['patterns'][i]==[(pattern>>28)&15,(pattern>>24)&15];n+=cpu.count
    for i in range(12):
        t=struct.unpack_from('>BBBBhbbBBBBH',rom,0x4b136+14*i);assert list(t)==actors['traffic_records'][i]
        for speed in range(32):
            cpu=CPU(rom);cpu.a[2]=0xff26ac;cpu.write(cpu.a[2]+0x17,1,speed);cpu.write(cpu.a[2]+0x16,1,t[8]);cpu.write(cpu.a[2]+0x15,1,t[7]);cpu.run(0x6c294,0x6c2a6);assert cpu.read(cpu.a[2]+0x17,1)==speed+(t[7] if speed<t[8] else 0);n+=cpu.count
    print(f'PASS: 72 direct original fill-pattern selections, 384 native traffic speed-counter cases, 12 exact traffic records ({n} donor instructions).')

class NativeSceneTests(unittest.TestCase):
    @unittest.skipUnless(os.environ.get('RD_ROM') and os.environ.get('RD_DATA'),'owner ROM and generated data not supplied')
    def test_source_materials_and_traffic(self):
        main(Path(os.environ['RD_ROM']),Path(os.environ['RD_DATA']))

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--rom',required=True,type=Path);p.add_argument('--data',required=True,type=Path);a=p.parse_args();main(a.rom,a.data)
