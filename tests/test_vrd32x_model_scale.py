"""Owner-local donor regression: don't resize the original car classes independently."""
import os
from pathlib import Path
import sys
import tempfile
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from build_vrd32x_stunt_vehicle import generate as stunt_generate
from build_vrd32x_race_vehicles import generate as race_generate
from build_vrd32x_vehicle import SCALE

DATA=Path(os.environ.get('RD_DATA','../PrivateBuildData'))
@unittest.skipUnless(os.environ.get('VR32X_ROM') and (DATA/'vrd32x_sh2_scene_data.h').is_file(), 'original Deluxe cartridge and owner-private source data required')
class ModelScale(unittest.TestCase):
    def test_consistent_scale_and_model_bank(self):
        rom=Path(os.environ['VR32X_ROM']).read_bytes()
        with tempfile.TemporaryDirectory() as td:
            td=Path(td)
            stunt=stunt_generate(rom,td/'stunt.h')
            race=race_generate(rom,(DATA/'vrd32x_sh2_scene_data.h').read_text(),(DATA/'vrd32x_background_data.h').read_text(),td/'race.h')
            self.assertEqual([r['scale'] for r in stunt],[SCALE]*3)
            self.assertEqual([r['scale'] for r in race],[SCALE]*3)
            self.assertEqual([r['faces'] for r in stunt],[183,182,175])
            self.assertEqual([r['faces'] for r in stunt],[r['player_faces'] for r in race])
            # Native stock body is wider and longer than the Formula; no equal-length normalization.
            lengths=[r['bounds'][2][1]-r['bounds'][2][0] for r in stunt]
            widths=[r['bounds'][0][1]-r['bounds'][0][0] for r in stunt]
            self.assertGreater(lengths[1],lengths[0]+5)
            self.assertGreater(widths[1],widths[0])
            self.assertEqual((td/'stunt.h').read_bytes(),(DATA/'vrd32x_stunt_vehicle_data.h').read_bytes())
            self.assertEqual((td/'race.h').read_bytes(),(DATA/'vrd32x_race_vehicle_data.h').read_bytes())
            for r in race:
                self.assertEqual(len(r['source_offsets']),12)
                self.assertEqual(len(r['rival_faces']),12)
                self.assertLessEqual(r['max_rival_vertices'],280)
if __name__=='__main__':unittest.main()
