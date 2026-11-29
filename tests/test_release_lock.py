"""The full-build guard must reject missing/truncated data and archive changes."""
import hashlib,json,pathlib,tempfile,unittest,zipfile
from tools.verify_release import verify_data,verify_archive
class ReleaseLock(unittest.TestCase):
    def test_missing_and_modified_data(self):
        with tempfile.TemporaryDirectory() as td:
            p=pathlib.Path(td);lock={'protected_data_sha256':{'scene.h':hashlib.sha256(b'full geometry').hexdigest()}}
            with self.assertRaisesRegex(ValueError,'missing protected asset'):verify_data(lock,p)
            (p/'scene.h').write_bytes(b'proxy')
            with self.assertRaisesRegex(ValueError,'protected asset changed'):verify_data(lock,p)
            (p/'scene.h').write_bytes(b'full geometry');verify_data(lock,p)
    def test_archive_missing_or_changed(self):
        with tempfile.TemporaryDirectory() as td:
            p=pathlib.Path(td)/'r.zip';h=hashlib.sha256(b'ROM').hexdigest();m={'rom':'game.gba','sha256':{'game.gba':h}}
            for content in (None,b'not ROM',b'ROM'):
                with zipfile.ZipFile(p,'w') as z:
                    if content is not None:z.writestr('game.gba',content)
                    z.writestr('RELEASE-MANIFEST.json',json.dumps(m))
                if content==b'ROM':verify_archive(p)
                else:
                    with self.assertRaises(ValueError):verify_archive(p)
if __name__=='__main__':unittest.main()
