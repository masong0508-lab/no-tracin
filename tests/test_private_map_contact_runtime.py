"""Full owner-private runtime collision tests, using generated asset tables."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
DATA = Path(os.environ.get('RD_DATA', ROOT.parent / 'PrivateBuildData')).resolve()
CC = shutil.which(os.environ.get('HOST_CC', 'cc'))

@unittest.skipUnless(CC and (DATA / 'vrd32x_height_halo_data.h').is_file() and
                     (DATA / 'racedrivin_roads.h').is_file(),
                     'full owner-private data and host C compiler required')
class PrivateMapContactTests(unittest.TestCase):
    def run_host(self, name, flags):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / name
            subprocess.run([CC, '-O2', '-ffunction-sections', '-fdata-sections',
                '-Wl,--gc-sections', '-D__attribute__(x)=', '-I', str(ROOT/'src'),
                '-I', str(DATA), *['-D'+flag for flag in flags],
                str(ROOT/'tests'/(name+'.c')), '-lm', '-o', str(exe)], check=True)
            result = subprocess.run([str(exe)], check=True, text=True, capture_output=True)
            self.assertTrue(result.stdout.strip())
            print(result.stdout, end='')

    def test_original_display_ground_fractional_elevation(self):
        self.run_host('vrd32x_ground_precision_host', ('WITH_VRD_32X_TRACKS', 'WITH_VRD_SH2_SCENE'))

    def test_classic_brake_priority_controls(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe=Path(tmp)/'rd-classic-controls'
            subprocess.run([CC,'-O2','-I',str(ROOT/'src'),'-I',str(DATA),str(ROOT/'tests/rd_classic_controls_host.c'),str(ROOT/'src/rd_classic.c'),'-lm','-o',str(exe)],check=True)
            subprocess.run([str(exe)],check=True)

    def test_highland_deck_integrity(self):
        self.run_host('vrd32x_layer_integrity_host', ('WITH_VRD_32X_TRACKS', 'WITH_VRD_SH2_SCENE', 'WITH_VRD_SH2_HEIGHT_HALO'))

    def test_highland_deck_specific_ground_planes(self):
        self.run_host('vrd32x_deck_plane_host', ('WITH_VRD_32X_TRACKS', 'WITH_VRD_SH2_SCENE', 'WITH_VRD_SH2_HEIGHT_HALO'))

    def test_all_five_original_road_height_tables(self):
        self.run_host('vrd32x_height_equivalence_host', ('WITH_VRD_32X_TRACKS', 'WITH_VRD_SH2_SCENE', 'WITH_VRD_SH2_HEIGHT_HALO'))

    def test_deep_sweeps_and_finite_face_crossing(self):
        self.run_host('rd_map_sweep_host', ('WITH_RD_SOURCE', 'WITH_RD_FINE_GRID'))

    def test_native_inverted_surfaces(self):
        self.run_host('rd_surface_host', ('WITH_RD_SOURCE', 'WITH_RD_FINE_GRID'))

    def test_accelerated_vs_scalar_contact(self):
        self.run_host('rd_contact_accel_host', ('WITH_RD_SOURCE', 'WITH_RD_FINE_GRID'))

    def test_fine_grid_candidates(self):
        self.run_host('rd_fine_grid_host', ('WITH_RD_SOURCE', 'WITH_RD_FINE_GRID', 'WITH_RD_MODELS', 'WITH_RD_SCENE_RUNTIME'))

    def test_banked_traffic_collision(self):
        self.run_host("rd_banked_traffic_host", ("WITH_RD_SOURCE", "WITH_RD_MODELS", "WITH_RD_SCENE_RUNTIME"))

    def test_native_traffic_and_scene_contacts(self):
        self.run_host("rd_scene_traffic_host", ("WITH_RD_SOURCE", "WITH_RD_MODELS", "WITH_RD_SCENE_RUNTIME"))

    def test_pitched_road_and_scenery_visibility(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp=Path(tmp)
            subprocess.run(['python3',str(ROOT/'tools/build_rd_vertical_bounds.py'),str(DATA/'racedrivin_models.json'),str(tmp/'rd_vertical_bounds.h')],check=True)
            exe=tmp/'rd-cull'
            subprocess.run([CC,'-O2','-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-D__attribute__(x)=','-I',str(ROOT/'src'),'-I',str(DATA),'-I',str(tmp),'-DWITH_RD_SOURCE','-DWITH_RD_MODELS','-DWITH_RD_SCENE_RUNTIME','-DWITH_RD_PITCH_CULL',str(ROOT/'tests/rd_pitched_cull_host.c'),'-lm','-o',str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
