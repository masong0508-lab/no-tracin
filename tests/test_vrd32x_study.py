"""Source-only terrain tests for the private 32X road-study renderer.

The fake 8x8 tile is explicitly synthetic: no Sega ROM-derived data is
shipped to public CI. Test production C height, surface and normal queries.
"""
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
import sys
sys.path.insert(0, str(ROOT / 'tools'))
from vrd32x_map_geometry import sampled_preview_bits


class RoadStudyTerrainTests(unittest.TestCase):
    def test_height_surface_normal_bounds_and_study_slot(self):
        cc = shlex.split(os.environ.get('HOST_CC', 'cc'))
        if not cc or not shutil.which(cc[0]):
            self.skipTest('C compiler unavailable')
        with tempfile.TemporaryDirectory(prefix='notracin-vrd-study-') as directory:
            temp = Path(directory)
            header = temp / 'gba_host.h'
            header.write_text((ROOT/'src/gba.h').read_text().replace('target("arm"), ', ''))
            heights = [10 + 4 * row + 3 * col for row in range(8) for col in range(8)]
            # The five optional-mode menu thumbnails are generated from
            # the same synthetic source mask as the production C fake tile.
            mask0 = [False] * (512 * 512)
            mask2 = [False] * (512 * 512)
            for row in range(8):
                for col in range(8):
                    mask0[row * 512 + col] = True
                    mask2[row * 512 + col] = not (row < 4 and col < 4)
            thumb0 = sampled_preview_bits(mask0, (0, 255, 0, 255))
            thumb2 = sampled_preview_bits(mask2, (0, 255, 0, 255))
            self.assertEqual(len(thumb0), len(thumb2))
            tile = temp / 'vrd32x_study_data.h'
            tile.write_text('''// SYNTHETIC ONLY. Sampled genuine source data is never committed.
static const u16 test_tile[4096] = { [0] = 1 };
static const u16 test_h[64] = { ''' + ', '.join(map(str, heights)) + ''' };
static const u16 test_h2[64] = { ''' + ', '.join(map(str, [90 - 4 * row - 3 * col for row in range(8) for col in range(8)])) + ''' };
static const u16 test_h3[64] = { ''' + ', '.join(map(str, [65535 if row < 4 and col < 4 else 10 + 4 * row + 3 * col for row in range(8) for col in range(8)])) + ''' };
static const u16 *const vrd_study_lookups[5] = { test_tile, test_tile, test_tile, test_tile, test_tile };
static const u16 *const vrd_study_heights[5] = { test_h, test_h2, test_h3, test_h, test_h };
static const u16 vrd_study_preview_bounds[5][4] = {
  {0,255,0,255}, {0,255,0,255}, {0,255,0,255},
  {0,255,0,255}, {0,255,0,255}
};
static const u8 source_thumb0[867] = { ''' + ','.join(map(str, thumb0)) + ''' };
static const u8 source_thumb2[867] = { ''' + ','.join(map(str, thumb2)) + ''' };
static const u8 *const vrd_study_preview_bits[5] = {
  source_thumb0, source_thumb0, source_thumb2, source_thumb0, source_thumb0
};
''')
            fixture = temp / 'verify.c'
            fixture.write_text(r'''
#include <assert.h>
#include "track.h"
#include "world.h"
#include "vrd32x_study.h"
const TrackDef g_tracks[TRACK_COUNT] = {0};
const TrackDef *g_track = 0;
int main(void) {
    s32 h=1,gx=1,gz=1;
    assert(vrd32x_study_slot() == -1);
    g_track = g_tracks + TRACK_VRD_FIRST;
    assert(vrd32x_study_slot() == 0);
    g_track = g_tracks + TRACK_VRD_FIRST + 4;
    assert(vrd32x_study_slot() == 4);
    // Source samples are at (16+32*col, 16+32*row). Check every integer
    // position between centers against the analytic plane, including seams.
    for (int z=16; z<=240; z++)
        for (int x=16; x<=240; x++)
            assert(vrd32x_study_height(0,x,z)==10*256+(3*(x-16)+4*(z-16))*8);
    assert(vrd32x_study_height(0,255,112) == 43*256);
    assert(vrd32x_study_height(0,256,96) == 0);
    assert(vrd32x_study_surface(0,255,96) == SURF_ROAD);
    assert(vrd32x_study_surface(0,256,96) == SURF_GRASS);
    // Negative grades are safe too; no unsigned wrap or truncated Q8.
    assert(vrd32x_study_height(1,128,128) == (90*256 - 49*128));
    // The containing cell is unsupported even though neighboring cells
    // have height. At the supported side of the edge keep its own sample.
    assert(vrd32x_study_height(2,127,127) == 0);
    assert(vrd32x_study_height(2,128,112) == 34*256);
    assert(vrd32x_study_surface(0,96,96) == SURF_ROAD);
    assert(vrd32x_study_ground_plane(0,112,112,8,&h,&gx,&gz));
    assert(h == 31*256 && gx == 24 && gz == 32);
    assert(vrd32x_study_ground_plane(0,128,128,8,&h,&gx,&gz));
    assert(h == 31*256 + 7*128 && gx == 24 && gz == 32);
    assert(vrd32x_study_ground_plane(1,128,128,8,&h,&gx,&gz));
    assert(h == 90*256 - 49*128 && gx == -24 && gz == -32);
    assert(!vrd32x_study_ground_plane(0,239,96,8,&h,&gx,&gz));
    assert(h == 0 && gx == 0 && gz == 0);
    assert(vrd32x_study_surface(0,260,96) == SURF_GRASS);
    assert(vrd32x_study_height(0,-32,96) == 0);
    assert(vrd32x_study_surface(0,16384,96) == SURF_GRASS);
    h=gx=gz=12345;
    assert(!vrd32x_study_ground_plane(0,10,10,24,&h,&gx,&gz));
    assert(h==0 && gx==0 && gz==0);
    assert(vrd32x_study_surface(5,96,96) == SURF_GRASS);
    // Production source-mask map: 8x8 genuine sample cells, never a
    // tile-wide filled rectangle. +Z is up; lower-left contains a genuine
    // synthetic 4x4 unsupported gap, all other quadrants contain road.
    static volatile u16 map_page[SCREEN_W * SCREEN_H / 2];
#define MAP_PIXEL(xx,yy) (((xx)&1) ? ((map_page[((yy)*SCREEN_W+(xx))/2]>>8)&255) : (map_page[((yy)*SCREEN_W+(xx))/2]&255))
    vrd32x_study_map(map_page,2,10,10,128,128,5);
    assert(MAP_PIXEL(10,10)==0);    // no drawing outside source aspect bounds
    assert(MAP_PIXEL(32,110)==0);   // unsupported lower-left source quadrant
    assert(MAP_PIXEL(32,35)==5);   // upper-left: original sample coverage
    assert(MAP_PIXEL(110,110)==5); // lower-right: original sample coverage
    assert(MAP_PIXEL(110,35)==5);  // upper-right: original sample coverage
    vrd32x_study_map(map_page,5,10,10,128,128,5); // invalid slot must be safe
    assert(MAP_PIXEL(32,110)==0);
    assert(MAP_PIXEL(110,35)==5);
    vrd32x_study_map(map_page,0,10,10,128,128,7);
    assert(MAP_PIXEL(32,110)==7); // true source coverage, not inherited hole
    for(s32 i=0;i<SCREEN_W*SCREEN_H/2;i++)map_page[i]=0;
    // The fixed 102x68 animated course menu must use only the ROM bitmap,
    // including authentic source-mask gaps despite no per-pixel tile reads.
    vrd32x_study_map(map_page,2,10,10,102,68,8);
    assert(MAP_PIXEL(40,60)==0);  // unsupported lower-left
    assert(MAP_PIXEL(40,30)==8);  // supported upper-left
    assert(MAP_PIXEL(80,60)==8);  // supported lower-right
    assert(MAP_PIXEL(80,30)==8);  // supported upper-right
    // Small animated dot must use the exact original asphalt bounding box,
    // not a new fake uniform-width route stroke or menu-border pixel.
    vrd32x_study_map_marker(map_page,2,10,10,102,68,128,128,13);
    assert(MAP_PIXEL(61,44)==13);
    assert(MAP_PIXEL(10,10)==0);
    vrd32x_study_map_marker(map_page,5,10,10,102,68,128,128,15);
    assert(MAP_PIXEL(61,44)==13);
    return 0;
}
''')
            cmd = cc + [
                '-std=c99', '-O2', '-ffunction-sections', '-fdata-sections',
                '-Wno-pointer-to-int-cast', '-fsanitize=shift,signed-integer-overflow',
                '-fno-sanitize-recover=all', '-include', str(header),
                '-DWITH_VR_ORIGINAL_TRACKS', '-DWITH_VRD_32X_TRACKS',
                '-I', str(temp), '-I', str(ROOT/'src'), '-Wl,--gc-sections',
                str(fixture), str(ROOT/'src/vrd32x_study.c'), '-o', str(temp/'verify'),
            ]
            p = subprocess.run(cmd, text=True, capture_output=True, timeout=30)
            self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
            p = subprocess.run([str(temp/'verify')], text=True, capture_output=True, timeout=15)
            self.assertEqual(p.returncode, 0, p.stdout + p.stderr)

    def test_optional_import_has_strict_version_gate(self):
        # Exact verified source identity is required before decoding.
        code = (ROOT/'tools/import_vrd_32x_explorer.py').read_text()
        self.assertIn("hashlib.sha256(source).hexdigest()!=ROM_SHA256", code)
        self.assertIn('original_source_route(', code)
        self.assertIn('authentic_ordered_main_road_geometry_verified=True', code)
        self.assertIn("'ORIGINAL_ORDERED_68000_SOURCE_ROAD_NOT_LAP_VERIFIED'", code)
        self.assertIn('lap_start_finish_verified=False', code)


if __name__ == '__main__':
    unittest.main()
