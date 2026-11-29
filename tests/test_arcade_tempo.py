"""Tempo scales command timestamps, never chip pitch/sample clocks."""
import math, struct, subprocess, tempfile, unittest, sys
from pathlib import Path
import numpy as np
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools/music'))
from course_select_vgm import align_loop

class ArcadeTempo(unittest.TestCase):
 def test_aligned_source_loop_at_genesis_pulse(self):
  n,start=align_loop(3085542,3048192,27,25)
  self.assertEqual((n,start),(1061424,12848))
  self.assertLessEqual(abs((n-start)/16384-64),16/16384)
 def test_render_scales_waits_but_held_note_pitch_is_unchanged(self):
  # One sustained periodic sample, with register writes before and after the
  # wait. The accelerated render must be an exact prefix of the normal render:
  # any resampling, sample clock or pitch change fails this test.
  header=bytearray(0xc0);header[:4]=b'Vgm '
  def put(off,v):struct.pack_into('<I',header,off,v)
  put(8,0x161);put(0x34,0x8c);put(0x88,0x407a1200);put(0x18,44100)
  rom=bytearray(256);rom[:12]=bytes([0,0,32,0,0,255,224,0,0xf0,0,0xff,0])
  rom[32:64]=bytes(round(110*math.sin(2*math.pi*i/32))%256 for i in range(32))
  data=bytearray(b'\x67\x66\x89'+struct.pack('<III',264,256,0)+rom)
  def reg(r,d):data.extend([0xb5,2,r,0xb5,0,d])
  data.extend([0xb5,1,0]);reg(1,0);reg(2,0);reg(3,0x10);reg(5,1);reg(4,128)
  # many tiny waits expose per-command rounding drift
  data.extend(bytes([0x70])*44100);reg(4,0);data.append(0x66)
  put(4,len(header)+len(data)-4)
  with tempfile.TemporaryDirectory() as d:
   d=Path(d);src=d/'test.vgm';src.write_bytes(header+data);exe=d/'render'
   subprocess.run(['cc','-O2','-Wall','-Wextra','-Werror',str(ROOT/'tools/music/multipcm_select.c'),'-lm','-o',str(exe)],check=True)
   normal=d/'normal';fast=d/'fast'
   base=subprocess.check_output([str(exe),str(src),str(normal)],text=True)
   sped=subprocess.check_output([str(exe),str(src),str(fast),'27','25'],text=True)
   n=normal.read_bytes();f=fast.read_bytes()
   self.assertEqual(len(n),44100*8000000//(224*44100)*8)
   self.assertEqual(len(f),44100*8000000*25//(224*44100*27)*8)
   self.assertEqual(f,n[:len(f)]);self.assertGreater(np.max(np.abs(np.frombuffer(f,dtype='<f4'))),.01)
   self.assertIn('keys=1/0',base);self.assertIn('keys=1/0',sped)
   # A +4-semitone transposition changes sample pitch, not wait scheduling.
   transposed=d/'transposed'
   subprocess.run([str(exe),str(src),str(transposed),'27','25','4'],check=True,capture_output=True)
   pitched=transposed.read_bytes()
   self.assertEqual(len(pitched),len(f))
   def fundamental(raw):
    signal=np.frombuffer(raw,dtype='<f4').reshape(-1,2)[4000:,0]
    return np.argmax(abs(np.fft.rfft(signal*np.hanning(len(signal)))))*8000000/224/len(signal)
   self.assertAlmostEqual(fundamental(pitched)/fundamental(f),2**(4/12),delta=.003)
   unchanged=d/'unchanged'
   subprocess.run([str(exe),str(src),str(unchanged),'27','25','0'],check=True,capture_output=True)
   self.assertEqual(unchanged.read_bytes(),f)
   for ratio in [('0','1'),('27','0'),('junk','25'),('1','1000')]:
    self.assertNotEqual(subprocess.run([str(exe),str(src),str(fast),*ratio],capture_output=True).returncode,0)
 def test_retime_replaces_only_final_arcade_cue(self):
  from course_select_vgm import replace_arcade_cue
  old=b'\x02'*64+b'\0'*32768+b'\x03'*80+b'\0'*32768
  idx='/* private */\n#define SOURCE_MUSIC_COUNT 2\nstatic const MusicTrack source_music_tracks[] = {\n{159,0,64},\n{160,32832,80},\n};\n#define SOURCE_MENU_GENESIS_LOOP 16\n#define SOURCE_MENU_ARCADE_LOOP 32\n'
  bank,new=replace_arcade_cue(old,idx,b'\x04'*64,16)
  self.assertEqual(bank[:32832],old[:32832]);self.assertEqual(bank[32832:],b'\x04'*64+b'\0'*32768)
  self.assertEqual(new,idx.replace('{160,32832,80}','{160,32832,64}').replace('ARCADE_LOOP 32','ARCADE_LOOP 16'))
  with self.assertRaises(ValueError):replace_arcade_cue(old+b'x',idx,b'\x04'*64,16)
  with self.assertRaises(ValueError):replace_arcade_cue(old,idx,b'\x04'*64,3)
