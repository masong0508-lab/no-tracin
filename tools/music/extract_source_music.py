#!/usr/bin/env python3
"""Recover owner-supplied 32X cue sequences and render FM/PSG/DAC adaptations.

The DAC mixer uses the verified Z80 nibble decoder and descriptor table.
Unresolved sample regions, envelope and special operator effects are reported.
Reference: matiaszanolli/sega-vr-disasm, 68K driver at 0x30000-0x31687.
"""
import argparse, ctypes as C, hashlib, json, math, struct, zipfile
from pathlib import Path
import numpy as np
try:
    from .vrd32x_dac import load_samples, mix_dac
except ImportError:
    from vrd32x_dac import load_samples, mix_dac
SHA='cc2917895842ba42ce871a07a327c5467a5b5df8b7999ccc4b7b5bea9d4caf6b'
RATE=16384

def sha(b):return hashlib.sha256(b).hexdigest()
def word(b,p):return int.from_bytes(b[p:p+2],'big')
def signed(v,bits=8):return v-(1<<bits) if v&(1<<(bits-1)) else v

def psg_envelope(rom, envelope, position, base, previous):
    """One source PSG envelope tick, from donor handler 0x30F2E-0x30FB0."""
    if not envelope:return position,min(15,base),False
    if not 1<=envelope<=8:raise ValueError(f'unknown PSG envelope {envelope}')
    addr=int.from_bytes(rom[0x329fa+4*(envelope-1):0x329fe+4*(envelope-1)],'big')-0x880000
    if not 0x32a1a<=addr<0x32ab8:raise ValueError('PSG envelope pointer')
    for _ in range(256):
        if not 0x32a1a<=addr+position<0x32ab8:raise ValueError('PSG envelope bounds')
        v=rom[addr+position];position=(position+1)&255
        if v<0x80:return position,min(15,(base+v)&255),False
        if v==0x83:return (position-2)&255,15,True
        if v==0x81:return (position-2)&255,previous,False
        if v==0x82:
            if addr+position>=0x32ab8:raise ValueError('PSG envelope jump')
            position=rom[addr+position]
        elif v==0x80:position=0
        else:raise ValueError(f'PSG envelope opcode {v:02x}')
    raise ValueError('PSG envelope loop budget')

