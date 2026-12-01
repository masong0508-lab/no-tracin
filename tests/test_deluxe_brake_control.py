"""Check the actual experimental input normalization without private maps."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class DeluxeBrakeControlTests(unittest.TestCase):
    def test_exhaustive_ground_scope(self):
        cc = os.environ.get('HOST_CC', 'cc')
        if not shutil.which(cc):
            self.skipTest('Host C compiler unavailable')
        source = (ROOT/'src/car.c').read_text()
        anchor = '#if defined(WITH_VRD_NATIVE_SCALE) && defined(WITH_VRD_DELUXE_BRAKE_PRIORITY)'
        start = source.index(anchor, source.index('void car_step('))
        end = source.index('\n#endif', start) + len('\n#endif')
        program = r'''
#include <assert.h>
#include <stdio.h>
#include "gba.h"
#define WITH_VRD_NATIVE_SCALE
#define WITH_VRD_DELUXE_BRAKE_PRIORITY
#include "car.h"
s32 cheat_fly;
static int slot, native;
static int vrd32x_study_slot(void) {return slot;}
static int vrd32x_native_scale(void) {return native;}
static u16 check(Car *c, u16 keys) {
''' + source[start:end] + r'''
    return keys;
}
int main(void) {
    unsigned checked = 0;
    Car car = {0};
    for (int mode = CAR_GROUND; mode <= CAR_CRASH; ++mode)
        for (cheat_fly = 0; cheat_fly <= 1; ++cheat_fly)
            for (slot = -1; slot <= 4; ++slot)
                for (native = 0; native <= 1; ++native)
                    for (unsigned mask = 0; mask < 1024; ++mask) {
                        car.mode = mode;
                        u16 expected = mask;
                        if (mode == CAR_GROUND && !cheat_fly && slot >= 0 && native &&
                            (mask & KEY_B) && (mask & KEY_A)) expected -= KEY_A;
                        assert(check(&car,mask) == expected);
                        ++checked;
                    }
    printf("PASS %u scoped Deluxe controller masks\n",checked);
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            work=Path(tmp); path=work/'brake.c'; path.write_text(program)
            exe=work/'brake'
            subprocess.run([cc,'-std=c99','-O2','-I',str(ROOT/'src'),str(path),'-o',str(exe)],check=True,timeout=20)
            subprocess.run([str(exe)],check=True,timeout=20)


if __name__ == '__main__':
    unittest.main()
