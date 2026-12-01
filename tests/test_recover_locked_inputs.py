"""Exercise exact-hash recovery without private donor files."""
import hashlib
from pathlib import Path
import tempfile
import unittest
import zipfile
from tools.recover_locked_inputs import recover, GROUPS


class LockedRecoveryTests(unittest.TestCase):
    def test_exact_matching_members_only_and_no_overwrite(self):
        sha = lambda data: hashlib.sha256(data).hexdigest()
        lock = dict(zip(GROUPS, ({'a.h':sha(b'one'),'b.h':sha(b'two')}, {'air.h':sha(b'air')}, {})))
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp); archive=root/'checkpoint.zip'; destination=root/'data'
            with zipfile.ZipFile(archive,'w') as z:
                z.writestr('old/a.h',b'wrong')
                z.writestr('private/a.h',b'one')
                z.writestr('../b.h',b'two')
                z.writestr('old/air.h',b'wrong')
                z.writestr('unrelated.bin',b'do not extract')
            report=recover(lock,destination,[archive])
            self.assertEqual(report['verified'],2)
            self.assertEqual(report['missing'],{'air.h':sha(b'air')})
            self.assertEqual(sorted(p.name for p in destination.iterdir()),['a.h','b.h'])
            self.assertEqual((destination/'a.h').read_bytes(),b'one')
            self.assertEqual((destination/'b.h').read_bytes(),b'two')
            self.assertFalse((root/'b.h').exists())
            self.assertEqual(recover(lock,destination,[archive])['recovered'],[])
            (destination/'a.h').write_bytes(b'local change')
            with self.assertRaisesRegex(ValueError,'Existing input differs'):
                recover(lock,destination,[archive])
            self.assertEqual((destination/'a.h').read_bytes(),b'local change')


if __name__ == '__main__':
    unittest.main()
