"""Off-road height data from the display mesh retain fractional elevations."""
import os, sys, unittest, tempfile, json
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from build_vrd32x_ground import quantize_ground

class GroundPrecision(unittest.TestCase):
    def test_quarter_unit_heights_survive(self):
        import numpy as np
        grid=np.array([[0.25,12.125],[float('inf'),-0.75]])
        self.assertEqual(quantize_ground(grid).tolist(),[[4,194],[-32768,0]])

    def test_reject_unrepresentable_height(self):
        import numpy as np
        with self.assertRaisesRegex(ValueError,'range'):quantize_ground(np.array([[2048.0]]))
