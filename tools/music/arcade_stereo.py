#!/usr/bin/env python3
"""Retain Model 1 source clock, panning, and faster command schedule.
Room return is an approximation, not a recovered arcade DSP program.
Two GBA FIFO streams are synchronized and separately padded.
"""
import argparse, hashlib, json, math, re, subprocess, tempfile, wave
from pathlib import Path
import numpy as np
from scipy.signal import resample_poly
from course_select_vgm import RATE, GUARD, inspect_vgm, raw_vgm, align_loop, replace_arcade_cue

def spatial_mix(x, loop_start):
    """Subtle cross-fed early reflections and finite, damped room tail."""
    x=np.asarray(x,dtype=np.float64)
    if x.ndim!=2 or x.shape[1]!=2 or not 0<=loop_start<len(x):raise ValueError('invalid stereo source/loop')
    out=x.copy()
    for ms,gain,cross in [(19,.045,.65),(37,.040,.25),(61,.034,.78),(89,.027,.40),(127,.019,.70),(173,.013,.35),(229,.008,.75),(311,.004,.50)]:
        n=round(RATE*ms/1000)
        if n>=len(x):continue
        wet=(1-cross)*x+cross*x[:,::-1]
        wet[1:]=.55*wet[1:]+.45*wet[:-1]
        delayed=np.zeros_like(x);delayed[n:]=wet[:-n]
        if loop_start and len(x)-loop_start>n:delayed[loop_start:loop_start+n]=wet[-n:]
        out+=gain*delayed
    return out

def stereo_pcm(stereo,total,loop,tempo_num=27,tempo_den=25,effects=True,pitch_semitones=0):
    if stereo.ndim!=2 or stereo.shape[1]!=2 or not np.isfinite(stereo).all():raise ValueError('invalid decoded stereo')
    a,b=RATE*224,8000000;g=math.gcd(a,b)
    x=resample_poly(stereo,a//g,b//g,axis=0)
    n,start=align_loop(total,loop,tempo_num,tempo_den)
    if len(x)<n-16:raise ValueError('truncated renderer')
    x=np.pad(x,((0,max(0,n-len(x))),(0,0)))[:n]
    if effects:x=spatial_mix(x,start)
    peak=float(np.max(np.abs(x)));rms=np.sqrt(np.mean(x*x,axis=0))
    if peak<=0 or min(rms)<peak*.015:raise ValueError('silent/impulse-only stereo rendering')
    pcm=np.clip(np.rint(x/peak*112),-127,127).astype('i1')
    return pcm,start,{'peak':peak,'rms_left':float(rms[0]),'rms_right':float(rms[1]),'correlation':float(np.corrcoef(pcm.T)[0,1]),'pcm_samples_per_channel':n,'loop_start_pcm':start,'loop_seconds':(n-start)/RATE,'native_sample_clock_hz':8000000/224,'gba_sample_rate_hz':RATE,'pitch_ratio':2**(pitch_semitones/12), 'pitch_semitones':pitch_semitones,'room_effect_approximation':effects}

def append_right(old,index,pcm,start):
    if pcm.dtype!=np.int8 or pcm.ndim!=2 or pcm.shape[1]!=2:raise ValueError('invalid stereo PCM')
    if 'SOURCE_MENU_ARCADE_RIGHT_OFFSET' in index:raise ValueError('already stereo; restore mono checkpoint first')
    bank,new=replace_arcade_cue(old,index,pcm[:,0].tobytes(),start)
    return bank+pcm[:,1].tobytes()+bytes(GUARD),new+f'\n#define SOURCE_MENU_ARCADE_RIGHT_OFFSET {len(bank)}\n'

def replace_stereo(old,index,pcm,start):
    """Replace only the existing two-channel final arcade cue, at equal length."""
    if pcm.dtype!=np.int8 or pcm.ndim!=2 or pcm.shape[1]!=2:raise ValueError('invalid stereo PCM')
    l=re.search(r'\{160,(\d+),(\d+)\}',index); r=re.search(r'#define SOURCE_MENU_ARCADE_RIGHT_OFFSET (\d+)',index); loop=re.search(r'#define SOURCE_MENU_ARCADE_LOOP (\d+)',index)
    if not (l and r and loop):raise ValueError('stereo index missing')
    off,n=map(int,l.groups());right=int(r[1]);old_start=int(loop[1]);guard=bytes(GUARD)
    if n!=len(pcm) or old_start!=start or right!=off+n+GUARD or len(old)!=right+n+GUARD or old[off+n:right]!=guard or old[right+n:]!=guard:raise ValueError('stereo layout mismatch')
    return old[:off]+pcm[:,0].tobytes()+guard+pcm[:,1].tobytes()+guard,index

def save_wav(path,pcm):
    with wave.open(str(path),'wb') as w:
        w.setparams((2,1,RATE,0,'NONE','not compressed'));w.writeframes((pcm.astype('i2')+128).astype('u1').tobytes())

def main():
    p=argparse.ArgumentParser();p.add_argument('arcade',type=Path);p.add_argument('--data',type=Path,required=True);p.add_argument('--evidence',type=Path,required=True);p.add_argument('--pitch-semitones',type=int,default=0,choices=range(-12,13));a=p.parse_args();a.evidence.mkdir(parents=True,exist_ok=True)
    m=inspect_vgm(a.arcade)
    if m['platform']!='Model 1':raise ValueError('Model 1 source log required')
    with tempfile.TemporaryDirectory() as td:
        td=Path(td);raw=td/'input.vgm';raw.write_bytes(raw_vgm(a.arcade));exe=td/'multipcm';f=td/'out.f32'
        subprocess.run(['cc','-O3','-Wall','-Wextra','-Werror',str(Path(__file__).with_name('multipcm_select.c')),'-lm','-o',str(exe)],check=True)
        log=subprocess.check_output([str(exe),str(raw),str(f),'27','25',str(a.pitch_semitones)],text=True);(a.evidence/'multipcm.log').write_text(log);print(log.strip())
        if 'uncovered_reads=0/0' not in log:raise ValueError('missing source samples')
        x=np.fromfile(f,dtype='<f4').reshape(-1,2)
        dry,start,dry_stats=stereo_pcm(x,m['samples'],m['loop_samples'],effects=False,pitch_semitones=a.pitch_semitones)
        wet,start,wet_stats=stereo_pcm(x,m['samples'],m['loop_samples'],effects=True,pitch_semitones=a.pitch_semitones)
    old=(a.data/'source_music.pcm').read_bytes();idx=(a.data/'source_music_index.h').read_text();bank,new=(replace_stereo if 'SOURCE_MENU_ARCADE_RIGHT_OFFSET' in idx else append_right)(old,idx,wet,start)
    (a.data/'source_music.pcm').write_bytes(bank);(a.data/'source_music_index.h').write_text(new)
    save_wav(a.evidence/'Arcade_Course_Select_Stereo_Dry.wav',dry);save_wav(a.evidence/'Arcade_Course_Select_Stereo_DSP.wav',wet)
    m.update(tempo_num=27,tempo_den=25,pitch_semitones=a.pitch_semitones,source_panning=True,dry=dry_stats,wet=wet_stats,bank_before_sha256=hashlib.sha256(old).hexdigest(),bank_after_sha256=hashlib.sha256(bank).hexdigest())
    (a.evidence/'stereo_cue.json').write_text(json.dumps(m,indent=2));print(json.dumps(m,indent=2))
if __name__=='__main__':main()
