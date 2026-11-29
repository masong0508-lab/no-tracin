#!/usr/bin/env python3
"""Verify cue identities against sonicretro/smps-rips' public Git blob index.
Only hashes and metadata are stored; sequence bytes come from the owner's ROM.
"""
from pathlib import Path
import argparse, hashlib, json
CATALOGUE='https://github.com/sonicretro/smps-rips/tree/master/68k/Virtua%20Racing%20Deluxe%2032X'
ROWS='''Select BGM|686|9c42169741352702bd523c6aa066898c88e8032a
Big Forest|862|9a48db495bfbce3ececcfe024cc042754214908d
Bay Bridge|738|f19ba727eff05c90d53a675a1a6aaa733e7171a7
Acropolis|670|b45118af89250f530286708603cbffd7af93d61b
Time Extend 1|584|b19d34fc68cf3baa7fb8dac7ec62b53bb75a2651
Time Extend 2|422|56eaebe7929c361f28a179b18d1bfae02b6d6ac2
Time Extend 3|546|817dd6763756464e0e48284e49bad7349feccab6
Time Extend 4|564|c32157959db6e4625ab11dfcb930f92a23e07db0
Time Extend 5|884|80511a749ac35e7843fcfad8f8b39beb58f91800
Laps 2|554|a53beaa16017ab99f76e4c6dd8580251372be211
Laps 3|1086|871f5532488f16e1e707251feb78e2fcd8fdba20
Laps 4|842|448376b2ee2545b624ece395d14babc6262a0e3e
Laps 5|640|6c34dce5532830096f68fd69a266c4a705fbddcc
Result|1120|1245db02bf7ebb7ebba7e7236835222672c59a58
Records|764|0e35c89e14dfe61e055176cd3452325a21d020ba
Pit In|752|7df4634ece78a86fb70fc1f0ef156f6f56df8de0
Pit Out|866|1fc9fedd5ba42b2af495881f211032dd77198926
Name Entry|860|45085f5a92da285d249774a67e98f33ca75dcf64
Time Attack (USA)|590|eb2977864da6fc948f3c09f2c4473dfd52c1ccc3
Laps 1 (USA)|572|d0cd07f5cdcb81920c791109df92db09ea9ea240
Game Over|524|4210adcd46c22b33be583bb254e80b403be9752d
Get Goal|252|c358326faff2a51dc6c29b77fefd056095acfba3
Fastest Lap|474|c5f953a390eab84c6ab59de4b3e6ceb5f919b03d
2P Battle|470|660d6a48cba5372c96d217bd188f556ef6d148e3
Highland (USA)|734|9d062d20b0763085a37894ecda54219036ddc1f4
Replay|4824|039e7280505512c493bc4c00696499237b4d672b
Demonstration|1080|ccac4db38f78d53336ee60f6543f03e3badb7c20
Credits (USA)|2070|6773b88adf629695d5af10664c9b3224370115c8
Title Screen|182|73779fb4612f1c10e7067d8cc1f9271722287321
Sand Park|819|199253d869f15d5900f2a1fe0c91a5dc324c240b'''
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('rom',type=Path);p.add_argument('report',type=Path);a=p.parse_args();rom=a.rom.read_bytes();h=hashlib.sha256(rom).hexdigest();assert h=='cc2917895842ba42ce871a07a327c5467a5b5df8b7999ccc4b7b5bea9d4caf6b';out=[]
 for i,row in enumerate(ROWS.splitlines()):
  name,n,expected=row.split('|');n=int(n);offset=int.from_bytes(rom[0x32ab8+4*i:0x32abc+4*i],'big')-0x880000;b=rom[offset:offset+n];actual=hashlib.sha1(b'blob '+str(len(b)).encode()+b'\0'+b).hexdigest();assert actual==expected,(name,actual);out.append(dict(cue_id=f'{i+0x81:02X}',name=name,offset=offset,bytes=n,git_blob_sha1=actual))
 a.report.write_text(json.dumps(dict(catalogue=CATALOGUE,source_sha256=h,matches=out),indent=2)+'\n');print(f'PASS {len(out)} independently indexed source cue identities')
