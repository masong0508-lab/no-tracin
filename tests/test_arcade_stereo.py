import sys, unittest
from pathlib import Path
import numpy as np
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools/music'))
from arcade_stereo import spatial_mix, stereo_pcm, append_right
import arcade_stereo
from course_select_vgm import RATE, GUARD

class ArcadeStereo(unittest.TestCase):
 def test_stereo_spatial_effect_retains_direct_pan_and_has_decay(self):
  x=np.zeros((RATE,2));x[100,0]=.5
  wet=spatial_mix(x,0)
  self.assertEqual(wet.shape,x.shape)
  self.assertAlmostEqual(wet[100,0],.5)
  self.assertEqual(wet[100,1],0)
  self.assertGreater(np.max(np.abs(wet[101:,1])),.001)
  self.assertLess(np.max(np.abs(wet[101:])),.12)
  self.assertEqual(np.count_nonzero(wet[-RATE//4:]),0)
 def test_stereo_resampling_keeps_pitch_duration_and_pan(self):
  t=np.arange(35715)*224/8000000
  x=np.column_stack([.6*np.sin(2*np.pi*440*t),.15*np.sin(2*np.pi*660*t)])
  pcm,offset,_=stereo_pcm(x,44100,44100,1,1,False)
  self.assertEqual(pcm.shape,(RATE,2));self.assertEqual(offset,0)
  for i,hz in enumerate((440,660)):
   self.assertEqual(np.argmax(np.abs(np.fft.rfft(pcm[:,i].astype(float)))),hz)
  self.assertGreater(np.std(pcm[:,0]),2.5*np.std(pcm[:,1]))
 def test_append_right_preserves_other_cues(self):
  old=b'X'*64+bytes(GUARD)+b'Y'*80+bytes(GUARD)
  idx='/* private */\n#define SOURCE_MUSIC_COUNT 2\nstatic const MusicTrack source_music_tracks[] = {\n{159,0,64},\n{160,32832,80},\n};\n#define SOURCE_MENU_GENESIS_LOOP 16\n#define SOURCE_MENU_ARCADE_LOOP 32\n'
  pcm=np.column_stack((np.full(64,3,dtype=np.int8),np.full(64,5,dtype=np.int8)))
  bank,new=append_right(old,idx,pcm,16)
  self.assertEqual(bank[:32832],old[:32832]);self.assertEqual(bank[32832:32896],b'\3'*64)
  self.assertEqual(bank[32896:32896+GUARD],bytes(GUARD));self.assertEqual(bank[32896+GUARD:32960+GUARD],b'\5'*64)
  self.assertTrue(bank.endswith(bytes(GUARD)));self.assertIn(f'#define SOURCE_MENU_ARCADE_RIGHT_OFFSET {32896+GUARD}',new)

 def test_replace_stereo_preserves_other_cues_and_alignment(self):
  old=b'X'*64+bytes(GUARD)+b'Y'*80+bytes(GUARD)
  idx='/* private */\n#define SOURCE_MUSIC_COUNT 2\nstatic const MusicTrack source_music_tracks[] = {\n{159,0,64},\n{160,32832,80},\n};\n#define SOURCE_MENU_GENESIS_LOOP 16\n#define SOURCE_MENU_ARCADE_LOOP 32\n'
  pcm=np.column_stack((np.full(64,3,dtype=np.int8),np.full(64,5,dtype=np.int8)))
  bank,new=append_right(old,idx,pcm,16)
  self.assertTrue(hasattr(arcade_stereo,'replace_stereo'))
  updated,same=arcade_stereo.replace_stereo(bank,new,pcm*2,16)
  self.assertEqual(same,new);self.assertEqual(len(updated),len(bank))
  self.assertEqual(updated[:32832],old[:32832]);self.assertEqual(updated[32832:32896],b'\6'*64)
  self.assertEqual(updated[32896+GUARD:32960+GUARD],b'\12'*64)
  self.assertTrue(updated.endswith(bytes(GUARD)))
  with self.assertRaises(ValueError):arcade_stereo.replace_stereo(bank,new,pcm,32)
