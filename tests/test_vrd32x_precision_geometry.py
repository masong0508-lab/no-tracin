"""Original geometry is retained at sub-unit precision before pose transforms."""
import sys, os, unittest, math, tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from build_vrd32x_vehicle import convert, SCALE

class PrecisionGeometry(unittest.TestCase):
    def test_subunit_triangle_retains_vertices(self):
        # At the established divisor, these three original coordinates
        # collapse to one integer vertex; Q4 must preserve the small face.
        model={'vertices':[(0,0,0),(12,0,0),(0,12,0)],
               'faces':[dict(vertices=[0,1,2],normal=None,palette_index=32,header=1)]}
        v,f=convert(model,True,scale=48,z_center=0,fraction_bits=4)
        self.assertEqual(v,[(0,0,0),(4,0,0),(0,4,0)])
        self.assertEqual(len(set(f[0][0][:3])),3)

    def test_shared_part_boundaries_do_not_weld(self):
        model={'vertices':[(0,0,0),(0,0,0),(0,0,0)],'vertex_parts':[0,1,2],
               'faces':[dict(vertices=[0,1,2],normal=None,palette_index=32,header=1)]}
        v,f,parts=convert(model,True,parts=True,scale=48,z_center=0,fraction_bits=4)
        self.assertEqual(parts,[0,1,2]);self.assertEqual(len(v),3)

    def test_original_formula_models_preserve_more_geometry(self):
        from build_vrd32x_vehicle import make_models, race_calibration
        path=os.environ.get('VR32X_ROM')
        if not path:self.skipTest('owner 32X cartridge required')
        rom=Path(path).read_bytes(); old_count=new_count=0; old_degenerate=new_degenerate=0
        old_error=new_error=0;vertices=0
        def deg(v,fs):
            count=0
            for ids,n,*_ in fs:
                p=[v[i] for i in ids[:n]]
                a=p[0];nonzero=False
                for i in range(1,n-1):
                    u=[p[i][j]-a[j] for j in range(3)];w=[p[i+1][j]-a[j] for j in range(3)]
                    if any(u[j]*w[(j+1)%3]-u[(j+1)%3]*w[j] for j in range(3)):nonzero=True
                count+=not nonzero
            return count
        for name,model,rival in make_models(rom):
            old,of=convert(model,rival);new,nf=convert(model,rival,fraction_bits=4)
            old_count+=len(old);new_count+=len(new);old_degenerate+=deg(old,of);new_degenerate+=deg(new,nf)
            self.assertEqual([x[1:] for x in of],[x[1:] for x in nf])
            self.assertLessEqual(len(new),300)
            for x,y,z in model['vertices']:
                for coord in (x,y,z+1237):
                    value=coord/SCALE;old_error+=(round(value)-value)**2;new_error+=(round(value*16)/16-value)**2;vertices+=1
        self.assertGreater(new_count,old_count)
        self.assertLess(new_degenerate,old_degenerate)
        self.assertLess(new_error,old_error/100)
        print(f'Formula source meshes: {old_count} -> {new_count} distinct vertices; {old_degenerate} -> {new_degenerate} collapsed faces; RMS coordinate error {(old_error/vertices)**.5:.5f} -> {(new_error/vertices)**.5:.5f} world units')
