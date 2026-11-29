import unittest,os,sys,struct,json
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from export_racedrivin_models import decode_model,extract
class TestModelBank(unittest.TestCase):
 def test_synthetic_polygon_and_line(self):
  data=struct.pack('>6H',3,1,2,1,0,0)+struct.pack('>12h',0,0,0,1,0,0,0,1,0,0,0,16384)+bytes([3,3,0,1,2,9,2,3,1,2,5])
  m=decode_model(data,1,0,len(data));self.assertEqual(m['faces'][0]['indices'],[0,1,2]);self.assertEqual(m['faces'][1]['material'],5);self.assertEqual(len(m['auxiliary']),1)
  with self.assertRaises(ValueError):decode_model(data[:-1],1,0,len(data)-1)
  bad=bytearray(data);bad[38]=3
  with self.assertRaises(ValueError):decode_model(bad,1,0,len(bad))
 def test_exact_donor(self):
  if not os.environ.get('RD_ROM'):self.skipTest('private donor not supplied')
  d=extract(Path(os.environ['RD_ROM']).read_bytes());self.assertEqual(len(d['models']),119);self.assertEqual([len(x['instances']) for x in d['maps']],[109,96,39]);self.assertEqual(d['player_model_ids'],[68,69,70]);self.assertEqual(sum(len(m['faces']) for m in d['models']),2058)
if __name__=='__main__':unittest.main()
