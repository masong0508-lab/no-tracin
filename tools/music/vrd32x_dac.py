"""Read the exact owner ROM's 32X Z80 DAC sample table.

The original Z80 code at cartridge $31688 starts an accumulator at 0x80,
adds two nonlinear deltas per packed byte, and uses the volume lookup page
at $31915. The timing model comes from the instruction-level probe (not
hardware clock measurement). Padded/unavailable sample ranges are excluded.
The offline music mixer is a mono, retriggerable adaptation, not an exact
simulation of the original 68K/Z80 bus arbitration.
"""
import hashlib,struct,math
import numpy as np
Z80_HZ=3579545
SHA='cc2917895842ba42ce871a07a327c5467a5b5df8b7999ccc4b7b5bea9d4caf6b'
def load_samples(rom):
    if hashlib.sha256(rom).hexdigest()!=SHA:raise ValueError('unsupported 32X donor')
    program=rom[0x31688:0x31915];table=rom[0x31915:0x32915]
    deltas=np.frombuffer(program[0xf5:0x105],np.uint8).astype(np.int32)
    assert list(deltas)==[0,1,2,4,8,16,32,64,128,255,254,252,248,240,224,192]
    samples={};report=[]
    for i in range(49):
        ptr=struct.unpack_from('<H',program,0x105+2*i)[0]
        assert ptr==0x167+i*6
        delay,bank,n,start=struct.unpack_from('<BBHH',program,ptr)
        address=((bank|0x100)<<15)+(start&0x7fff)
        if not 0x880000<=address<0x900000:raise ValueError("DAC sample outside mapped bank window")
        offset=address-0x880000
        raw=rom[offset:offset+n]
        if not 0<delay<=32 or start<0x8000 or len(raw)!=n or n==0 or address+n>0x900000:raise ValueError('invalid DAC descriptor')
        a=np.frombuffer(raw,np.uint8);q=np.empty(n*2,np.int32)
        q[::2]=deltas[a>>4];q[1::2]=deltas[a&15]
        accum=((128+np.cumsum(q))&255).astype(np.uint8)
        # The program has alternating inner-loop costs of 155+13*d and
        # 256+13*d cycles. Bank crossings add a one-time overhead; preserve
        # the decoded samples, approximate the rate using their average.
        period=205.5+13*delay
        # Long runs of FF are ROM padding here, not a valid audio waveform.
        # The cutoff is deliberately conservative; do not fill the gap with
        # a guessed instrument or reinterpret it as silence in the donor.
        pad=bytes([255])*256 in raw
        meta=dict(id=f'{0x81+i:02X}',offset=offset,encoded_bytes=n,decoded_samples=2*n,delay=delay,nominal_sample_rate=Z80_HZ/period,encoded_sha256=hashlib.sha256(raw).hexdigest(),decoded_sha256=hashlib.sha256(accum.tobytes()).hexdigest(),available=not pad)
        if pad:meta['reason']='contains >=256 consecutive FF bytes; omitted from preview'
        report.append(meta)
        if not pad:samples[0x81+i]=(accum,period,table)
    return samples,report

def pcm_sample(sample,volume,rate):
    accum,period,table=sample
    lookup=np.frombuffer(table[volume*256:(volume+1)*256],np.uint8)
    y=lookup[accum].astype(np.float64)-128
    # Hardware holds each DAC sample between writes. Interpolate the
    # alternating source interval timing, then remove DC and smooth ends.
    dt0=period-50.5;dt1=period+50.5
    j=np.arange(len(y));time=(j//2)*(dt0+dt1)+(j%2)*dt0
    x=np.arange(max(1,math.ceil((time[-1]+dt1)*rate/Z80_HZ)))*Z80_HZ/rate
    y=np.interp(x,time,y)
    # Modest DC rejection, without renormalizing the donor's volume scale.
    y-=np.mean(y)
    return y

def mix_dac(events,samples,n,rate):
    """Mix at most one sample at a time, retaining source event positions.

    Nominal 60Hz sequence ticks; each new sample command retriggers the
    adapted DAC voice. No DAC music is inserted where source bytes are padded.
    """
    audio=np.zeros(n,np.float64);commands=[(t,a) for t,c,k,a in events if c==0 and k=='dac'];commands.sort(key=lambda x:x[0]);cache={};played=0;omitted={}
    for i,(tick,(cmd,vol)) in enumerate(commands):
        if cmd not in samples:omitted[f'{cmd:02X}']=omitted.get(f'{cmd:02X}',0)+1;continue
        start=round(tick*rate/60)
        end=min(n,round(commands[i+1][0]*rate/60) if i+1<len(commands) else n)
        key=(cmd,vol)
        if key not in cache:cache[key]=pcm_sample(samples[cmd],vol,rate)
        wave=cache[key][:max(0,end-start)].copy()
        if start>=n or len(wave)==0:continue
        # Short smooth attack/release suppresses discontinuities at retriggers.
        k=min(32,len(wave)//2)
        if k:fade=np.linspace(0,1,k);wave[:k]*=fade;wave[-k:]*=fade[::-1]
        audio[start:start+len(wave)]+=wave*0.32;played+=1
    return audio,dict(commands=len(commands),mixed=played,omitted=omitted,peak=float(np.max(np.abs(audio))))
