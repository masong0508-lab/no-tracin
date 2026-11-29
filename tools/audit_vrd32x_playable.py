"""Compare compiled GBA road contacts to the original US 32X collision decoder."""
import argparse
import ctypes
import hashlib
import json
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

try:
    from tools.decode_vrd_32x_surface import RoadSurface
    from tools.inspect_vrd_32x_tables import ROM_SHA256
    from tools.vrd32x_native_routes import ordered_source_points, native_to_gba
    from tools.vrd32x_route_audit import segment_points
except ModuleNotFoundError:
    from decode_vrd_32x_surface import RoadSurface
    from inspect_vrd_32x_tables import ROM_SHA256
    from vrd32x_native_routes import ordered_source_points, native_to_gba
    from vrd32x_route_audit import segment_points


def compile_probe(src, pack, work):
    # Keep the GBA's arithmetic. Only the CPU-specific function attribute
    # and unused sections have to be excluded for a host shared library.
    host = work/'host.h'
    host.write_text((src/'gba.h').read_text().replace('target("arm"), ', ''))
    wrapper = work/'probe.c'
    wrapper.write_text('''#include "vrd32x_study.h"
__attribute__((visibility("default"))) int contact(int slot,int x,int z,int ref) {
    vrd32x_study_set_height_reference(ref);
    return vrd32x_study_height(slot,x,z);
}
''')
    lib = work/'probe.so'
    subprocess.run(shlex.split(os.environ.get('HOST_CC','cc'))+[
        '-std=gnu99','-O2','-fPIC','-shared','-ffunction-sections','-fdata-sections',
        '-fvisibility=hidden','-Wl,--gc-sections','-Wno-pointer-to-int-cast',
        '-DWITH_VRD_32X_TRACKS','-include',str(host),'-I',str(src),'-I',str(pack),
        str(wrapper),str(src/'vrd32x_study.c'),'-o',str(lib)],check=True)
    contact = ctypes.CDLL(str(lib)).contact
    contact.argtypes = (ctypes.c_int32,)*4
    contact.restype = ctypes.c_int32
    return contact


def audit(rom, slot, metadata, contact):
    points, course = ordered_source_points(rom,slot,verified=False)
    points = [(native_to_gba(x),native_to_gba(z)) for x,z in points]
    surfaces = [RoadSurface(rom,slot,verify_identity=False)]
    if slot == 3:
        surfaces.append(RoadSurface(rom,slot,True,verify_identity=False))
    samples = exact = maximum = total = 0
    for a,b in zip(points,points[1:]+points[:1]):
        coords = iter(segment_points(a,b))
        next(coords)  # The preceding segment owns the shared endpoint.
        for x,z in coords:
            for surface in surfaces:
                hit = surface.sample_world(2*x-16384,2*z-16384)
                if hit is None:
                    continue
                raw = hit.height-metadata['min_raw_plane_height']
                target = max(8*256,min(800*256,12*256+raw*256//metadata['calibrated_height_divisor']))
                error = abs(contact(slot,x,z,target)-target)
                samples += 1
                exact += error == 0
                maximum = max(maximum,error)
                total += error
    return dict(course=course['original_course_name'], deck_queries=samples, exact=exact,
                max_error_gba=maximum/256, mean_absolute_error_gba=total/(samples*256))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--rom',type=Path,required=True)
    parser.add_argument('--build-dir',type=Path,required=True,help='private generated headers and study manifest')
    parser.add_argument('--source-dir',type=Path,default=Path(__file__).resolve().parents[1]/'src',
                        help='C source directory matching the generated build')
    parser.add_argument('--output',type=Path)
    parser.add_argument('--strict',action='store_true',help='require exact calibrated heights for all probes')
    args = parser.parse_args()
    rom = args.rom.read_bytes()
    manifest = json.loads((args.build_dir/'study-manifest.json').read_text())
    if hashlib.sha256(rom).hexdigest() != ROM_SHA256 or manifest['source_sha256'] != ROM_SHA256:
        parser.error('the original US cartridge and matching private build are required')
    if [m['slot'] for m in manifest['slots']] != list(range(5)):
        parser.error('expected all five original course slots in order')
    with tempfile.TemporaryDirectory() as tmp:
        contact = compile_probe(args.source_dir,args.build_dir,Path(tmp))
        rows = [audit(rom,i,meta,contact) for i,meta in enumerate(manifest['slots'])]
    report = json.dumps(rows,indent=2)+'\n'
    if args.output:
        args.output.write_text(report)
    print(report,end='')
    return int(args.strict and any(r['exact'] != r['deck_queries'] for r in rows))


if __name__ == '__main__':
    raise SystemExit(main())
