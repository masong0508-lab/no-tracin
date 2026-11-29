"""Private original cartridge model/scene scale contract."""
import os, sys, unittest, tempfile, hashlib, subprocess, shutil
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from build_vrd32x_native_scale import generate,source_models,exact_mesh,NATIVE_DIVISOR
from build_vrd32x_vehicle import SCALE
from export_vrd32x_sh2_scene import decode_model

class NativeScale(unittest.TestCase):
    def test_fixed_point_scale_contract(self):
        # SH-2 tracks: <<11; model: <<6; positions: X/Z <<12, Y <<8.
        # The existing port maps 68000 X/Z to 1/2, and SH-2 tracks to 1/4.
        self.assertEqual(NATIVE_DIVISOR, 128)
        for q in (-32768,-512,-1,0,1,128,1024,32767):
            self.assertEqual(q*64*8/65536,q/NATIVE_DIVISOR)
        self.assertEqual(128/SCALE,8/3)
    def test_native_camera_origin_precision(self):
        root=Path(__file__).resolve().parents[1]
        data=Path(os.environ.get('RD_DATA',root.parent/'PrivateBuildData')).resolve()
        cc=shutil.which(os.environ.get('HOST_CC','cc'))
        if not cc or not (data/'vrd32x_native_scale_data.h').is_file():
            self.skipTest('native model data and host compiler required')
        with tempfile.TemporaryDirectory() as td:
            exe=Path(td)/'native-origin'
            flags=('WITH_VRD_SH2_SCENE','WITH_VRD_SH2_VEHICLES','WITH_VRD_STUNT_GARAGE','WITH_VRD_RACE_GARAGE','WITH_VRD_NATIVE_SCALE')
            subprocess.run([cc,'-O2','-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-D__attribute__(x)=','-Wno-pointer-to-int-cast','-I',str(root/'src'),'-I',str(data),*['-D'+f for f in flags],str(root/'tests/vrd32x_vehicle_origin_host.c'),'-lm','-o',str(exe)],check=True,timeout=30)
            subprocess.run([str(exe)],check=True,timeout=10)
    @unittest.skipUnless(os.environ.get('VR32X_ROM'),'original donor required')
    def test_all_original_models_and_wheel_pivots(self):
        rom=Path(os.environ['VR32X_ROM']).read_bytes()
        with tempfile.TemporaryDirectory() as d:
            target=Path(d)/'native.h';reports=generate(rom,target)
            self.assertEqual(target.read_bytes(),Path(os.environ.get('RD_DATA','../PrivateBuildData'),'vrd32x_native_scale_data.h').read_bytes())
        self.assertEqual([r['models'] for r in reports],[13]*3)
        for kind in range(3):
            models,attach,radii=source_models(rom,kind)
            for i,m in enumerate(models):
                points,faces,parts=exact_mesh(m,i==0)
                self.assertEqual(len(faces),len(m['faces']))
                for f,raw in zip(faces,m['faces']):
                    self.assertEqual([points[j] for j in f[0][:f[1]]],[tuple(m['vertices'][j]) for j in reversed(raw['vertices'])])
            outline=reports[kind]['hull']
            for x,y,z in models[0]['vertices']:
                for (ax,az),(bx,bz) in zip(outline,outline[1:]+outline[:1]):
                    self.assertGreaterEqual((bx-ax)*(z-128*az)-(bz-az)*(x-128*ax),0)
            for k,component in enumerate(models[0]['components'],1):
                original=decode_model(rom,0x22000000+int(component['offset'],16))['vertices']
                assembled=[v for v,part in zip(models[0]['vertices'],models[0]['vertex_parts']) if part==k]
                pivot=tuple(4*q for q in attach[k-1])
                self.assertEqual([tuple(v[j]-pivot[j] for j in range(3)) for v in assembled], [tuple(v) for v in original])
                self.assertEqual(tuple(component['attachment']),tuple(attach[k-1]))
            self.assertTrue(all(0<k<65536 for k in reports[kind]['wheel_phase_coeff']))

if __name__=='__main__':unittest.main()
