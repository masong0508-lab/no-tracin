#!/usr/bin/env python3
"""Decode owner-only VRD MD plane B tile and name tables using the original
68k jobs at D3FC/D414, LZSS 13B4 and nametable 1236. Adapt 320px to 240px.
No donor or generated data in public source control.
"""
import argparse,hashlib,struct,json
from pathlib import Path
from export_vrd32x_sh2_scene import ROM_SHA256
def kos(rom,start):
 p=start; out=bytearray(); flags=0;n=0
 def byte():
  nonlocal p
  a=rom[p];p+=1;return a
 def reload():
  nonlocal flags,n
  flags=byte()|(byte()<<8);n=16
 def bit():
  nonlocal flags,n
  a=flags&1;flags>>=1;n-=1
  if n==0:reload()
  return a
 reload()
 while len(out)<65536:
  if bit():out.append(byte());continue
  if not bit():
   ln=2+(bit()<<1)+bit();off=byte()-256
  else:
   low=byte();hi=byte();off=((hi&0xf8)<<5|low)-8192
   ln=(hi&7)+2
   if ln==2:
    ext=byte()
    if ext==0:return bytes(out),p
    if ext==1:continue
    ln=ext+1
  if off < -len(out):raise ValueError((hex(p),len(out),off))
  for _ in range(ln):out.append(out[off])
 raise ValueError('too long')
def eni(rom,start,base):
 width,mask,seq,fill=struct.unpack_from('>BBHH',rom,start);seq+=base;fill+=base
 if not 1<=width<=11:raise ValueError("invalid nametable bit width")
 p=(start+6)*8
 def get(n):
  nonlocal p
  v=0
  for _ in range(n):v=v*2+((rom[p//8]>>(7-p%8))&1);p+=1
  return v
 def lit():
  v=base
  for i in range(4,-1,-1):
   if mask&(1<<i):v+=get(1)<<(11+i)
  return v+get(width)
 out=[]
 while len(out)<65536:
  k=get(2)
  if k>=2:
   k=k*2+get(1)
  else:k*=2
  n=get(4)+1
  if k==7 and n==16:return out,p//8
  if k==0:out.extend(range(seq,seq+n));seq+=n
  elif k==2:out.extend([fill]*n)
  elif k==4:out.extend([lit()]*n)
  elif k==5:
   a=lit();out.extend(range(a,a+n))
  elif k==6:
   a=lit();out.extend(range(a,a-n,-1))
  else:out.extend(lit() for _ in range(n))
 raise ValueError('too long')

def extract(rom,slot):
 tj=struct.unpack_from('>I',rom,0xd3fc+slot*4)[0];mj=struct.unpack_from('>I',rom,0xd414+slot*4)[0]
 tp=struct.unpack_from('>I',rom,0x1610+(tj-1)*8)[0]-0x800000
 mp=struct.unpack_from('>I',rom,0x1586+(mj-1)*10)[0]-0x800000
 tiles,_=kos(rom,tp);m,_=eni(rom,mp,17)
 pp=struct.unpack_from('>I',rom,0x3b1c4+4*slot)[0]-0x880000
 pal=struct.unpack_from('>64H',rom,pp)
 pal=[sum(((v>>shift&7)*31+3)//7<<dst for shift,dst in [(1,0),(5,5),(9,10)]) for v in pal]
 assert len(m)==4608 and len(tiles)%32==0
 pixels=[]
 for y in range(216):
  sy=y*4//3
  for x in range(768):
   sx=x*4//3;v=m[(sy//8)*128+sx//8];t=(v&0x7ff)-17
   a=sx%8;b=sy%8
   if v&0x800:a=7-a
   if v&0x1000:b=7-b
   i=t*32+b*4+a//2
   c=(tiles[i]>>((1-a%2)*4))&15 if 0<=i<len(tiles) else 0
   pixels.append(pal[16*((v>>13)&3)+c])
 return pixels,dict(slot=slot,tile_offset=hex(tp),map_offset=hex(mp),palette_offset=hex(pp),tile_count=len(tiles)//32,map_words=len(m),colors=len(set(pixels)))
def generate(rom,out):
 if hashlib.sha256(rom).hexdigest()!=ROM_SHA256:raise ValueError('wrong US donor')
 slots=list(range(1,4))+list(range(12,48));lines=['// Owner-only MD Plane B background pixels, RGB555 palette.']; report=[]
 for i in range(5):
  px,r=extract(rom,i);report.append(r);colors=sorted(set(px));assert len(colors)<=len(slots)
  lookup=dict(zip(colors,slots));data=[lookup[p] for p in px]
  packed=[a|(b<<8) for a,b in zip(data[::2],data[1::2])]
  # Deduplicate repeated rows (especially the solid sky/ground).
  unique=[];index=[];seen={}
  for y in range(216):
   row=tuple(packed[y*384:(y+1)*384])
   if row not in seen:seen[row]=len(unique);unique.append(row)
   index.append(seen[row])
  r['unique_rows']=len(unique)
  lines.append(f'static const u16 bg_rows_{i}[][384]={{'+',\n'.join('{'+','.join(map(str,row))+'}' for row in unique)+'};')
  lines.append(f'static const u8 bg_index_{i}[216]={{'+','.join(map(str,index))+'};')
  lines.append(f'static const u16 bg_pal_{i}[][2]={{'+','.join('{'+str(lookup[c])+','+str(c)+'}' for c in colors)+'};')
 lines.append('static const u16 (*const bg_rows[5])[384]={'+','.join(f'bg_rows_{i}' for i in range(5))+'};')
 lines.append('static const u8 *const bg_index[5]={'+','.join(f'bg_index_{i}' for i in range(5))+'};')
 lines.append('static const u16 (*const bg_pal[5])[2]={'+','.join(f'bg_pal_{i}' for i in range(5))+'};')
 lines.append('static const u8 bg_count[5]={'+','.join(str(r['colors']) for r in report)+'};')
 out.write_text('\n'.join(lines)+'\n');return report
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--out',type=Path,required=True);a=p.parse_args();print(json.dumps(generate(a.rom.read_bytes(),a.out),indent=2))
