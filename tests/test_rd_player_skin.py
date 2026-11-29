"""Verify source-car binding without substituting procedural geometry."""
import json, os, re, sys, unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from build_rd_player_skin import build_skin, REST, WHEEL_RANGES, RIM_RANGES
from rd_polygon_topology import tessellate

DATA=Path(os.environ.get('RD_DATA','../PrivateBuildData'))
class TestSkin(unittest.TestCase):
    def setUp(self):
        path=DATA/'racedrivin_models.json'
        self.data=json.loads(path.read_text()) if path.is_file() else None
    @unittest.skipUnless((DATA/'racedrivin_models.json').is_file(),'private source model bank required')
    def test_rest_pose_exact(self):
        src=Path('src/softbody.c').read_text().split('static const s8 rest[NN][3] = {')[1].split('};')[0]
        rest=[tuple(map(int,x)) for x in re.findall(r'\{\s*(-?\d+),\s*(-?\d+),\s*(-?\d+)\s*\}',src)]
        self.assertEqual(rest,list(REST))
        for mid in self.data['player_model_ids']:
            model=self.data['models'][mid-1];skin=build_skin(model)
            self.assertEqual(len(skin['vertices']),len(model['vertices']))
            for p,v in zip(model['vertices'],skin['vertices']):
                a,b,w=v['nodes'];coords=[(p[0]-skin['center_x'])*320,p[1]*320,p[2]*320]
                self.assertEqual(v['coords'],coords)
                self.assertEqual([REST[b][k]*256+(REST[a][k]-REST[b][k])*w+v['offset'][k] for k in range(3)],coords)
                self.assertTrue(0<=w<=256)
    @unittest.skipUnless((DATA/'racedrivin_models.json').is_file(),'private source model bank required')
    def test_all_wheels_and_polygons(self):
        for mid in self.data['player_model_ids']:
            model=self.data['models'][mid-1];skin=build_skin(model)
            self.assertEqual({v['wheel'] for v in skin['vertices'] if v['wheel']>=0},{0,1,2,3})
            self.assertEqual({v['wheel'] for v in skin['vertices'] if v['rim']},{0,1,2,3})
            self.assertTrue(all((not v['rim']) or v['wheel']>=0 for v in skin['vertices']))
            self.assertEqual([q for f in model['faces'] for q in tessellate(model['vertices'],f['indices'])],[f[0] for f in skin['faces']])
            self.assertTrue(all(max(f[0])<len(model['vertices']) for f in skin['faces']))
    def test_input_validation(self):
        with self.assertRaises(ValueError):build_skin({'id':1,'vertices':[],'faces':[]})
if __name__=='__main__':unittest.main()
