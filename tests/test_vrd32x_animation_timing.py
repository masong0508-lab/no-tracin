"""Verify source-frame cadence and donor camera/approach records."""
import os, pathlib, subprocess, tempfile, unittest, sys
ROOT=pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
class AnimationTiming(unittest.TestCase):
    def test_nominal_clock(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=pathlib.Path(tmp); src=p/'clock.c'; exe=p/'clock'
            src.write_text(r'''#include <stdint.h>
#include <assert.h>
typedef uint32_t u32;
#include "vrd32x_timing.h"
int main(void){
    for(u32 t=0;t<6000;t++){
        assert(vrd_source_step(t)==t/3);
        assert(vrd_source_gate_frame(vrd_source_step(t))==(t/6)%6);
    }
    assert(VRD_SOURCE_TICKS_PER_STEP==3);
    assert(vrd_source_step(360)==120);
    return 0;
}''')
            subprocess.run(['cc','-std=c99','-Wall','-Werror','-I',str(ROOT/'src'),str(src),'-o',str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
    def test_clock_is_used_in_both_runtime_paths(self):
        main=(ROOT/'src/main.c').read_text();scene=(ROOT/'src/vrd32x_sh2_scene.c').read_text()
        self.assertIn('elapsed/(VRD_SOURCE_TICKS_PER_STEP*STEP_CYCLES)',main)
        self.assertIn('source_step*VRD_SOURCE_TICKS_PER_STEP',main)
        self.assertIn('source_tick=vrd_source_step(tick)',scene)
        self.assertIn('vrd_source_gate_frame(source_tick)',scene)
    @unittest.skipUnless(os.getenv('VR32X_ROM'),'requires owner-private donor')
    def test_actual_donor_camera_and_approach(self):
        from extract_vrd32x_animation_timing import extract
        import hashlib
        rom=pathlib.Path(os.environ['VR32X_ROM']).read_bytes(); d,raw=extract(rom)
        self.assertEqual(d['nominal_game_hz'],20)
        self.assertEqual(d['cadence_display_intervals'],3)
        self.assertEqual(len(d['camera_banks']),3)
        for b in d['camera_banks']:
            self.assertEqual(len(b['pointer_table']),32)
            self.assertEqual(len(b['unique_sequences']),24)
            for a in b['unique_sequences']:
                self.assertEqual(len(a['stored_pairs']),21)
                self.assertEqual(a['playback_pairs'],a['stored_pairs'][:0:-1])
        self.assertEqual([sum(p['source_pit_road'] for p in row) for row in d['pit_targets'][:5]],[4,0,4,1,0])
        self.assertEqual(len(d['initial_pose_banks']),3)
        self.assertTrue(all(len(b['selectors'])==3 for b in d['initial_pose_banks']))
        for block in d['raw_blocks']:
            a=block['archive_offset'];o=block['rom_offset'];n=block['length'];self.assertEqual(raw[a:a+n],rom[o:o+n]);self.assertEqual(hashlib.sha256(raw[a:a+n]).hexdigest(),block['sha256'])
if __name__=='__main__':unittest.main()
