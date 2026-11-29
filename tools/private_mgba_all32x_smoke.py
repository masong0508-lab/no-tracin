#!/usr/bin/env python3
"""Optional user-local mGBA 0.10.x cartridge-input smoke tests for all five 32X slots.

This harness targets the version-specific portable libmgba.so.0.10 release
published by No Tracin's portable-mgba GitHub workflow. It reads mCore v0.10
function pointers from audited public-layout offsets; it never writes emulated
RAM, source ROM bytes, graphics tables, or save records. It is NOT intended
as a generic libmgba ABI wrapper. Refuse anything other than the exact core
version after a known test-run comparison.
"""
from __future__ import annotations
import argparse, ctypes as C, json, hashlib
from pathlib import Path

SCREEN_W, SCREEN_H = 240, 160
KEY_A, KEY_START, KEY_RIGHT, KEY_L = 1, 8, 16, 512

# mCore 0.10.5 ELF x86-64 ABI offsets; cross-checked with the project's
# original controller-only C harness binary. This local smoke tool does not
# modify the guest GBA memory; source environment remains untrusted.
LOGGER_FN = C.CFUNCTYPE(None,C.c_void_p,C.c_int,C.c_int,C.c_char_p,C.c_void_p)
class MLogger(C.Structure):
    _fields_ = [('log',LOGGER_FN),('filter',C.c_void_p)]

OFF = dict(init=0x12F0, deinit=0x12F8, load_config=0x1318,
           video=0x1330, audio=0x1358, reset=0x13D0, frame=0x13D8,
           keys=0x1408, frames=0x1428, read32=0x1468)

class Emulator:
    def __init__(self, dll, rom, video_path=None):
        self.dll = C.CDLL(str(dll))
        self.errors=0
        def log_cb(logger,category,level,fmt,args):
            if level & 3: self.errors+=1  # mLOG_FATAL|mLOG_ERROR
        self._log_cb=LOGGER_FN(log_cb)
        self._logger=MLogger(self._log_cb,None)
        self.dll.mLogSetDefaultLogger.argtypes=[C.POINTER(MLogger)]
        self.dll.mLogSetDefaultLogger(C.byref(self._logger))
        self.dll.mCoreFind.argtypes=[C.c_char_p]
        self.dll.mCoreFind.restype=C.c_void_p
        self.dll.mCoreInitConfig.argtypes=[C.c_void_p,C.c_char_p]
        self.dll.mCoreConfigSetDefaultIntValue.argtypes=[C.c_void_p,C.c_char_p,C.c_int]
        self.dll.mCoreLoadFile.argtypes=[C.c_void_p,C.c_char_p]
        self.dll.mCoreLoadFile.restype=C.c_bool
        self.ptr=self.dll.mCoreFind(str(rom).encode())
        if not self.ptr:
            raise RuntimeError('mGBA could not open a GBA core')
        self._fns={}
        self.screen=(C.c_uint32*(SCREEN_W*SCREEN_H))()
        if not self._fn('init',C.c_bool) (self.ptr):
            raise RuntimeError('mGBA core init failed')
        self.dll.mCoreInitConfig(self.ptr,None)
        for name,value in ((b'skipBios',1),(b'useBios',0),(b'idleOptimization',0)):
            self.dll.mCoreConfigSetDefaultIntValue(self.ptr+C.c_size_t(0x1080).value, name, value)
        self._fn('load_config',None,C.c_void_p)(self.ptr,self.ptr+0x1080)
        self._fn('video',None,C.POINTER(C.c_uint32),C.c_size_t)(self.ptr,self.screen,SCREEN_W)
        self._fn('audio',None,C.c_size_t)(self.ptr,1024)
        if not self.dll.mCoreLoadFile(self.ptr,str(rom).encode()):
            raise RuntimeError('mGBA load of private game image failed')
        self._fn('reset',None)(self.ptr)
    def _fn(self,name,restype,*args):
        key=(name,restype,args)
        if key not in self._fns:
            addr=C.c_void_p.from_address(self.ptr+OFF[name]).value
            if not addr: raise RuntimeError(f'null mGBA core function {name}')
            self._fns[key]=C.CFUNCTYPE(restype,C.c_void_p,*args)(addr)
        return self._fns[key]
    def run(self,n,keys=0):
        self._fn('keys',None,C.c_uint32)(self.ptr,keys)
        frame=self._fn('frame',None)
        for _ in range(n): frame(self.ptr)
    def tap(self,keys): self.run(12,keys);self.run(30,0)
    def read32(self,addr):
        return self._fn('read32',C.c_uint32,C.c_uint32)(self.ptr,addr)
    def frames(self): return self._fn('frames',C.c_uint32)(self.ptr)
    def capture(self,path):
        from PIL import Image
        # mGBA color_t: low byte red, next green, next blue.
        buf=bytearray(3*SCREEN_W*SCREEN_H)
        for i,p in enumerate(self.screen):
            buf[3*i]=p&255;buf[3*i+1]=(p>>8)&255;buf[3*i+2]=(p>>16)&255
        Image.frombytes('RGB',(SCREEN_W,SCREEN_H),bytes(buf)).save(path)
    def close(self):
        self._fn('deinit',None)(self.ptr)
        self.dll.mLogSetDefaultLogger(None)


