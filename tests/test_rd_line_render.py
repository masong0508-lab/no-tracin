#!/usr/bin/env python3
"""Exercise production Mode 4 line clipping/pixel writes on a guarded host page."""
import ctypes as C,random,re,subprocess,tempfile,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
HOST=r'''
#include "gba.h"
#include <assert.h>
#include <string.h>
u16 host_palette[256];
void hspan(volatile u16 *p,s32 count,u32 value){while(count-->0)*p++=(u16)value;}
static u32 storage[240*160/4+32];
void draw(const s32 *pts,int count,int half,u8 *out,int withlines){
    static int ready=0;if(!ready){r_init();ready=1;}
    for(int j=0;j<(int)(sizeof(storage)/4);j++)storage[j]=0xdeadbeef;
    r_set_half_lines(half);r_set_far(2400,2400,550,850);
    Camera cam={0,40,0,0,0};r_begin((u16*)(storage+16),&cam);
    if(withlines)for(int i=0;i<count;i++){
        Vec3 a={pts[6*i],pts[6*i+1],pts[6*i+2]},b={pts[6*i+3],pts[6*i+4],pts[6*i+5]};
        extern void r_source_line_cam(const Vec3 *,const Vec3 *,u8);
        r_source_line_cam(&a,&b,48);
    }
    r_flush();
    for(int i=0;i<16;i++){assert(storage[i]==0xdeadbeef);assert(storage[240*160/4+16+i]==0xdeadbeef);}
    memcpy(out,storage+16,240*160);
}
'''
class Lines(unittest.TestCase):
    def test_render(self):
        with tempfile.TemporaryDirectory() as t:
            t=Path(t);h=(ROOT/'src/gba.h').read_text();h=re.sub(r'^#define IWRAM_CODE.*$','#define IWRAM_CODE',h,flags=re.M);h=re.sub(r'^#define EWRAM_BSS.*$','#define EWRAM_BSS',h,flags=re.M);h=re.sub(r'^#define PAL_BG.*$','extern u16 host_palette[256];\n#define PAL_BG host_palette',h,flags=re.M);(t/'gba.h').write_text(h)
            s=(ROOT/'src/render.c').read_text();s=re.sub(r'(static void fill32\([^\n]*\)\n\{).*?\n\}',r'\1\n    volatile u32 *p=dst;while(words--)*p++=value;\n}',s,count=1,flags=re.S);s=re.sub(r'(static void copy16\([^\n]*\)\n\{).*?\n\}',r'\1\n    while(halfwords--)*dst++=*src++;\n}',s,count=1,flags=re.S);(t/'render.c').write_text(s);(t/'host.c').write_text(HOST)
            subprocess.run(['cc','-O2','-fPIC','-shared','-DWITH_RD_MODELS','-I',str(ROOT/'src'),str(t/'render.c'),str(t/'host.c'),'-o',str(t/'host.so')],check=True)
            lib=C.CDLL(str(t/'host.so'));draw=lib.draw;draw.argtypes=[C.POINTER(C.c_int32),C.c_int,C.c_int,C.c_void_p,C.c_int]
            def run(lines,half,active=1):
                a=(C.c_int32*(6*len(lines)))(*(v for p in lines for v in p));o=(C.c_ubyte*38400)();draw(a,len(lines),half,o,active);return bytes(o)
            base=run([],0);horizontal=run([(-500,0,150,500,0,150)],0);self.assertEqual(horizontal[80*240:81*240],bytes([48])*240);self.assertEqual(horizontal[:80*240],base[:80*240]);self.assertEqual(horizontal[81*240:],base[81*240:])
            self.assertEqual(run([(0,0,-25,50,50,10)],0),base)
            self.assertNotEqual(run([(0,0,-10,80,40,200)],0),base)
            rng=random.Random(7077);tested=0
            for batch in range(32):
                lines=[tuple(rng.randrange(-20000,20001) if k%3!=2 else rng.randrange(-500,3000) for k in range(6)) for _ in range(160)]
                full=run(lines,0);half=run(lines,1)
                for y in range(0,160,2):self.assertEqual(full[y*240:(y+1)*240],half[y*240:(y+1)*240]);self.assertEqual(half[y*240:(y+1)*240],half[(y+1)*240:(y+2)*240])
                tested+=len(lines)
            print(f'PASS {tested} random clipped source lines, guarded framebuffer and exact retained Full/Turbo rows')
if __name__=='__main__':unittest.main()
