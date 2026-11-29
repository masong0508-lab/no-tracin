import sys,ctypes as C,subprocess,json,statistics
from pathlib import Path
from private_mgba_all32x_smoke import Emulator,KEY_A,KEY_START,KEY_RIGHT
elf=sys.argv[1];rom=Path(sys.argv[2]);symbols={s.split()[2]:int(s.split()[0],16) for s in subprocess.check_output(['nm',elf],text=True).splitlines() if len(s.split())==3}
for slot in range(5):
 e=Emulator(Path(sys.argv[3]),rom)
 e.run(180);e.run(12,KEY_START);e.run(60);e.run(12,KEY_A);e.run(80)
 for i in range(slot):e.tap(KEY_RIGHT)
 e.run(12,KEY_A);e.run(45);a=e.read32(symbols['g_frames']);p0=C.c_int32(e.read32(symbols['g_race']+12)).value;data=[];last=-1
 for j in range(760):
  e.run(1,KEY_A);n=e.read32(symbols['g_frames'])
  if n!=last and j>240:
   v=[e.read32(symbols['g_perf']+4*k) for k in range(9)];data.append([v[0]]+[v[k]-v[k-1] for k in range(1,8)]+[v[8]])
  last=n
 n=e.read32(symbols['g_frames']);p=C.c_int32(e.read32(symbols['g_race']+12)).value
 print(slot,'fps',round((n-a)*59.7275/760,2),'progress',p0,p,'far',e.read32(symbols['r_far']),'phase cycles (physics/cam/backdrop/vehicles/world/fx/fill/hud/steps)',[round(statistics.median([x[k] for x in data])) for k in range(9)],'errors',e.errors,flush=True);e.close()
