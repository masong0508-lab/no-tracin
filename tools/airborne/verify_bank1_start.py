#!/usr/bin/env python3
"""Audit the new unobstructed Bank 1 practice start against donor-derived road planes.
The chosen pose is a GBA staging adaptation, not an asserted arcade start.
"""
import argparse,ctypes as C,json,math,pathlib,re,subprocess,tempfile
from build_airborne_acceleration import rows,nums
OLD=(22808,48000,-495160,256)
NEW=(-251445,1767,-260855,640)
class Hit(C.Structure):
    _fields_=[('face',C.c_uint16),('z',C.c_int32),('flags',C.c_uint32)]
def audit(data,src):
    scene=next(l for l in re.search(r'air_scenes\[6\]\s*=\s*\{(.*?)\};',(data/'airborne_play_data.h').read_text(),re.S).group(1).splitlines() if l.strip())
    _,ox,oz,*_=nums(re.sub(r'air_[vpg]\d+','',scene));stage=rows((data/'airborne_staging_cache.h').read_text(),'air_staging')[0];assert tuple(stage[:4])==NEW
    with tempfile.TemporaryDirectory() as td:
        so=pathlib.Path(td)/'a.so';subprocess.run(['cc','-shared','-fPIC','-O2','-DWITH_AIRBORNE_PREVIEW','-I'+str(src),'-I'+str(data),str(src/'airborne_geometry.c'),str(data/'airborne_geometry_data.c'),'-o',str(so)],check=True)
        lib=C.CDLL(str(so));height=lib.air_support_height;height.argtypes=[C.c_uint,C.c_int32,C.c_int32,C.c_int32,C.c_int32,C.c_int32,C.c_int];height.restype=C.c_int32
        hit=lib.air_height_query_fast;hit.argtypes=[C.c_uint,C.c_int32,C.c_int32,C.POINTER(Hit),C.c_uint32];hit.restype=C.c_uint32
        def hits(x,z):
            buf=(Hit*128)();n=hit(0,x,z,buf,128);assert n<=128;return [{'face':q.face,'height_q8':-(q.z//32),'flags':q.flags} for q in buf[:n]]
        report={}
        for label,(x,y,z,h) in [('old',OLD),('new',NEW)]:
            x=x*32+ox*256;z=z*32+oz*256;sn=math.sin(h*math.tau/1024);cs=math.cos(h*math.tau/1024);prev=y;clear=road=0;start=hits(x,z)
            for dist in range(0,1025,16):
                px=round(x+dist*8192*sn);pz=round(z+dist*8192*cs);floor=height(0,px,pz,prev-3072,prev+3072,prev,0)
                if floor==-2147483648:break
                if height(0,px,pz,floor+256,1000000,floor,1)==-2147483648:clear+=1
                if any(q['flags']==0 and abs(q['height_q8']-floor)<=256 for q in hits(px,pz)):road+=1
                prev=floor
            report[label]={'start_hits':start,'samples_road_flag_zero':road,'samples_no_overhead_support':clear,'sample_spacing_world_units':16}
        assert len(report['old']['start_hits'])>=6 and report['new']['samples_no_overhead_support']==65 and report['new']['samples_road_flag_zero']==65,report
        return report
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('data',type=pathlib.Path);p.add_argument('source',type=pathlib.Path);p.add_argument('report',type=pathlib.Path);a=p.parse_args();r=audit(a.data.resolve(),a.source.resolve());a.report.write_text(json.dumps(r,indent=2)+'\n');print('PASS old/new staging source geometry',r)
