"""Compare the playable road queries to the 68000 classifier on a synthetic tile."""
import ctypes
import os
from pathlib import Path
import shlex
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.decode_vrd_32x_surface import RoadSurface
from test_vrd32x_exact_bsp import ALL, synthetic_group


class ExactContactTests(unittest.TestCase):
    def test_source_priority_gradients_and_subcell_holes(self):
        cc = shlex.split(os.environ.get('HOST_CC', 'cc'))
        if not shutil.which(cc[0]):
            self.skipTest('requires a host C compiler')
        try:
            import numpy
        except ImportError:
            self.skipTest('requires optional private-import dependency NumPy')
        from tools.vrd32x_contact import contact_header

        # A narrow high-priority strip within a sloped road with a sharp edge.
        def group(edges, ax, az, constant, shift):
            return synthetic_group(edges)[:18] + struct.pack('>5h', ax, az, constant, shift, 0)

        strip = group([(0,1,1,36,0), (0,1,0,44,0), (1,1,1,186,0), ALL], -16, 31, 1300, 128)
        road = group([(0,1,0,682,0), ALL, ALL, ALL], 17, -9, 500, 0)
        source = RoadSurface.__new__(RoadSurface)
        source.rom = struct.pack('>H', 1) + strip + road
        source.bank_start, source.limit_word, source.background = 0, 29, 29
        source.grid = [0] + [29]*4095
        bridge = RoadSurface.__new__(RoadSurface)
        bridge.rom = struct.pack('>H', 0) + group([ALL]*4,0,0,10000,128)
        bridge.bank_start, bridge.limit_word, bridge.background = 0, 15, 15
        bridge.grid = [0] + [15]*4095
        with tempfile.TemporaryDirectory() as work:
            work = Path(work)
            host_header = (ROOT/'src/gba.h').read_text()
            (work/'host.h').write_text(host_header.replace('target("arm"), ', '').replace('section(".iwram"), ', ''))
            (work/'vrd32x_study_data.h').write_text(contact_header(source, 'test', 0) +
                contact_header(bridge, 'vrd_contact_bridge', 0) + """
#define VRD_EXACT_CONTACTS 1
#define VRD_HAS_NATIVE_OVERPASS 1
#define VRD_HEIGHT_SCALE 32
static const u16 vrd_native_bridge_bounds[4] = {0,255,0,255};
static const VrdContactMap *const vrd_contact_maps[5] = {&test,&test,&test,&test,&test};
static const u16 sampled_tile[4096] = {1};
static const u16 lower_samples[64] = {[0 ... 63] = 72*32};
static const u16 upper_samples[64] = {[0 ... 63] = 151*32};
#define vrd_native_overpass_lookup sampled_tile
#define vrd_native_overpass_heights upper_samples
static const u16 *const vrd_study_lookups[5] = {sampled_tile,sampled_tile,sampled_tile,sampled_tile,sampled_tile};
static const u16 *const vrd_study_heights[5] = {lower_samples,lower_samples,lower_samples,lower_samples,lower_samples};
static const u16 vrd_study_preview_bounds[5][4] = {{0}};
static const u8 *const vrd_study_preview_bits[5] = {0};
""")
            (work/'vrd32x_study_tracks.h').write_text("""
static const TrackPt upper_route[] = {{.x=120,.z=80,.y=325,.len=1}};
#define VRD32X_STUDY_TRACK_DEFS [TRACK_VRD_FIRST+3] = {.pts=upper_route,.count=1,.lap=1}
""")
            (work/'api.c').write_text("""
#include "track.h"
#include "world.h"
#include "vrd32x_study.h"
__attribute__((visibility("default"))) int height(int x,int z){return vrd32x_study_height(0,x,z);}
__attribute__((visibility("default"))) int road(int x,int z){return vrd32x_study_surface(0,x,z)==SURF_ROAD;}
__attribute__((visibility("default"))) int bridge_contacts(void){
    s32 h, gx, gz;
    s32 top = 12*256+8*10000;
    vrd32x_study_set_height_reference(top);
    if (vrd32x_study_height_at_reference(3,160,80,0) >= top) return 0;
    if (!vrd32x_study_ground_plane(3,160,80,8,&h,&gx,&gz) || h!=top || gx || gz) return 0;
    vrd32x_study_set_height_reference(0);
    return !vrd32x_study_ground_plane(3,160,80,8,&h,&gx,&gz) && h==0 && gx==0 && gz==0;
}
__attribute__((visibility("default"))) int route_chooses_its_own_deck(void){
    s32 x,z,y,heading;
    s32 top=12*256+8*10000;
    vrd32x_study_set_height_reference(0);
    s32 lower=vrd32x_study_height(3,120,80);
    g_track=g_tracks+TRACK_VRD_FIRST+3;
    track_point(0,0,&x,&z,&y,&heading,0);
    g_track=0;
    return lower>0 && lower<top && x==120 && z==80 && y==top &&
           vrd32x_study_height(3,120,80)==lower;
}
static int drawn_heights;
s32 r_visible(s32 x,s32 z,s32 radius){return 1;}
void r_ground(const Vec3 *v,s32 n,u8 color){
    for(s32 i=0;i<n;i++){
        if(v[i].y==72)drawn_heights|=1;
        else if(v[i].y==151)drawn_heights|=2;
        else if(v[i].y!=0)drawn_heights|=4;
    }
}
__attribute__((visibility("default"))) int draw_layer_mask(void){
    drawn_heights=0;
    vrd32x_study_set_height_reference(72*256);
    vrd32x_study_draw(3,128,128,0);
    vrd32x_study_set_height_reference(0);
    return drawn_heights;
}
""")
            lib = work/'contact.so'
            subprocess.run(cc+['-O2','-shared','-fPIC','-ffunction-sections','-fdata-sections',
                               '-fvisibility=hidden','-Wl,--gc-sections','-Wno-pointer-to-int-cast',
                               '-DWITH_VRD_32X_TRACKS','-include',str(work/'host.h'),
                               '-I'+str(ROOT/'src'),'-I'+str(work),str(work/'api.c'),
                               str(ROOT/'src/vrd32x_study.c'),str(ROOT/'src/track.c'),'-o',str(lib)],check=True)
            api = ctypes.CDLL(str(lib))
            self.assertEqual(api.bridge_contacts(), 1)
            self.assertEqual(api.route_chooses_its_own_deck(), 1, 'Highland staging must use its own route height')
            self.assertEqual(api.draw_layer_mask(), 3, 'Packed legacy samples must draw both decks at world height')
            for z in range(256):
                for x in range(256):
                    hit = source.sample_local(0, 0, 2*x, 2*z)
                    self.assertEqual(api.road(x,z), hit is not None)
                    expected = 0 if hit is None else max(8*256,min(800*256,12*256+8*hit.height))
                    self.assertEqual(api.height(x,z), expected, (x,z))
            for x,z in ((-1,0),(256,0),(0,256),(16384,16384)):
                self.assertEqual(api.road(x,z), 0)
                self.assertEqual(api.height(x,z), 0)


if __name__ == '__main__':
    unittest.main()
