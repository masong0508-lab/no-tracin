"""Verify the owner-private original 32X pit model lists and timing."""
import hashlib, os, pathlib, struct, sys, unittest
ROOT=pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from extract_vrd32x_pit_crew import extract_crew, phase, complete_catalogue
class PitCrew(unittest.TestCase):
    def test_native_phase(self):
        self.assertEqual([phase(i) for i in range(6)],[0,0,0,0,0,1])
        self.assertEqual(set(phase(i) for i in range(120)),set(range(28)))
        self.assertEqual(phase(65535),27)
    @unittest.skipUnless(os.getenv('VR32X_ROM'),'requires exact private donor')
    def test_exact_pit_records(self):
        rom=pathlib.Path(os.environ['VR32X_ROM']).read_bytes()
        data=extract_crew(rom)
        self.assertEqual(len(data['lists']),4)
        self.assertTrue(all(len(a)==29 and all(len(b)==4 for b in a) for a in data['lists']))
        self.assertEqual(len(data['models']),128)
        self.assertEqual(sum(len(m['vertices']) for m in data['models'].values()),7704)
        self.assertEqual(sum(len(m['faces']) for m in data['models'].values()),3467)
        self.assertEqual(hashlib.sha256(struct.pack('>3h', *data['bases'][0])).hexdigest(),
                         '9f42c40cee61d07fb80033637b99c8d7f918e16eeb11d50ef259e2d3cedff532')
        self.assertEqual(hashlib.sha256(struct.pack('>8h', *data['offsets'][2])).hexdigest(),
                         'fd103253e26563dad54c804b3103be70f22e305fc613a38069de80324e2d5672')
        for p,m in data['models'].items():
            self.assertEqual(p,0x22000000+m['rom_offset'])
            self.assertEqual(m['raw_sha256'],hashlib.sha256(rom[m['rom_offset']:m['end_offset']]).hexdigest())
        self.assertEqual(max(len(m['vertices']) for m in data['models'].values()),94)
    @unittest.skipUnless(os.getenv('VR32X_ROM'),'requires exact private donor')
    def test_catalogue(self):
        rom=pathlib.Path(os.environ['VR32X_ROM']).read_bytes()
        c=complete_catalogue(rom)
        self.assertEqual(len(c['courses']),5)
        self.assertEqual([b['count'] for b in c['banks']],[26,23,23,24,45,172])
        self.assertTrue(all(p in c['models'] for p in extract_crew(rom)['models']))
        self.assertEqual(len(c['effect_tables']),5)
if __name__=='__main__':unittest.main()
