#!/usr/bin/env python3
"""Verify original USA packed DAC records against public Git blob metadata.
Only lengths and hashes are included, never external audio bytes."""
import hashlib, argparse, json
from pathlib import Path
from vrd32x_dac import load_samples
ROWS='''81 1957 65153ccbec48a16bdd152ef7bbf2b253da7697e8
82 2095 315bec3b77bd844aae0a937cfc7ec04b624a1acb
83 2721 900be03e3cf2b43aa98140709076043e9b9dc69c
86 8633 23dd50f15a22d083ff53c03fef86ff906e141b32
87 3003 875b8af42af5ba935e3996751a2925f77cea444b
88 8800 a6e214e379828b966462b4f032837945cfb6a2f6
89 8673 eef1aa608e7010dfec034827f90d6410cf9d2758
8A 3061 246bc758246a48465ccc0c1f7c5411f58c46894c
8B 1734 250d14e88a4dfc283211a62e08dba315a0b41c2f
8C 6777 2f275967917e90b82f606a3f55b49254090aab9f
8D 2180 e9d14a2ae27e83665cf23c399e97fff770db8a61
8E 1059 29af0e3e9a7ff2f44993475106162a5d11860e40
8F 470 a2917c8c5ed02f9806d2e2e9933330a46c44edbc
90 3360 4585f9cb5c72c23bbb0a5a75397dcc1956eef7c5
91 7659 6707267fb3d8131e24eb27866a34bf46e5ef7090
92 7970 c2212062e2b23ca8750ec4be236125f3f3281efe
93 6672 b301580932f67d44f66336a23c9a2ce8a15c222b
94 4109 d17663a5125efb18a20d6c1a1aa9a4ecc94f2524
95 4276 7aaddd3fbc91706abcf8346efac0800966034336
96 1856 342ac71101358059bc861753b078d0e2c1867114
97 1702 e08470cec197f1980c3e1aac35e3fde2816c0095
98 2056 aa1d5ba3ecd678adc1cc1f8f95fd63f3717413e1
99 1475 8df2d15f5dc53c05f5f16c7300396a4081a8b1f6
9A 14151 8f0acda62a45111bac58007c235a4adaaeb81f5d
9B 7644 5fd16a5582fd6187f58904f0539e54f68f4853e3
9C 2675 2159b3bf87ee6691f4542f86a62aa2c0dcfa4210
9D 3249 012de4237ab511ae87b7c027c72fcc794ff7337f
9E 4694 d56c6116870a714c0389b0e3011e903db7996c4a
9F 430 abecdb540f92ea5114a809ec81fe24b2d9713bbd
A0 1155 452a43ffb67ab177cc4401599ae3d206d0e87b4c
A1 3291 45de2d9a40de642a9e3e477524bd079e1b7fcbf4
A2 4002 3deb1458229645a5bcbd95aaa07fc2ace7b97419
A3 3968 ab9c422ee020300cec76ebb6c634d7559e03098a
A4 14763 0a09bc0af30689d4c5de4a945261e3eea3a6b619
A5 2 09f370e38f498a462e1ca0faa724559b6630c04f
A6 1890 c658080c56d99f20c1aea8b30873e8ce4d406175
A7 1076 729163d76cf6fc4b8163ee893e5612a1083b2910
A8 5674 560b52d06724ce521cc5c6bcb47feeeb9cff7c57
A9 3322 e4dc890fc56aa8f692f68c2bbc3efda00155cca0
AA 4060 57057728d23d334dc95551db8f1b888b65a81546
AB 9281 2fe758e14c8e48945e8b8110a6dc83bb417f7fc0
AC 9768 fa20bb2cf4d331f985996d2ce334cb9b5ae8f8aa
AD 12257 c30a1fdd511a2f714c067ac60ff043d8c75cec60
AE 11088 88166f5ac5da459283853368ff543a7351544bdf
AF 12250 e2a5ef667c59abde56048e0da8c9e7e937332b9c
B0 12272 0ea5fe8be3447d05be0ea7e8048a132e0f41f359
B1 8326 b0f1af321ceb5f00de36be50daad635599ac9598'''
def verify(data):
    _,meta=load_samples(data);expected={id:(int(n),h) for id,n,h in (line.split() for line in ROWS.splitlines())};out=[]
    for m in meta:
        key=m['id'];alias='83' if key in ('84','85') else key;n,h=expected[alias];b=data[m['offset']:m['offset']+m['encoded_bytes']];actual=hashlib.sha1(b'blob '+str(len(b)).encode()+b'\0'+b).hexdigest();assert (len(b),actual)==(n,h),(key,len(b),actual);out.append(dict(id=key,reference=alias,bytes=n,git_blob_sha1=actual))
    return dict(source='https://github.com/sonicretro/smps-rips/tree/master/68k/Virtua%20Racing%20Deluxe%2032X/DAC',unique_catalogue_entries=len(expected),commands=len(out),matches=out)
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('rom',type=Path);p.add_argument('out',type=Path);a=p.parse_args();r=verify(a.rom.read_bytes());a.out.write_text(json.dumps(r,indent=2)+'\n');print('PASS',r['unique_catalogue_entries'],'unique source catalogue records,',r['commands'],'DAC commands')