def run_all(rom,lib,draw_addr,race_addr,output,slots):
    output.mkdir(parents=True,exist_ok=True)
    result=[]
    for slot in slots:
        e=Emulator(lib,rom)
        try:
            e.run(180)
            title_draws=e.read32(draw_addr)
            if title_draws <10:
                raise AssertionError('title did not render')
            e.run(12,KEY_START); e.run(60,0)
            e.run(12,KEY_A); e.run(80,0)
            for _ in range(slot):e.tap(KEY_RIGHT)
            e.capture(output / f'slot{slot}-preview.png')
            e.run(12,KEY_A);e.run(45,0)
            track=e.read32(race_addr+4)
            if track != 3+slot:raise AssertionError(f'Slot {slot} selected track {track}, expected {3+slot}')
            before_draw=e.read32(draw_addr)
            before_progress=C.c_int32(e.read32(race_addr+12)).value
            e.run(760,KEY_A)
            after_draw=e.read32(draw_addr)
            after_progress=C.c_int32(e.read32(race_addr+12)).value
            e.capture(output / f'slot{slot}-driving.png')
            if e.errors: raise AssertionError(f'Slot {slot} emulator logged {e.errors} fatal/error events')
            if after_draw <= before_draw+20:
                raise AssertionError(f'Slot {slot} render stall {before_draw}->{after_draw}')
            if after_progress <= before_progress:
                raise AssertionError(f'Slot {slot} no drivable progress {before_progress}->{after_progress}')
            fps=(after_draw-before_draw)/(760/59.7275)
            row=dict(slot=slot,track_id=track,title_draws=title_draws,
                     driving_draws=after_draw-before_draw,
                     driving_video_frames=760,
                     displayed_frames_per_emulated_second=round(fps,4),
                     source_progress_before=before_progress,
                     source_progress_after=after_progress,
                     displayed_framebuffer_sha256=hashlib.sha256(bytes(e.screen)).hexdigest(),
                     test='passed',controller_only=True,guest_ram_writes=False)
            result.append(row)
            print('PASS SLOT',slot,'draws',row['driving_draws'],'FPS',row['displayed_frames_per_emulated_second'],flush=True)
        finally:e.close()
    (output/'evidence.json').write_text(json.dumps(result,indent=2)+'\n')
    return result

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--rom',type=Path,required=True)
    p.add_argument('--dll',type=Path,required=True)
    p.add_argument('--draw-address',type=lambda x:int(x,0),required=True)
    p.add_argument('--race-address',type=lambda x:int(x,0),required=True)
    p.add_argument('--output',type=Path,required=True)
    p.add_argument('--slots',type=int,nargs='*',default=list(range(5)))
    args=p.parse_args()
    run_all(args.rom,args.dll,args.draw_address,args.race_address,args.output,args.slots)
