"""Independent cartridge comparison for PR #7's exact road contact, on the full private tree."""
import os, re, subprocess, tempfile, unittest
from pathlib import Path
from tools.decode_vrd_32x_surface import RoadSurface
import json
ROOT=Path(__file__).resolve().parents[1]
DATA=Path(os.environ.get('RD_DATA',ROOT.parent/'PrivateBuildData')).resolve()

@unittest.skipUnless(os.environ.get('VR32X_ROM') and (DATA/'vrd32x_route_cache_data.h').is_file(), 'requires original 32X donor and full private data')
class PrivatePR7Contact(unittest.TestCase):
    def test_exact_contact_on_all_source_routes_and_overlap(self):
        rom=Path(os.environ['VR32X_ROM']).read_bytes()
        manifest=json.loads((DATA/'study-manifest.json').read_text())
        routes=(DATA/'vrd32x_route_cache_data.h').read_text()
        counts=[]; rows=[]
        def height(hit,minimum):
            return -1 if hit is None else min(800*256,max(8*256,(hit.height-minimum)*8+12*256))
        for slot in range(5):
            minimum=manifest['slots'][slot]['min_raw_plane_height']
            base=RoadSurface(rom,slot); bridge=RoadSurface(rom,3,True) if slot==3 else None
            section=re.search(r'\bvrd_fast_'+str(slot)+r'\[\d+\]=\{(.*?)\};',routes,re.S)[1]
            n=0
            for line in section.strip().splitlines():
                p=list(map(int,re.findall(r'-?\d+',line)));x,z,ref=p[0],p[1],p[7]
                lo=height(base.sample_local(z>>8,x>>8,2*(x&255),2*(z&255)),minimum)
                hi=height(bridge.sample_local(z>>8,x>>8,2*(x&255),2*(z&255)),minimum) if bridge else -1
                # Calibrated native elevation supplies deck selection, not the port's sampled surface.
                expected=hi if hi>=0 and (lo<0 or abs(hi-ref)<abs(lo-ref)) else lo
                rows.append((slot,x,z,ref,expected));n+=1
                if lo>=0 and hi>=0 and lo!=hi:
                    rows.extend(((slot,x,z,lo,lo),(slot,x,z,hi,hi)))
            counts.append(n)
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp); src=path/'check.c'; exe=path/'check'; cases=path/'cases.txt'
            src.write_text('''#include <stdio.h>\n#include "vrd32x_study.c"\nint main(void){int slot,x,z,ref,expected;unsigned total=0,bad=0;while(scanf("%d%d%d%d%d",&slot,&x,&z,&ref,&expected)==5){int got=vrd32x_road_height_near(slot,x,z,ref);int road=vrd32x_study_surface(slot,x,z)==SURF_ROAD;total++;if(got!=expected||road!=(expected>=0)){if(bad<8)fprintf(stderr,"slot %d (%d,%d) ref %d got %d expected %d road %d\\n",slot,x,z,ref,got,expected,road);bad++;}}printf("%u/%u exact road-height and support queries; %u mismatches\\n",total-bad,total,bad);return bad!=0;}\n''')
            cases.write_text(''.join('%d %d %d %d %d\n'%r for r in rows))
            subprocess.run(['cc','-O2','-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-D__attribute__(x)=','-DWITH_VRD_32X_TRACKS','-DWITH_VRD_SH2_SCENE','-DWITH_VRD_SH2_HEIGHT_HALO','-DWITH_VRD_EXACT_CONTACTS','-I',str(ROOT/'src'),'-I',str(DATA),str(src),'-o',str(exe)],check=True)
            with cases.open() as inp: result=subprocess.run([str(exe)],stdin=inp,capture_output=True,text=True)
            print('Route counts:',counts, result.stdout,end='');self.assertEqual(result.returncode,0,result.stderr+result.stdout)
