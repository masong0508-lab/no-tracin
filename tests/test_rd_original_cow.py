"""Original source command, sample stream and generated asset provenance."""
import hashlib, os, subprocess, tempfile, unittest
from pathlib import Path
from rd_native_cpu import CPU
from tools.music.recover_rd_cow import SHA, recover, header
ROOT=Path(__file__).resolve().parents[1]
DONOR=Path(os.environ.get('RD_ROM',os.environ.get('RACE_DRIVIN_ROM','missing')))
DATA=Path(os.environ.get('RD_DATA',ROOT.parent/'PrivateBuildData'))
@unittest.skipUnless(DONOR.is_file(),'owner Genesis donor required')
class OriginalCow(unittest.TestCase):
    def test_original_model_dispatch_and_event(self):
        rom=DONOR.read_bytes();self.assertEqual(hashlib.sha256(rom).hexdigest(),SHA)
        dispatch_digest = '039eb3770b3d1f1a61c6ea162b47ea17b97aed890c18e7857481fdfaba4625e4'
        ids = [model for model in range(1, 120)
               if hashlib.sha256(rom[0x6fdb0+2*model:0x6fdb2+2*model]).hexdigest() == dispatch_digest]
        self.assertEqual(ids, [25, 101])
        self.assertEqual(hashlib.sha256(rom[0x6feaa:0x6feb0]).hexdigest(),
                         '584216159f0f68e5f79df471599c10510dd3b39e9a905cc01db35a040240f524')
        c=CPU(rom);c.a[2]=0xff1000;c.a[5]=0xff2000;c.write(0xff101c,1,64);c.write(0xff2036,2,1)
        c.run(0x6a7e2,0x743b6,100);self.assertEqual(c.read(c.a[7]+4,4),0x27)
        ret=c.read(c.a[7],4);c.a[7]+=4;c.run(ret,0x6a810,100);self.assertEqual(c.read(0xff0029,1),20)
        for flag,cooldown,active in [(64,1,1),(64,0,0),(0,0,1)]:
            c=CPU(rom);c.a[2]=0xff1000;c.a[5]=0xff2000;c.write(0xff101c,1,flag);c.write(0xff2036,2,active);c.write(0xff0029,1,cooldown);c.pc=0x6a7e2
            for _ in range(20):
                if not 0x6a7e2<=c.pc<0x6a812:break
                c.step()
            self.assertNotEqual(c.pc,0x743b6)
    def test_exact_dac_capture_matches_private_asset(self):
        with tempfile.TemporaryDirectory() as t:
            probe=Path(t)/'probe';subprocess.run(['cc','-O2',str(ROOT/'tools/music/genesis_sound_probe.c'),'-o',str(probe)],check=True)
            raw,pcm,log,end=recover(DONOR.resolve(),probe)
            self.assertEqual(len(raw),6318);self.assertEqual(len(pcm),15304)
            self.assertEqual(hashlib.sha256(raw).hexdigest(),'10912666ef4ced01320e8723ad98496b827df53710680e649a88bea151e96ff3')
            self.assertEqual(header(pcm),(DATA/'rd_cow_original.h').read_text())
