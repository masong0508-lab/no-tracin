"""Whole-session playback, traffic cadence and driving-angle pavement coverage."""
import os, subprocess, tempfile, unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
DATA=Path(os.environ.get('RD_DATA',ROOT.parent/'PrivateBuildData')).resolve()
class ReplayTraffic(unittest.TestCase):
    def test_session_replay(self):
        with tempfile.TemporaryDirectory() as d:
            exe=Path(d)/'replay'
            subprocess.run(['cc','-O2','-DWITH_PRESENTATION','-DWITH_RD_SOURCE','-DWITH_RD_MODELS','-I'+str(ROOT/'src'),'-fsanitize=undefined','-fno-sanitize-recover=all',str(ROOT/'tests/replay_host.c'),str(ROOT/'src/replay.c'),'-o',str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
    @unittest.skipUnless((DATA/'racedrivin_scene_runtime.h').is_file(),'private source geometry required')
    def test_rd_traffic_cadence(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d);h=p/'gba_host.h';h.write_text((ROOT/'src/gba.h').read_text().replace('target("arm"), ',''));exe=p/'probe'
            subprocess.run(['cc','-O2','-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-include',str(h),'-I'+str(ROOT/'src'),'-I'+str(DATA),'-DWITH_RD_SOURCE','-DWITH_RD_MODELS','-DWITH_RD_SCENE_RUNTIME',str(ROOT/'tests/rd_traffic_cadence_host.c'),'-lm','-o',str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
    @unittest.skipUnless((DATA/'racedrivin_scene_runtime.h').is_file(),'private source geometry required')
    def test_drive_pavement(self):
        subprocess.run(['python3',str(ROOT/'tools/audit_rd_drive_pavement.py'),'--data',str(DATA)],check=True)
