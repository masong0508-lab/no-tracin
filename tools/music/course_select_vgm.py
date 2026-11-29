#!/usr/bin/env python3
"""Append the owner's Genesis and Model 1 Course Select logs to an existing PCM bank.
No donor files are distributed by this tool. Genesis uses Game Music Emu;
Model 1 uses the bounded dual-MultiPCM renderer in this directory.
"""
import argparse,gzip,hashlib,json,math,re,struct,subprocess,tempfile,wave
from pathlib import Path
from fractions import Fraction
import numpy as np
from scipy.signal import resample_poly
RATE=16384;GUARD=32768

def raw_vgm(path):
 b=Path(path).read_bytes()
 if b[:2]==b'\x1f\x8b': b=gzip.decompress(b)
 if b[:4]!=b'Vgm ' or len(b)<64:raise ValueError('invalid VGM header')
 return b

def inspect_vgm(path):
 b=raw_vgm(path);u=lambda o:struct.unpack_from('<I',b,o)[0]
 g=u(0x14)+0x14
 if b[g:g+4]!=b'Gd3 ':raise ValueError('GD3 tag missing')
 tags=b[g+12:g+12+u(g+8)].decode('utf-16le').split('\0')
 if tags[0]!='Course Select' or tags[2]!='Virtua Racing':raise ValueError('not the provided Virtua Racing selection cue')
 chip='Genesis' if u(0x2c)==7670453 else 'Model 1' if len(b)>0x8c and u(0x88)==0x407a1200 else None
 if not chip:raise ValueError('unsupported sound chips')
 total,loop=u(0x18),u(0x20)
 if not 0<loop<=total<44100*180 or not u(0x1c):raise ValueError('invalid song length')
 return {'title':tags[0],'platform':chip,'source_system':tags[4],'composer':tags[6],'samples':total,'loop_samples':loop,'loop_byte_offset':u(0x1c)+0x1c,'sha256':hashlib.sha256(Path(path).read_bytes()).hexdigest()}

def align_loop(total,loop,tempo_num=1,tempo_den=1):
 if not 1<=tempo_den<=tempo_num<=min(1000,2*tempo_den):raise ValueError('invalid tempo ratio')
 return tuple(round(Fraction(x*RATE*tempo_den,44100*16*tempo_num))*16 for x in (total,total-loop))

def append_cues(old,index,cues):
 if len(old)%4:raise ValueError('unaligned existing bank')
 if 'SOURCE_MENU_GENESIS_LOOP' in index:raise ValueError('selection cues already imported')
 count=int(re.search(r'#define SOURCE_MUSIC_COUNT (\d+)',index)[1]);new=bytearray(old);rows=[];defs=[]
 for cue,pcm,start in cues:
  if len(pcm)%16 or start%16 or not 0<=start<len(pcm) or len(pcm)<32:raise ValueError('cue DMA alignment')
  rows.append(f'{{{cue},{len(new)},{len(pcm)}}},');new+=pcm;new+=bytes(GUARD)
  defs.append(f'#define SOURCE_MENU_{"GENESIS" if cue==159 else "ARCADE"}_LOOP {start}')
 index=re.sub(r'(#define SOURCE_MUSIC_COUNT )\d+',lambda m:m[1]+str(count+len(cues)),index)
 index=index.replace('};','\n'.join(rows)+'\n};',1)+'\n'+'\n'.join(defs)+'\n'
 return bytes(new),index

def replace_arcade_cue(old,index,pcm,start):
 # Last cue only; fail closed on a different bank layout. Do not touch 32X or Genesis.
 rows=list(re.finditer(r'\{(\d+),(\d+),(\d+)\},',index))
 count=re.search(r'#define SOURCE_MUSIC_COUNT (\d+)',index)
 loop=re.search(r'(?m)^#define SOURCE_MENU_ARCADE_LOOP (\d+)$',index)
 if not rows or not count or int(count[1])!=len(rows) or not loop or [int(r[1]) for r in rows].count(160)!=1 or int(rows[-1][1])!=160:raise ValueError('unexpected arcade bank layout')
 row=rows[-1];offset,length=int(row[2]),int(row[3])
 if offset%4 or length%16 or len(old)!=offset+length+GUARD or old[offset+length:]!=bytes(GUARD):raise ValueError('invalid arcade bank tail')
 if len(pcm)<32 or len(pcm)%16 or start%16 or not 0<=start<=len(pcm)-32:raise ValueError('invalid new arcade cue')
 new=index[:row.start()]+f'{{160,{offset},{len(pcm)}}},'+index[row.end():]
 new=re.sub(r'(?m)^#define SOURCE_MENU_ARCADE_LOOP \d+$',f'#define SOURCE_MENU_ARCADE_LOOP {start}',new)
 return old[:offset]+pcm+bytes(GUARD),new

