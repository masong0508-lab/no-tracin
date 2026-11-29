#!/usr/bin/env python3
"""Compare prior and current contact selection on exact donor geometry."""
from pathlib import Path
import tempfile,sys,subprocess,zipfile
root=Path(__file__).resolve().parents[1];data=Path(sys.argv[2]).resolve()
with zipfile.ZipFile(sys.argv[1]) as z:old=z.read('Source/src/rd_surface.c').decode()
a=old.index('static s32 rd_contact_indexed(');b=old.index('// The original coarse-cell query',a);reference=old[a:b].replace('rd_contact_indexed(', 'rd_contact_reference(').replace('face_inside(', 'count_old_face(')
current=(root/'src/rd_surface.c').read_text();a=current.index('static s32 rd_contact_indexed(');b=current.index('// The original coarse-cell query',a)
current=current[a:b].replace('rd_contact_indexed(', 'rd_contact_counted(').replace('face_inside(', 'count_new_face(')
counters="""
static unsigned long old_checks,new_checks;
static s32 count_old_face(const RdTri*t,const RdContactAux*a,const s32*q){old_checks++;return face_inside(t,a,q);}
static s32 count_new_face(const RdTri*t,const RdContactAux*a,const s32*q){new_checks++;return face_inside(t,a,q);}
"""
with tempfile.TemporaryDirectory() as td:
    t=Path(td);fixture=(root/'tests/rd_fine_grid_host.c').read_text().replace('#include "../src/rd_surface.c"','#include "rd_surface.c"\n'+counters+reference+current).replace('rd_contact_core(m,a,p,pr,r,n0,&d0,&s0)','rd_contact_reference(m,a,f,p,pr,r,n0,&d0,&s0)').replace('rd_contact_indexed(m,a,f,p,pr,r,n1,&d1,&s1)','rd_contact_counted(m,a,f,p,pr,r,n1,&d1,&s1)').replace('return new*2>=old;', 'printf("Face membership checks %lu -> %lu\\n",old_checks,new_checks);assert(new_checks<=old_checks);return new*2>=old;')
    (t/'test.c').write_text(fixture)
    flags=['-O2','-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-D__attribute__(x)=','-DWITH_RD_SOURCE','-DWITH_RD_MODELS','-DWITH_RD_FINE_GRID','-DWITH_RD_RENDER_METADATA','-I'+str(root/'src'),'-I'+str(data)]
    subprocess.run(['cc',*flags,str(t/'test.c'),'-lm','-o',str(t/'test')],check=True);subprocess.run([str(t/'test')],check=True)