def decode(rom,cue,limit=60*90):
    base=int.from_bytes(rom[0x32ab8+4*(cue-0x81):0x32abc+4*(cue-0x81)],'big')-0x880000
    if not 0x32000<=base<len(rom)-48:raise ValueError(f'cue pointer {base:x}')
    off,nfm,npsg,tempo,globaltempo=struct.unpack_from('>H4B',rom,base)
    end=base+off
    if (nfm,npsg)!=(6,3) or end<=base+48:raise ValueError('bad header')
    rows=[];pos=base+6
    for i in range(nfm+npsg):
        ps=i>=nfm
        st,tr,vol=struct.unpack_from('>HBB',rom,pos);env=rom[pos+5] if ps else 0;pos+=6 if ps else 4
        if not base+48<=base+st<end:raise ValueError('bad stream pointer')
        rows.append((i,base+st,tr,vol,ps,env))
    events=[];stats=[];channel_loops=[]
    for ch,pc,tr,vol,ps,env in rows:
        dac=ch==0  # sample command stream, not pitched FM notes
        t=0;duration=1;note=0;ins=0;pan=192;tie=False;cut=0;detune=0;dt=tempo;loops={};stack=[];seen={};omissions=set();notes=0;ops=0;reason='duration cap';epos=0;psvol=15;psmute=False;noise=False;env_writes=0;noise_writes=0;vibrato=None
        def read(n=1):
            nonlocal pc
            if pc<base+48 or pc+n>end:raise ValueError(f'cue {cue:x}, ch {ch}, pointer {pc:x} outside stream data {base+48:x}..{end:x}')
            a=rom[pc:pc+n];pc+=n;return a[0] if n==1 else a
        def emit(kind,*args):events.append((t,ch,kind,args))
        def jump():
            nonlocal pc
            rel=signed(int.from_bytes(read(2),'big'),16);pc+=rel-1
        try:
            while t<limit and ops<50000:
                state=(pc,tr,vol,ins,pan,note,duration,dt,detune,tie,cut,tuple(stack),tuple(sorted(loops.items())),env,epos,psvol,psmute,noise,vibrato)
                if state in seen and t-seen[state]>0:
                    reason='sequence loop';channel_loops.append((ch,seen[state],t));break
                seen[state]=t;ops+=1
                c=read()
                if c>=0xe0:
                    if c in (0xe3,0xf2):reason='end';break
                    if c==0xe0:pan=read()&0xc0;emit('pan',pan)
                    elif c==0xe1:detune=signed(read())
                    elif c in (0xe2,0xea,0xeb):read();omissions.add(hex(c))
                    elif c==0xe4:
                        if read():read(4)
                        omissions.add(hex(c))
                    elif c==0xe5:
                        a,b=read(2);change=signed(a if ps else b);vol=(vol+change)&255 if dac else max(0,min(127,vol+change));emit('vol',vol)
                    elif c in (0xe6,0xec):
                        change=signed(read());vol=(vol+change)&255 if dac else max(0,min(127,vol+change));emit('vol',vol)
                    elif c==0xe7:tie=True
                    elif c==0xe8:cut=read()
                    elif c==0xe9:read(2);omissions.add(hex(c))
                    elif c in (0xed,0xee):read(2);omissions.add(hex(c))
                    elif c==0xef:
                        ins=read();p=end+25*ins  # original SUBQ/BMI/ADDA/DBRA indexes from zero
                        if p+25>len(rom):raise ValueError('instrument outside ROM')
                        if not ps and not dac:emit('instrument',rom[p:p+25],vol,pan)
                    elif c==0xf0:
                        vibrato=read(4)
                        if not dac:emit('vibrato',vibrato)
                    elif c==0xf1:read(2);omissions.add(hex(c))
                    elif c==0xf3:
                        raw=read()
                        if ps:
                            if ch!=8 or not 0xe0<=raw<=0xe7:raise ValueError(f'unsupported PSG noise {ch}:{raw:02x}')
                            noise=True;emit('noise',raw);noise_writes+=1
                        else:omissions.add(hex(c))
                    elif c==0xf5:
                        v=read()
                        if ps:env=v
                        else:omissions.add(hex(c))
                    elif c==0xf4:read();omissions.add(hex(c))
                    elif c==0xf6:jump()
                    elif c==0xf7:
                        i,n=read(2);v=(loops.get(i,n or 256)-1);loops[i]=v
                        if v:jump()
                        else:read(2);loops.pop(i,None)
                    elif c==0xf8:
                        if len(stack)>=12:raise ValueError('call depth')
                        stack.append(pc+2);jump()
                    elif c==0xf9:
                        if not stack:reason='return';break
                        pc=stack.pop()
                    elif c==0xfa:dt=read() or 1
                    elif c==0xfb:tr=(tr+signed(read()))&255
                    elif c in (0xfc,0xfd,0xfe):omissions.add(hex(c))
                    elif c==0xff:
                        sub=read();lens=(4,1,1,2,0,1,2,1)
                        if sub>=len(lens):raise ValueError('unknown extended opcode')
                        if lens[sub]:read(lens[sub])
                        omissions.add(f'ff{sub:02x}')
                    else:raise ValueError(f'opcode {c:x}')
                    continue
                if c>=0x80:
                    note=c
                    if pc<end and rom[pc]<0x80:duration=read()
                else:duration=c
                length=((duration*dt)&255) or 256
                length=min(length,limit-t)
                if note>0x80:
                    idx=(note-(0x81 if ps else 0x80)+tr)&127
                    if dac:
                        if not 0x81<=note<=0xb1:raise ValueError(f'unsupported DAC command {note:x}')
                        emit('dac',note,((vol>>3)&15))
                    elif ps:
                        if idx<90:
                            period=word(rom,0x30fe0+2*idx)
                            if 1<=period<=1023:emit('tone_period',period,tie)
                        if not tie:epos=0;psmute=False
                        span=min(cut,length) if cut and cut<length else length
                        for j in range(span):
                            if not psmute:
                                epos,newvol,psmute=psg_envelope(rom,env,epos,vol,psvol)
                                if newvol!=psvol or j==0:
                                    events.append((t+j,ch,'psg_volume',(newvol,noise)));env_writes+=1
                                psvol=newvol
                        if span<length:
                            events.append((t+span,ch,'psg_volume',(15,noise)));psvol=15;psmute=True
                    else:
                        freq=(((idx//12)&7)<<11)|word(rom,0x30e20+2*(idx%12))
                        freq=(freq+detune)&0x3fff
                        emit('note',freq,tie)
                    notes+=1
                else:
                    emit('psg_volume',15,noise) if ps else emit('off')
                    if ps:psvol=15;psmute=True
                if cut and cut<length and not ps:
                    t+=cut;emit('off');t+=length-cut
                else:t+=length
                tie=False
            if ops>=50000:raise ValueError('command budget')
        except ValueError as e:
            # Reject the whole channel instead of presenting corrupted output.
            events=[ev for ev in events if ev[1]!=ch];reason='rejected: '+str(e);notes=0;t=0
        # A repeating channel must not be switched off while its peers continue.
        if reason!='sequence loop':emit('off')
        stats.append(dict(channel=ch,ticks=t,notes=notes,reason=reason,unsupported=sorted(omissions),psg_envelope_writes=env_writes,psg_noise_writes=noise_writes))
    horizon=max(s['ticks'] for s in stats)
    original=events[:]
    for ch,start,stop in channel_loops:
        period=stop-start
        pattern=[(t,ch,k,a) for t,c,k,a in original if c==ch and start<=t<stop]
        for shift in range(period,horizon-start,period):
            events.extend((t+shift,ch,k,a) for t,_,k,a in pattern if t+shift<horizon)
        events.append((horizon,ch,'off',()))
    return events,dict(id=f'{cue:02X}',source_offset=base,source_header_sha256=sha(rom[base:base+48]),duration_ticks=horizon,channels=stats,global_tempo_raw=globaltempo,channel_loops=[dict(channel=c,start=a,end=b) for c,a,b in channel_loops])

def source_frame_map(raw_tempo, ticks):
    """Map logical duration ticks to 60 Hz driver frames.

    The original driver at ROM $030AF8-$030B1A loads global tempo
    (+$02), adds it to the 8-bit accumulator (+$01), and on carry
    increments the duration byte (+$0E) of each active music channel.
    The subsequent channel tick decrements it, effectively holding the
    note for one video frame. Cue setup at $030638 initializes both
    bytes from header +5. The setup frame itself is not delayed.
    """
    if not 0 <= raw_tempo <= 255 or ticks < 0:
        raise ValueError('invalid global tempo or tick count')
    phase=raw_tempo
    frame=0
    out=[0]
    while len(out)<=ticks:
        frame+=1
        total=phase+raw_tempo
        phase=total&255
        if total<256:out.append(frame)
    return out


def apply_source_tempo(events, meta):
    # All 30 USA cue streams currently decode without an in-stream
    # global tempo change. Fail closed if another revision introduces one.
    if any('0xea' in ch['unsupported'] for ch in meta['channels']):
        raise ValueError('dynamic global tempo change not yet supported')
    ticks=meta['duration_ticks']
    frames=source_frame_map(meta['global_tempo_raw'],ticks)
    meta['logical_duration_ticks']=ticks
    meta['duration_frames']=frames[-1]
    meta['tempo_hold_frames']=frames[-1]-ticks
    return [(frames[t],c,k,a) for t,c,k,a in events],frames[-1]


def vibrato_init(raw):
    """Source F0 setup ($0313E2) and untied note restart ($0301D2)."""
    delay,rate,delta,span=raw
    return (delay,rate,delta,span>>1,0)


def vibrato_step(raw,state):
    """One independent 60 Hz driver tick, $030242-$030290.

    Timers wrap as unsigned bytes, delta is signed, phase is a signed word.
    Turning points reverse direction without advancing the accumulator.
    """
    delay,rate,delta,steps,offset=state
    if delay:return (delay-1,rate,delta,steps,offset)
    rate=(rate-1)&255
    if rate:return (delay,rate,delta,steps,offset)
    rate=raw[1]
    if not steps:return (delay,rate,(-delta)&255,raw[3],offset)
    return (delay,rate,delta,steps-1,signed((offset+signed(delta))&65535,16))


def apply_vibrato(events,meta):
    """Restore source vibrato frequency writes, including global tempo holds.

    The source timer and note reset arithmetic are verified against donor
    instructions. Full YM operator, mute and envelope timing remain adaptations.
    """
    out=[];writes=0;by_ch=[[] for _ in range(9)]
    for event in events:by_ch[event[1]].append(event)
    for ch,channel in enumerate(by_ch):
        if ch==0:out.extend(channel);continue
        from itertools import groupby
        raw=None;state=None;freq=None;last=None;previous=-1
        def advance(frame):
            nonlocal state,last,writes
            if state is None or freq is None:return
            state=vibrato_step(raw,state)
            pitch=(freq+state[-1])&(0x3ff if ch>=6 else 0x3fff)
            if pitch!=last:
                out.append((frame,ch,'pitch',(pitch,)));last=pitch;writes+=1
        for t,group in groupby(sorted(channel,key=lambda e:e[0]),key=lambda e:e[0]):
            for frame in range(previous+1,t):advance(frame)
            reset=False
            for _,_,kind,args in group:
                if kind=='vibrato':
                    raw=args[0];state=vibrato_init(raw);reset=True
                elif kind in ('note','tone_period'):
                    freq=args[0];tie=bool(args[1]) if len(args)>1 else False
                    if raw is not None and not tie:state=vibrato_init(raw)
                    last=(freq+(state[-1] if state is not None else 0))&(0x3ff if ch>=6 else 0x3fff)
                    out.append((t,ch,kind,(last,*args[1:])));reset=True
                else:
                    out.append((t,ch,kind,args))
                    if kind=='off':freq=None;last=None
            if not reset:advance(t)
            previous=t
    meta['vibrato_frequency_writes']=writes
    return out


def vgm(events,ticks):
    data=bytearray((0x50,0x9f,0x50,0xbf,0x50,0xdf,0x50,0xff));now=0;vols={};inst={};pans={};noise_channels=set();regmap=[0x30,0x38,0x34,0x3c,0x50,0x58,0x54,0x5c,0x60,0x68,0x64,0x6c,0x70,0x78,0x74,0x7c,0x80,0x88,0x84,0x8c];mask=[8,8,8,8,10,14,14,15]
    def fm(ch,r,v):
        port=0 if ch<4 else 1;offset=(ch-1)%3;data.extend((0x52+port,r+offset,v&255))
    def key(ch,on):data.extend((0x52,0x28,((ch-1) if ch<4 else ch)| (0xf0 if on else 0)))
    def volume(ch,v):
        if ch not in inst:return
        patch=inst[ch]
        for i,r in enumerate((0x40,0x48,0x44,0x4c)):
            fm(ch,r,min(127,(patch[21+i]&127)+(v if mask[patch[0]&7]&(1<<i) else 0)))
    # stable ordering on the same tick, preserving a channel's event order
    for t,ch,k,args in sorted(events,key=lambda e:e[0]):
        if t>ticks or ch==0:continue
        if t>now:data.extend(b'\x62'*(t-now));now=t
        if ch>=6:
            p=(ch-6)*32
            if k in ('tone_period','pitch'):
                d=args[0];data.extend((0x50,0x80+p+(d&15),0x50,d>>4))
            elif k=='noise':
                noise_channels.add(ch);data.extend((0x50,0x9f+p,0x50,args[0]))
            elif k=='psg_volume':
                v,noise=args;data.extend((0x50,(0xf0 if noise else 0x90+p)+v))
            elif k=='off':data.extend((0x50,0xff if ch in noise_channels else 0x9f+p))
            continue
        if k=='instrument':
            patch,v,pan=args;inst[ch]=patch;vols[ch]=v;fm(ch,0xb0,patch[0]);fm(ch,0xb4,pan)
            for r,b in zip(regmap,patch[1:21]):fm(ch,r,b)
            volume(ch,v)
        elif k=='vol':vols[ch]=args[0];volume(ch,args[0])
        elif k=='pan':fm(ch,0xb4,args[0])
        elif k=='note':
            f,tie=args
            if not tie:key(ch,False)
            fm(ch,0xa4,f>>8);fm(ch,0xa0,f&255)
            if not tie:key(ch,True)
        elif k=='pitch':
            f=args[0];fm(ch,0xa4,f>>8);fm(ch,0xa0,f&255)
        elif k=='off':key(ch,False)
    data.extend(b'\x62'*max(0,ticks-now));data.append(0x66)
    h=bytearray(64);h[:4]=b'Vgm ';struct.pack_into('<I',h,4,len(h)+len(data)-4);struct.pack_into('<I',h,8,0x150);struct.pack_into('<I',h,0xc,3579545);struct.pack_into('<I',h,0x18,ticks*735);struct.pack_into('<I',h,0x2c,7670454);struct.pack_into('<I',h,0x34,0xc);return bytes(h+data)

def render(v,ticks,dac=None):
    g=C.CDLL('libgme.so.0');g.gme_open_data.argtypes=[C.c_void_p,C.c_long,C.POINTER(C.c_void_p),C.c_int];g.gme_open_data.restype=C.c_char_p;g.gme_start_track.argtypes=[C.c_void_p,C.c_int];g.gme_start_track.restype=C.c_char_p;g.gme_play.argtypes=[C.c_void_p,C.c_int,C.c_void_p];g.gme_play.restype=C.c_char_p;g.gme_delete.argtypes=[C.c_void_p];g.gme_ignore_silence.argtypes=[C.c_void_p,C.c_int];p=C.c_void_p();buf=C.create_string_buffer(v)
    err=g.gme_open_data(buf,len(v),C.byref(p),RATE)
    if err:raise ValueError(err)
    try:
        g.gme_ignore_silence(p,1);err=g.gme_start_track(p,0)
        if err:raise ValueError(err)
        n=((math.ceil((ticks/60+0.15)*RATE)+15)//16)*16;a=np.zeros((n,2),np.int16);err=g.gme_play(p,n*2,a.ctypes.data)
        if err:raise ValueError(err)
        mono=a.astype(np.int32).sum(1)/2
        if dac is not None:mono=mono+dac[:n]*256
        rms=float(np.sqrt(np.mean(mono**2)))
        if rms<16:raise ValueError('silent cue')
        # preserve relative dynamics, leave headroom for independent effects
        pcm=np.clip(np.rint(mono/256*0.70),-127,127).astype(np.int8)
        return pcm.tobytes(),rms,int(np.max(np.abs(pcm.astype(np.int16))))
    finally:g.gme_delete(p)

def _render_cue(args):
    rom,cue=args
    samples,_=load_samples(rom)
    ev,meta=decode(rom,cue);ticks=meta['duration_ticks'];meta['playable']=False
    try:
        if not ticks or sum(c['notes'] for c in meta['channels'])<2:raise ValueError('no playable events')
        if any(c['reason'].startswith('rejected') for c in meta['channels']):raise ValueError('unresolved channel')
        ev,ticks=apply_source_tempo(ev,meta)
        ev=apply_vibrato(ev,meta)
        n=((math.ceil((ticks/60+0.15)*RATE)+15)//16)*16
        dac,dac_stats=mix_dac(ev,samples,n,RATE);meta['dac']=dac_stats
        pcm,rms,peak=render(vgm(ev,ticks),ticks,dac)
        meta.update(playable=True,samples=len(pcm),rms=rms,peak=peak,pcm_sha256=sha(pcm))
        print(hex(cue),round(len(pcm)/RATE,2),round(rms),peak,flush=True)
        return cue,meta,pcm
    except ValueError as e:
        meta['failure']=str(e);print(hex(cue),e,flush=True)
        return cue,meta,b''


def main():
    p=argparse.ArgumentParser();p.add_argument('rom',type=Path);p.add_argument('--output',type=Path,required=True);p.add_argument('--evidence',type=Path,required=True);p.add_argument('--jobs',type=int,default=1);a=p.parse_args();rom=a.rom.read_bytes();assert sha(rom)==SHA,'wrong donor';a.output.mkdir(exist_ok=True,parents=True);a.evidence.mkdir(exist_ok=True,parents=True)
    if a.jobs<1:p.error('--jobs must be positive')
    tracks=[];report=[];data=bytearray();_,sample_report=load_samples(rom)
    tasks=[(rom,cue) for cue in range(0x81,0x9f)]
    if a.jobs==1:results=list(map(_render_cue,tasks))
    else:
        from concurrent.futures import ProcessPoolExecutor
        with ProcessPoolExecutor(max_workers=a.jobs) as pool:results=list(pool.map(_render_cue,tasks))
    for cue,meta,pcm in results:
        if meta['playable']:
            tracks.append((cue,len(data),len(pcm)));data.extend(pcm);data.extend(b'\0'*(2*RATE))
        report.append(meta)
    if len(tracks)!=30:raise RuntimeError(f'Incomplete cue set: {len(tracks)}/30; refuse to overwrite music bank')
    (a.output/'source_music.pcm').write_bytes(data)
    (a.output/'source_music_index.h').write_text('/* Owner-private source-sequence FM/PSG/DAC adaptations. */\n#define SOURCE_MUSIC_COUNT %d\nstatic const MusicTrack source_music_tracks[] = {\n'%len(tracks)+''.join('{%d,%d,%d},\n'%v for v in tracks)+'};\n')
    (a.evidence/'32x_music_cues.json').write_text(json.dumps(dict(donor_sha256=SHA,rate=RATE,cues=report,playable=len(tracks),pcm_bytes=len(data),dac_samples=sample_report,limitations='Nominal 60 Hz driver clock with original 8-bit global tempo carry/hold scheduling ($030AF8), preserving pitch and DAC sample rates. DAC retrigger scheduling, sample resampling and gain are adaptations. Padded samples omitted. PSG source envelopes and noise latches decoded; envelope updates are mapped to held note timing, not independently clocked on every stalled frame. FM instrument indexes and F0 vibrato timer arithmetic follow the original 68K routine; vibrato uses held-note frames and untied note resets, but full chip/driver scheduling, fade, special operators and various SFX commands remain incomplete.'),indent=2)+'\n')
if __name__=='__main__':main()