def convert(stereo,src_rate_num,src_rate_den,total,loop,tempo_num=1,tempo_den=1):
 if stereo.ndim!=2 or stereo.shape[1]!=2 or not np.isfinite(stereo).all():raise ValueError('invalid decoded stereo')
 x=stereo.mean(axis=1);a,b=RATE*src_rate_den,src_rate_num;g=math.gcd(a,b)
 x=resample_poly(x,a//g,b//g);n,start=align_loop(total,loop,tempo_num,tempo_den)
 if len(x)<n-16:raise ValueError('truncated renderer')
 x=np.pad(x,(0,max(0,n-len(x))))[:n];peak=float(np.max(np.abs(x)));rms=float(np.sqrt(np.mean(x*x)))
 if peak<=0 or rms<peak*.015:raise ValueError('silent/impulse-only rendering')
 pcm=np.clip(np.rint(x/peak*112),-127,127).astype('i1');return pcm.tobytes(),start,{'peak':peak,'rms':rms,'pcm_samples':n,'loop_start_pcm':start,'loop_pcm_samples':n-start,'nonzero_fraction':float(np.count_nonzero(pcm)/n)}

def export_wav(p,pcm):
 with wave.open(str(p),'wb') as w:w.setparams((1,1,RATE,0,'NONE','not compressed'));w.writeframes((np.frombuffer(pcm,dtype='i1').astype('i2')+128).astype('u1').tobytes())

def main():
 p=argparse.ArgumentParser();p.add_argument('genesis',type=Path);p.add_argument('arcade',type=Path);p.add_argument('--data',type=Path,required=True);p.add_argument('--evidence',type=Path,required=True);a=p.parse_args();a.evidence.mkdir(parents=True,exist_ok=True);out=[];meta=[]
 with tempfile.TemporaryDirectory() as d:
  d=Path(d)
  for cue,path in [(159,a.genesis),(160,a.arcade)]:
   m=inspect_vgm(path);raw=d/'input.vgm';raw.write_bytes(raw_vgm(path));f=d/'out.f32'
   if cue==159:
    # Use source log commands through libgme; no synthesized re-arrangement.
    subprocess.run(['ffmpeg','-v','error','-f','libgme','-sample_rate','44100','-i',str(raw),'-t',f'{(m["samples"]+16)/44100:.9f}','-f','f32le','-acodec','pcm_f32le','-y',str(f)],check=True)
    x=np.fromfile(f,dtype='<f4').reshape(-1,2)[:m['samples']];rate,den=44100,1;m['decoder']='FFmpeg libgme YM2612'
   else:
    exe=d/'multipcm';subprocess.run(['cc','-O3','-Wall','-Wextra','-Werror',str(Path(__file__).with_name('multipcm_select.c')),'-lm','-o',str(exe)],check=True)
    log=subprocess.check_output([str(exe),str(raw),str(f)],text=True);(a.evidence/'multipcm.log').write_text(log);print(log.strip());assert 'uncovered_reads=0/0' in log
    x=np.fromfile(f,dtype='<f4').reshape(-1,2);rate,den=8000000,224;m['decoder']='dual MultiPCM sample replay; no DSP return'
   pcm,start,stats=convert(x,rate,den,m['samples'],m['loop_samples']);m.update(stats);m['cue_id']=cue;m['pcm_sha256']=hashlib.sha256(pcm).hexdigest();meta.append(m);out.append((cue,pcm,start));export_wav(a.evidence/('Genesis_Course_Select.wav' if cue==159 else 'Arcade_Course_Select.wav'),pcm)
  old=(a.data/'source_music.pcm').read_bytes();idx=(a.data/'source_music_index.h').read_text();bank,idx=append_cues(old,idx,out);(a.data/'source_music.pcm').write_bytes(bank);(a.data/'source_music_index.h').write_text(idx)
 (a.evidence/'selection_cues.json').write_text(json.dumps(meta,indent=2));print(json.dumps(meta,indent=2));print('Original bank preserved:',len(old),'new bank:',len(bank))
if __name__=='__main__':main()
