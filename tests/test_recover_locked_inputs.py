"""Exercise exact-hash recovery without private donor files."""
import hashlib
import io
import json
from pathlib import Path
import tempfile
import stat
import unittest
import zipfile
from tools.recover_locked_inputs import recover, export_capsule, GROUPS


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

    def test_nested_recovery_and_direct_priority(self):
        sha = lambda data: hashlib.sha256(data).hexdigest()
        lock = dict(zip(GROUPS, ({'cow.h':sha(b'cow'),'race.h':sha(b'race')}, {}, {})))
        def archive_bytes(entries):
            out=io.BytesIO()
            with zipfile.ZipFile(out,'w') as z:
                for name, data in entries:
                    z.writestr(name,data)
            return out.getvalue()
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp); first=root/'outer.zip'; second=root/'direct.zip'
            inner=archive_bytes([('old/cow.h',b'wrong'),('../cow.h',b'cow'),
                                 ('race.h',b'race')])
            middle=archive_bytes([('bad.zip',b'not a zip'),('history.zip',inner)])
            first.write_bytes(archive_bytes([('previous.zip',middle)]))
            second.write_bytes(archive_bytes([('direct/race.h',b'race')]))
            dest=root/'data'
            report=recover(lock,dest,[first,second])
            self.assertEqual(report['verified'],2)
            self.assertEqual(report['missing'],{})
            self.assertIn('previous.zip!history.zip!../cow.h',report['origins']['cow.h'])
            self.assertIn('direct.zip!direct/race.h',report['origins']['race.h'])
            self.assertFalse((root/'cow.h').exists())
            self.assertEqual(report['nested_bytes_examined'],len(middle)+len(inner)+9)
            self.assertTrue(any('bad.zip' in n['member'] for n in report['nested_notes']))

    def test_nested_limits_and_selected_capsule(self):
        sha = lambda data: hashlib.sha256(data).hexdigest()
        lock=dict(zip(GROUPS, ({'cow.h':sha(b'cow'),'race.h':sha(b'race')},
                              {'air.h':sha(b'air')}, {})))
        nested=io.BytesIO()
        with zipfile.ZipFile(nested,'w') as z:
            z.writestr('PrivateBuildData/cow.h',b'cow')
            z.writestr('PrivateBuildData/race.h',b'race')
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp); archive=root/'outer.zip'; dest=root/'data'
            with zipfile.ZipFile(archive,'w') as z:
                z.writestr('history.zip',nested.getvalue())
            for kwargs in ({'nested_depth':0},{'nested_budget':1}):
                result=recover(lock,dest,[archive],**kwargs)
                self.assertEqual(result['verified'],0)
                self.assertEqual(len(result['missing']),3)
                self.assertTrue(result['nested_notes'])
            names=['cow.h','race.h']
            result=recover(lock,dest,[archive],names=names)
            self.assertEqual(result['scope'],'selected_locked_inputs')
            self.assertEqual(result['verified'],2)
            capsule=root/'fixtures.zip'
            packed=export_capsule(lock,dest,capsule,names=names)
            self.assertEqual(packed['inputs'],2)
            self.assertEqual(packed['sha256'],sha(capsule.read_bytes()))
            with zipfile.ZipFile(capsule) as z:
                self.assertEqual(set(z.namelist()),{'PrivateBuildData/cow.h',
                    'PrivateBuildData/race.h','LOCKED-INPUTS.json'})
                receipt=json.loads(z.read('LOCKED-INPUTS.json'))
                self.assertEqual(receipt['scope'],'selected_locked_inputs')
            target=root/'fresh'
            report=recover(lock,target,[capsule])
            self.assertEqual(report['missing'],{'air.h':sha(b'air')})
            with self.assertRaises(FileExistsError):
                export_capsule(lock,dest,capsule,names=names)
            with self.assertRaisesRegex(ValueError,'Missing'):
                export_capsule(lock,dest,root/'incomplete.zip')
            self.assertFalse((root/'incomplete.zip').exists())
            with self.assertRaisesRegex(ValueError,'Unknown'):
                recover(lock,target,[archive],names=['unknown.h'])
            (dest/'cow.h').write_bytes(b'wrong')
            with self.assertRaisesRegex(ValueError,'differs'):
                export_capsule(lock,dest,root/'corrupt.zip',names=names)
            self.assertFalse((root/'corrupt.zip').exists())

    def test_reject_symlink_members_and_destinations(self):
        sha = lambda data: hashlib.sha256(data).hexdigest()
        lock=dict(zip(GROUPS, ({'a.h':sha(b'matching')},{},{})))
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp); archive=root/'symlink.zip'; dest=root/'data'
            info=zipfile.ZipInfo('a.h')
            info.create_system=3
            info.external_attr=(stat.S_IFLNK | 0o777) << 16
            with zipfile.ZipFile(archive,'w') as z:
                z.writestr(info,b'matching')
            report=recover(lock,dest,[archive])
            self.assertEqual(report['verified'],0)
            original=root/'original'; original.write_bytes(b'matching')
            (dest/'a.h').symlink_to(original)
            with self.assertRaisesRegex(ValueError,'symlink'):
                recover(lock,dest,[archive])
            self.assertEqual(original.read_bytes(),b'matching')
            alias=root/'alias'; alias.symlink_to(dest,target_is_directory=True)
            with self.assertRaisesRegex(ValueError,'symlink destination'):
                recover(lock,alias,[archive])


if __name__ == '__main__':
    unittest.main()
