#!/usr/bin/env python3
"""Re-render the owner-provided Model 1 cue at a new musical tempo.
No changes to the original VGZ, sound registers, native chip clock, or other cues.
"""
import argparse, hashlib, json, subprocess, tempfile
from pathlib import Path
import numpy as np
from course_select_vgm import inspect_vgm, raw_vgm, convert, replace_arcade_cue, export_wav, RATE

def main():
 p=argparse.ArgumentParser();p.add_argument('arcade',type=Path);p.add_argument('--data',type=Path,required=True);p.add_argument('--evidence',type=Path,required=True);p.add_argument('--tempo-num',type=int,default=27);p.add_argument('--tempo-den',type=int,default=25);a=p.parse_args();a.evidence.mkdir(parents=True,exist_ok=True)
 m=inspect_vgm(a.arcade)
 if m['platform']!='Model 1':raise ValueError('Model 1 source log required')
 if not 1<=a.tempo_den<=a.tempo_num<=min(1000,2*a.tempo_den):raise ValueError('invalid tempo ratio')
 with tempfile.TemporaryDirectory() as td:
  td=Path(td);raw=td/'input.vgm';raw.write_bytes(raw_vgm(a.arcade));exe=td/'multipcm';f=td/'out.f32'
  subprocess.run(['cc','-O3','-Wall','-Wextra','-Werror',str(Path(__file__).with_name('multipcm_select.c')),'-lm','-o',str(exe)],check=True)
  log=subprocess.check_output([str(exe),str(raw),str(f),str(a.tempo_num),str(a.tempo_den)],text=True);(a.evidence/'multipcm.log').write_text(log);print(log.strip())
  if 'uncovered_reads=0/0' not in log:raise ValueError('missing source samples')
  x=np.fromfile(f,dtype='<f4').reshape(-1,2);pcm,start,stats=convert(x,8000000,224,m['samples'],m['loop_samples'],a.tempo_num,a.tempo_den)
 old=(a.data/'source_music.pcm').read_bytes();idx=(a.data/'source_music_index.h').read_text();bank,new=replace_arcade_cue(old,idx,pcm,start)
 m.update(stats);m.update(tempo_num=a.tempo_num,tempo_den=a.tempo_den,decoder='dual MultiPCM command retiming; native 8 MHz; no DSP return',pcm_sha256=hashlib.sha256(pcm).hexdigest(),bank_before_sha256=hashlib.sha256(old).hexdigest(),bank_after_sha256=hashlib.sha256(bank).hexdigest(),loop_seconds=(len(pcm)-start)/RATE)
 (a.data/'source_music.pcm').write_bytes(bank);(a.data/'source_music_index.h').write_text(new);export_wav(a.evidence/'Arcade_Course_Select_Faster.wav',pcm)
 (a.evidence/'retimed_cue.json').write_text(json.dumps(m,indent=2));print(json.dumps(m,indent=2))
if __name__=='__main__':main()
