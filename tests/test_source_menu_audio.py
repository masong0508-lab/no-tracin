"""Source-donor regression for the actual selection cue and FM patch index."""
import os
from pathlib import Path
import sys
import unittest
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools/music'))
import extract_source_music as music
sys.path.insert(0,str(ROOT/"tests"))
from rd_native_cpu import CPU

class SourceMenuAudio(unittest.TestCase):
    def test_menu_music_starts_in_automatic_mode(self):
        src=(ROOT/'src/main.c').read_text()
        self.assertIn('music_set_auto(1);',src[src.index('sound_init();'):src.index('title_screen(&t);')])
        self.assertIn('music_auto_cue(music_menu_cue(),1);',src[src.index('static __attribute__((noinline)) s32 mode_select'):])

    def donor(self):
        p=os.environ.get('VR32X_ROM')
        if not p:self.skipTest('private 32X ROM required')
        b=Path(p).read_bytes();self.assertEqual(music.sha(b),music.SHA);return b

    def test_menu_instruments_match_original_68000_index(self):
        rom=self.donor();events,_=music.decode(rom,0x81)
        # SUBQ.W #1 / BMI / MOVE.W #25 / ADDA.W / DBRA at $0312E8.
        # Run the original CPU code, stopping before the external YM bus call.
        for ch,index in [(1,1),(2,0),(3,1),(4,1),(5,2)]:
            cpu=CPU(rom);cpu.d[0]=index;cpu.a[1]=0x32dea
            # DBRA isn't in the existing RD core; execute the documented
            # loop's ADDA and exact DBRA low-word decrement independently.
            cpu.run(0x312e8,0x312f0 if index else 0x312f6)
            if index:
                while True:
                    cpu.step();self.assertEqual(cpu.pc,0x312f2)
                    self.assertEqual(cpu.fetch(),0x51c8)
                    disp=music.signed(cpu.fetch(),16);cpu.d[0]=(cpu.d[0]&0xffff0000)|((cpu.d[0]-1)&65535)
                    if cpu.d[0]&65535==65535:break
                    cpu.pc=0x312f4+disp
            pos=cpu.a[1]
            self.assertEqual(pos,0x32dea+index*25)
            patch=next(a[0] for _,c,k,a in events if c==ch and k=='instrument')
            self.assertEqual(patch,rom[pos:pos+25],f'selection cue FM channel {ch}')

    def test_vibrato_source_timer_and_menu_pitch_writes(self):
        rom=self.donor()
        # Independently run the ROM's exact delay/rate/delta accumulator
        # instructions, not a duplicate Python vibrato equation.
        for raw in (bytes([12,1,6,4]),bytes([8,1,1,2]),bytes([3,3,0xfc,6]),bytes([0,0,1,0])):
            cpu=CPU(rom);cpu.a[5]=0xff0200;cpu.write(cpu.a[5]+0xa,1,0x80)
            cpu.write(cpu.a[5]+0x14,4,0xff0300)
            for j,b in enumerate(raw):cpu.write(0xff0300+j,1,b)
            state=music.vibrato_init(raw)
            for j,v in enumerate(state[:4]):cpu.write(cpu.a[5]+0x18+j,1,v)
            for frame in range(400):
                cpu.push(0xff0400);cpu.run(0x30242,0xff0400,200)
                state=music.vibrato_step(raw,state)
                actual=tuple(cpu.read(cpu.a[5]+0x18+j,1) for j in range(4))+(music.signed(cpu.read(cpu.a[5]+0x1c,2),16),)
                self.assertEqual(state,actual,(raw,frame))
        events,meta=music.decode(rom,0x81)
        events,ticks=music.apply_source_tempo(events,meta)
        events=music.apply_vibrato(events,meta)
        self.assertGreater(meta['vibrato_frequency_writes'],100)
        self.assertTrue(any(k=='pitch' and ch==1 for _,ch,k,_ in events))
        self.assertTrue(any(k=='pitch' and ch==6 for _,ch,k,_ in events))
        self.assertNotIn('0xf0',{o for c in meta['channels'] for o in c['unsupported']})
