"""Every source face keeps winding, area, material and original vertex IDs."""
import json,os,sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from rd_polygon_topology import tessellate,planar_projection,area,cross
from export_racedrivin_models import render_faces
class Topology(unittest.TestCase):
    @unittest.skipUnless((Path(os.environ.get('RD_DATA','../PrivateBuildData'))/'racedrivin_models.json').is_file(),'private source model bank required')
    def test_native_bank(self):
        p=json.loads((Path(os.environ.get('RD_DATA','../PrivateBuildData'))/'racedrivin_models.json').read_text());changed=[];n=0
        for m in p['models']:
            expected=[]
            for j,f in enumerate(m['faces']):
                ix=f['indices'];k=len(ix)
                if k==2:continue
                out=tessellate(m['vertices'],ix);v=planar_projection(m['vertices'],ix);vmap=dict(zip(ix,v));a=area(v)
                self.assertEqual(sum(area([vmap[i] for i in poly]) for poly in out),a)
                for poly in out:
                    self.assertTrue(set(poly)<=set(ix));q=[vmap[i] for i in poly]
                    self.assertTrue(area(q)*a>=0)
                    self.assertTrue(all(cross(q[i-1],q[i],q[(i+1)%len(q)])*a>=0 for i in range(len(q))))
                old=[ix] if k<=4 else [[ix[0],ix[l],ix[l+1]] for l in range(1,k-1)]
                if old!=out:changed.append((m['id'],j))
                expected.extend((q,f['material']) for q in out);n+=1
            self.assertEqual(list(render_faces(m)),expected)
        self.assertEqual(changed,[(68,52),(68,53),(70,52),(70,53),(71,67)])
        print(f'PASS {n} native polygon topology/material checks, {len(changed)} corrected concave faces')
if __name__=='__main__':unittest.main()
