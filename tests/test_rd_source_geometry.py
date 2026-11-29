#!/usr/bin/env python3
"""Regenerate and compare original roads and all static placement records."""
import argparse,json,sys,tempfile
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from import_racedrivin_roads import extract as roads
from export_racedrivin_models import extract as models
from build_rd_lines import emit

def main(rom,data):
    source=rom.read_bytes();a=roads(source);b=json.loads((data/'racedrivin_manifest.json').read_text())['maps']
    for m,n in zip(a,b):
        for key in ('source_sections','source_object_records','transform_origin','triangles'):
            assert json.loads(json.dumps(m[key]))==n[key],(m['name'],key)
        print(f"PASS {m['name']}: {len(m['triangles'])} exact regenerated port triangles")
    p=models(source);assert json.loads(json.dumps(p))==json.loads((data/'racedrivin_models.json').read_text())
    with tempfile.TemporaryDirectory() as t:
        out=Path(t)/'lines.h';n,m=emit(p,out);assert out.read_bytes()==(data/'racedrivin_lines.h').read_bytes()
    print(f'PASS {len(p["models"])} exact original models, {m} placements, {n} line commands')
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--data',type=Path,required=True);a=p.parse_args();main(a.rom,a.data)
