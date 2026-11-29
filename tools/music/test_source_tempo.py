#!/usr/bin/env python3
"""Verify source header and fixed tempo carry schedule, without sound emulation."""
import sys,struct,json
from pathlib import Path
from extract_source_music import source_frame_map,sha,SHA
rom=Path(sys.argv[1]).read_bytes();assert sha(rom)==SHA
# Exact opcodes in the source driver: ADD.B D0,1(A6), BCC, then
# iterate ten channel slots and ADDQ.B #1,$0E(A0) when active.
assert sha(rom[0x30af8:0x30b1c]) == 'a7f2deaad7e0490a4c3e6c48f698c4f665c71c4fc8fa2bbe2d4b1e9573e9efa7'
# The formula is an independent closed-form count of non-carry ticks.
# For elapsed frames n, carry count is floor((phase + n*tempo)/256).
count=0
for tempo in range(256):
    frames=source_frame_map(tempo,512)
    for t,f in enumerate(frames):
        assert f-(tempo+f*tempo)//256==t,(tempo,t,f)
        if f:assert (f-1)-(tempo+(f-1)*tempo)//256==t-1
        count+=1
print(f'PASS {count} exact carry schedule checks across all 256 tempo bytes')
if len(sys.argv)>2:
    report=json.loads(Path(sys.argv[2]).read_text());assert report['playable']==30
    pcm=Path(sys.argv[3]).read_bytes();assert len(pcm)==report['pcm_bytes']
    off=0
    for i,c in enumerate(report['cues']):
        base=struct.unpack_from('>I',rom,0x32ab8+4*i)[0]-0x880000
        assert c['global_tempo_raw']==rom[base+5]
        assert c['duration_frames']==source_frame_map(rom[base+5],c['logical_duration_ticks'])[-1]
        assert c['samples']%16==0 and sha(pcm[off:off+c['samples']])==c['pcm_sha256']
        off+=c['samples']+32768
        assert pcm[off-32768:off]==bytes(32768)
        print(f"cue {c['id']} tempo={rom[base+5]} logical={c['logical_duration_ticks']} frames={c['duration_frames']} seconds={c['samples']/16384:.2f}")
    assert off==len(pcm)
    print('PASS all 30 cue timing/PCM integrity checks')
