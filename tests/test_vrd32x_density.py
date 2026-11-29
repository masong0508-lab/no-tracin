"""Source-only validation of the optional double-density 32X collision raster.

A synthetic 16x16 source tile exercises the PRODUCTION GBA C elevation,
mask and slope queries without redistributing any Sega cartridge data.
"""
from pathlib import Path
import os, shlex, shutil, subprocess, tempfile, unittest

ROOT=Path(__file__).resolve().parents[1]

class NativeSourceDensityTests(unittest.TestCase):
    def test_32x_only_index_layout_and_hi_detail_surface(self):
        compiler=shlex.split(os.environ.get('HOST_CC','cc'))
        if not compiler or not shutil.which(compiler[0]):
            self.skipTest('No host C compiler')
        with tempfile.TemporaryDirectory(prefix='ntr-vrd32-hifi-') as dirname:
            temp=Path(dirname)
            orig=(ROOT/'src/gba.h').read_text()
            self.assertEqual(orig.count('target("arm"), '),1)
            (temp/'gba_host.h').write_text(orig.replace('target("arm"), ',''))
            values=[10+3*c+4*r for r in range(16) for c in range(16)]
            data='''// Synthetic only; never donor source bytes.
#define VRD_SAMPLE_SHIFT 4
#define VRD_TILE_SHIFT 4
#define VRD_TILE_AREA 256
static const u16 tiles[4096] = {[0] = 1};
static const u16 heights[256] = {''' + ','.join(map(str,values)) + '''};
static const u16 *const vrd_study_lookups[5] = {tiles,tiles,tiles,tiles,tiles};
static const u16 *const vrd_study_heights[5] = {heights,heights,heights,heights,heights};
static const u16 vrd_study_preview_bounds[5][4] = {{0,255,0,255},{0,255,0,255},{0,255,0,255},{0,255,0,255},{0,255,0,255}};
static const u8 test_preview[867] = {0};
static const u8 *const vrd_study_preview_bits[5] = {test_preview,test_preview,test_preview,test_preview,test_preview};
'''
            (temp/'vrd32x_study_data.h').write_text(data)
            fixture=r'''
#include <assert.h>
#include "track.h"
#include "world.h"
#include "vrd32x_study.h"
const TrackDef g_tracks[TRACK_COUNT]={0};
const TrackDef *g_track=0;
int main(void){
    s32 h=0,gx=0,gz=0;
    assert(TRACK_SET_COUNT==2 && TRACK_COUNT==8 && TRACK_VRD_FIRST==3);
    assert(TRACK_SET_VRD==1 && track_set_count(TRACK_SET_VRD)==5);
    g_track=g_tracks+TRACK_VRD_FIRST;
    assert(vrd32x_study_slot()==0);
    g_track=g_tracks+TRACK_VRD_FIRST+4;
    assert(vrd32x_study_slot()==4);
    assert(vrd32x_study_height(0,0,0)==10*256);
    assert(vrd32x_study_height(0,16,0)==13*256);
    assert(vrd32x_study_height(0,0,16)==14*256);
    assert(vrd32x_study_height(0,112,96)==55*256);
    assert(vrd32x_study_height(0,120,96)==55*256+3*128);
    assert(vrd32x_study_height(0,120,104)==55*256+7*128);
    assert(vrd32x_study_surface(0,255,64)==SURF_ROAD);
    assert(vrd32x_study_surface(0,256,64)==SURF_GRASS);
    assert(vrd32x_study_ground_plane(0,96,96,8,&h,&gx,&gz));
    assert(h==52*256 && gx==48 && gz==64);
    assert(!vrd32x_study_ground_plane(0,240,96,8,&h,&gx,&gz));
    assert(h==0 && gx==0 && gz==0);
    assert(vrd32x_study_height(0,-1,64)==0);
    assert(vrd32x_study_surface(5,100,100)==SURF_GRASS);
    return 0;
}
'''
            (temp/'verify.c').write_text(fixture)
            cmd=compiler+['-std=c99','-O2','-Wno-pointer-to-int-cast',
                          '-ffunction-sections','-fdata-sections',
                          '-fsanitize=shift,signed-integer-overflow',
                          '-fno-sanitize-recover=all','-include',str(temp/'gba_host.h'),
                          '-DWITH_VRD_32X_TRACKS','-I',str(temp),
                          '-I',str(ROOT/'src'),'-Wl,--gc-sections',
                          str(temp/'verify.c'),str(ROOT/'src/vrd32x_study.c'),
                          '-o',str(temp/'verify')]
            built=subprocess.run(cmd,text=True,capture_output=True,timeout=45)
            self.assertEqual(built.returncode,0,built.stdout+built.stderr)
            run=subprocess.run([str(temp/'verify')],text=True,capture_output=True,timeout=15)
            self.assertEqual(run.returncode,0,run.stdout+run.stderr)

    def test_original_eight_sample_grid_remains_available(self):
        code=(ROOT/'tools/import_vrd_32x_explorer.py').read_text()
        self.assertIn('choices=(8,16)',code)
        self.assertIn('default=8',code)
        self.assertIn("ROM_SHA256",code)

if __name__=='__main__':
    unittest.main()
