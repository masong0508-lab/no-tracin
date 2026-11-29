import os,sys,unittest,struct
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'tools/music'))
from course_select_vgm import inspect_vgm, align_loop, append_cues
class CourseSelectVGM(unittest.TestCase):
 def test_exact_log_lengths(self):
  for name,total,loop,chip in [('04 - Course Select.vgm',1903613,1881599,'Genesis'),('02 Course Select.vgz',3085542,3048192,'Model 1')]:
   path=Path(os.environ.get('COURSE_VGM_DIR','/mnt/data'))/name
   if not path.is_file(): self.skipTest('private VGM file not available')
   meta=inspect_vgm(path)
   self.assertEqual((meta['samples'],meta['loop_samples'],meta['platform']),(total,loop,chip))
 def test_alignment_preserves_exact_duration_to_one_dma_block(self):
  for total,loop in [(1903613,1881599),(3085542,3048192)]:
   n,start=align_loop(total,loop)
   self.assertEqual(n%16,0); self.assertEqual(start%16,0)
   self.assertLess(abs(n-total*16384/44100),8.1)
   self.assertLess(abs(start-(total-loop)*16384/44100),8.1)
 def test_append_does_not_modify_original_pcm_or_cues(self):
  old=b'\x01'*32+b'\0'*32768; index='/* base */\n#define SOURCE_MUSIC_COUNT 1\nstatic const MusicTrack source_music_tracks[] = {\n{129,0,32},\n};\n'
  pcm,idx=append_cues(old,index,[(159,b'\x02'*64,16),(160,b'\x03'*80,32)])
  self.assertEqual(pcm[:len(old)],old); self.assertIn('{129,0,32}',idx)
  self.assertIn('{159,32800,64}',idx);self.assertIn('{160,65632,80}',idx)
  self.assertIn('#define SOURCE_MUSIC_COUNT 3',idx)
  self.assertIn('#define SOURCE_MENU_GENESIS_LOOP 16',idx);self.assertIn('#define SOURCE_MENU_ARCADE_LOOP 32',idx)
