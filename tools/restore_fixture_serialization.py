#!/usr/bin/env python3
"""Restore two owner-private C headers from authenticated pre-separation source.

No private coordinates are embedded in this tool. The original lock remains
in docs/locks. Refuse every input except the reviewed archived source, model
bank, donor and linked reference. Write into a fresh directory, never over an
existing recovered header. The current lock authenticates the new serialization.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.decode_vrd_32x_surface import RoadSurface

ARCHIVE_MANIFEST = '23d1c3c68b3b08e17aaca8128e15b272f7d9bdf19654965025def71aba493e74'
SOURCES = {
    'Source/src/rd_cow_trigger.h': 'c1e054865ad3c536636ecc8626bcee8fe6dcc690a0e37b1c75c071a4a7e19f28',
    'Source/tests/vrd32x_race_host.c': '4cb4957920dcd12958d169494ea37a0e53256bdd40ae6dd71f3c5707b424d802',
}
REFERENCE = 'ea71e371be9a56b618d75cdb18aba92532f5735eee1dfdf59aaaf64347162010'
REFERENCE_OFFSET = 18108798


def sha(data):
    return hashlib.sha256(data).hexdigest()


def require(ok, msg):
    if not ok:
        raise ValueError(msg)


def recover(archive, data, donor, reference, output, lock_path):
    lock = json.loads(lock_path.read_text())
    with zipfile.ZipFile(archive) as z:
        manifest_bytes = z.read('RELEASE-MANIFEST.json')
        require(sha(manifest_bytes) == ARCHIVE_MANIFEST, 'Wrong historical source manifest')
        manifest = json.loads(manifest_bytes)['sha256']
        source = {}
        for name, digest in SOURCES.items():
            body = z.read(name)
            require(manifest[name] == digest == sha(body), 'Wrong archived source: '+name)
            source[name] = body.decode()
    for name in ('racedrivin_models.json', 'study-manifest.json'):
        require(sha((data/name).read_bytes()) == lock['protected_data_sha256'][name], 'Wrong locked data: '+name)
    match = re.search(r'static const s16 cow\[\]\[4\]=(\{.*?\});', source['Source/src/rd_cow_trigger.h'])
    table = match.group(1)
    rows = [tuple(map(int, x.split(','))) for x in re.findall(r'\{([^{}]+)\}', table)]
    model = json.loads((data/'racedrivin_models.json').read_text())
    bank = [(i, *a['origin']) for i,m in enumerate(model['maps']) for a in m['instances'] if a['model'] in (25,101)]
    require(rows == bank and len(rows) == 6, 'Original source and locked model bank differ')
    payload = b''.join(struct.pack('<4h', *row) for row in rows)
    rom = reference.read_bytes()
    require(sha(rom) == REFERENCE, 'Wrong linked reference cartridge')
    require(rom[REFERENCE_OFFSET:REFERENCE_OFFSET+len(payload)] == payload and rom.count(payload) == 1,
            'Original linked cow payload differs')
    cow = '/* Recovered exact original cow placement values; canonical serialization. */\nstatic const s16 rd_cow_placements[][4]='+table+';\n'
    # The archived C fixture is the authority for the legacy sampled road.
    text = source['Source/tests/vrd32x_race_host.c']
    text = text[text.index('static void check_air_projection(void)'):text.index('static void run_physics(int slot)')]
    x,z0 = map(int, re.search(r'int x=(\d+),z=(\d+),h=vrd32x_road_height_near', text).groups())
    g = int(re.search(r'assert\(h==(\d+) && track_find_source_road', text).group(1))
    ay = int(re.search(r'track_find_source_road\(x,z,(\d+)/256,&hit\)', text).group(1))
    ox,oz = map(int, re.search(r'x=(\d+);z=(\d+);', text).groups())
    lo,hi = map(int, re.search(r'assert\(lo==(\d+)&&hi==(\d+)\)', text).groups())
    # Independent original 68000 plane evaluator (not game output) supplies
    # exact-contact heights at the same archived coordinate witnesses.
    donor_bytes = donor.read_bytes()
    normal = RoadSurface(donor_bytes, 3)
    bridge = RoadSurface(donor_bytes, 3, True)
    minimum = json.loads((data/'study-manifest.json').read_text())['slots'][3]['min_raw_plane_height']
    def q8(road, xx, zz):
        hit = road.sample_world((xx-8192)*2, (zz-8192)*2)
        if hit is None:
            return None
        return min(800*256, max(8*256, (hit.height-minimum)*8+12*256))
    exact_g = q8(normal,x,z0)
    exact_lo,exact_hi = q8(normal,ox,oz),q8(bridge,ox,oz)
    require(exact_g is not None and q8(bridge,x,z0) is None and exact_lo is not None and exact_hi is not None,
            'Original deck witnesses did not reproduce')
    def rows_for(ground,lower,upper):
        return (f'static const struct {{int x,z,ground_y_q8,airborne_y_q8;}} highland_single_deck={{{x},{z0},{ground},{ay}}};\n'
                f'static const struct {{int x,z,lower_y_q8,upper_y_q8;}} highland_overpass={{{ox},{oz},{lower},{upper}}};\n')
    fixture = ('/* Recovered original Highland test witnesses; canonical serialization. */\n'
               '#ifdef WITH_VRD_EXACT_CONTACTS\n'+rows_for(exact_g,exact_lo,exact_hi)+
               '#else\n'+rows_for(g,lo,hi)+'#endif\n')
    generated = {'rd_cow_placements.h': cow.encode(), 'vrd32x_race_fixture.h': fixture.encode()}
    # Verify all output identities before creating any files. In a fresh
    # directory exclusively create both headers; preserve all originals.
    for name, body in generated.items():
        require(sha(body) == lock['protected_data_sha256'][name], 'Reconstruction differs from reviewed lock: '+name)
    output.mkdir(parents=True, exist_ok=False)
    for name, body in generated.items():
        with (output/name).open('xb') as f:
            f.write(body)
    return {name: sha(body) for name,body in generated.items()}


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--archive', type=Path, required=True)
    p.add_argument('--data', type=Path, required=True)
    p.add_argument('--donor', type=Path, required=True)
    p.add_argument('--reference', type=Path, required=True)
    p.add_argument('--out', type=Path, required=True)
    p.add_argument('--lock', type=Path, default=ROOT/'release_lock.json')
    a = p.parse_args()
    print(json.dumps(recover(a.archive,a.data,a.donor,a.reference,a.out,a.lock),indent=2))
