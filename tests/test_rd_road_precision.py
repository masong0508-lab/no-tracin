"""Original half-unit road vertices, without modifying collision geometry."""
import json, os, pathlib, subprocess, tempfile, unittest
ROOT=pathlib.Path(__file__).resolve().parents[1]
DATA=pathlib.Path(os.environ.get('RD_DATA',ROOT.parent/'PrivateBuildData'))
class RdRoadPrecision(unittest.TestCase):
    @unittest.skipUnless((DATA/'racedrivin_manifest.json').exists(),'private map data required')
    def test_source_half_units_and_runtime_selection(self):
        with tempfile.TemporaryDirectory() as d:
            p=pathlib.Path(d); header=p/'racedrivin_road_precision.h'
            subprocess.run(['python3',str(ROOT/'tools/extract_rd_road_precision.py'),str(DATA/'racedrivin_manifest.json'),str(header)],check=True)
            self.assertEqual(header.read_bytes(),(DATA/header.name).read_bytes())
            exe=p/'host'
            subprocess.run(['cc','-O2','-DWITH_RD_SOURCE','-DWITH_PRESENTATION','-DWITH_RD_ROAD_PRECISION','-I'+str(ROOT/'src'),'-I'+str(p),'-I'+str(DATA),'-ffunction-sections','-fdata-sections','-Wl,--gc-sections',str(ROOT/'tests/rd_road_precision_host.c'),'-lm','-o',str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
