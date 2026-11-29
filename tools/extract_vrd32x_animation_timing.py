#!/usr/bin/env python3
"""Owner-private native camera transition, pit target and timing extraction.

No interpolated or invented camera trajectory. The records consumed by the
68K $B8A4 transition handler are 21 signed word pairs. It reads index 20 down
through 1; index 0 is retained as stored. These are NOT proven absolute pit
camera poses. Validate against the exact unmodified USA donor.
"""
import argparse, hashlib, json, struct
from pathlib import Path
from extract_vrd32x_pit_crew import identity
from decode_vrd_32x_surface import RoadSurface

WITNESSES={
 'pre_race_dispatch':(0x4cc6, 20, 'f15a648625ddca3080f42f3dbf3b21f89293c219ec5fc2d5388ebb78d9c2203f'),
 'pre_race_state_0':(0x4cf2, 14, '78d5f3770eca32b35565742686746b4982e73fce29bbb7e72de7127b98fbc9d2'),
 'pre_race_state_4':(0x4d0c, 14, '78d5f3770eca32b35565742686746b4982e73fce29bbb7e72de7127b98fbc9d2'),
 'pre_race_state_8':(0x4d6a, 16, '576b062407ab136e025521cbc8ad186aaa2559d8d897a2e7f79276f213d412ea'),
 'race_dispatch':(0x502e, 20, '70c12d2d764eebb8882baf8ce00e5493538be239a372d0dc190e18c69e35e397'),
 'race_state_0':(0x5062, 14, '2af5c5ae0384adfeb3a2181460fee39af440510d329934cd1e19ff5fd4b35bc5'),
 'race_state_4':(0x5090, 14, '436661cdaea6196256062e8b0727e9877f3b0af9ddba87102e8f59380ec623bd'),
 'race_state_8':(0x50ce, 16, 'a079ad0490e7546b89cbd3009d8c735b2f89c43d807e3346804fe7b76b0e94a2'),
 'swap_state_reset':(0x1d70, 24, 'fb304f3baab1a9fa1f52c2da869b18a48dd5f69bfad323ded09ec25873067b57'),
 'native_approach_speed_divisor_20':(0xab10, 22, '4f5a1af5782adabfa33e23eccecab6a4661c6e961c5c6404fe94cdd6cd0f7778'),
 'crew_120_step_visibility':(0xab88, 44, '486c86ae7a95664b856069306ea04cb8716e784c2c00365911cf6265aa2bc6f0'),
 'gate_12_step_counter':(0x3b7c, 32, '8c54bce6287d06b72fb0359491bff93f30f496a71a1a25a2ba56230927505b28'),
 'camera_transition_fetch':(0xb8a4, 32, '9b03754eb423234f4148d7f8d9d5dcb59b5c07d6906107637cee417c4c99fab1'),
}

def extract(rom):
    identity(rom); raw=bytearray(); blocks=[]; cameras=[]; initial=[]; targets=[]
    def save(name,off,n):
        if not 0<=off<=len(rom)-n:raise ValueError('record out of donor bounds')
        b=rom[off:off+n];blocks.append(dict(name=name,rom_offset=off,length=n,archive_offset=len(raw),sha256=hashlib.sha256(b).hexdigest()));raw.extend(b)
    def read(off,fmt):return struct.unpack_from('>'+fmt,rom,off)
    for name, (offset, length, expected_digest) in WITNESSES.items():
        if hashlib.sha256(rom[offset:offset+length]).hexdigest() != expected_digest:
            raise ValueError(f'donor instruction mismatch: {name}')
        save(name, offset, length)
    # The original C710 structure is loaded from the player configuration
    # table $8956C8. Its +0x34 longword ($C744) is the transition table.
    save('player_config_pointers',0x156c8,12)
    save('initial_pose_class_pointers',0x1382ba,12)
    for kind in range(3):
        player=read(0x156c8+4*kind,'I')[0]-0x880000
        rec=read(player,'17I');save(f'player_config_{kind}',player,68)
        ptr=rec[13];base=ptr-0x800000; table=read(base,'32I')
        unique=sorted(set(table))
        if len(unique)!=24 or unique[0]-0x800000!=base+128 or any(p!=unique[0]+84*i for i,p in enumerate(unique)):
            raise ValueError('camera transition bank shape mismatch')
        save(f'camera_pointer_table_{kind}',base,128)
        seqs=[]
        for p in unique:
            off=p-0x800000; words=read(off,'42h');pairs=[list(words[i:i+2]) for i in range(0,42,2)]
            save(f'camera_{kind}_{p:08x}',off,84)
            seqs.append(dict(pointer=p,stored_pairs=pairs,playback_pairs=pairs[:0:-1]))
        cameras.append(dict(car_class=kind,source_pointer=ptr,pointer_table=list(table),unique_sequences=seqs,stored_steps=21,played_steps=20))
        # CE3C transfers four source words into one entity. The first two
        # banks have sixteen records, and the last table has two records;
        # preserve all six course entries including the unused sixth entry.
        ip=read(0x1382ba+4*kind,'I')[0]-0x800000;save(f'initial_pose_pointer_table_{kind}',ip,72)
        selectors=[]
        for selector,n in ((0,16),(0x18,16),(0x30,2)):
            rows=[]
            for course in range(6):
                p=read(ip+selector+4*course,'I')[0]-0x800000
                if not 0<=p<=len(rom)-8*n:raise ValueError('initial pose pointer outside source')
                records=[list(read(p+i*8,'hhhH')) for i in range(n)]
                save(f'pose_{kind}_{selector:02x}_{course}',p,n*8)
                rows.append(dict(course=course,rom_offset=p,records=records))
            selectors.append(dict(selector=selector,records_per_entry=n,courses=rows))
        initial.append(dict(car_class=kind,selectors=selectors))
    save('pit_approach_targets',0xa868,96);save('pit_approach_offsets',0xa8c8,12)
    save('pit_approach_routine',0xa972,0x216)
    for course in range(6):
        road=RoadSurface(rom,course,verify_identity=False) if course<5 else None
        row=[]
        for i in range(4):
            x,z=read(0xa868+16*course+4*i,'hh')
            h=road.sample_world(x,z) if road else None
            row.append(dict(slot=i,x=x,z=z,source_height=h.height if h else None,source_attribute=h.attrib if h else None,source_pit_road=bool(h and h.attrib&2)))
        targets.append(row)
    return dict(nominal_game_hz=20,cadence_display_intervals=3,nominal_ntsc_display_hz=60,stall_caveat='SH2 handshake may delay swaps; not a measured wall-clock capture',camera_banks=cameras,pit_targets=targets,initial_pose_banks=initial,raw_blocks=blocks,unresolved='Camera records are view transitions, not a proven full pit trajectory. Original dispatch and departure behavior still require dynamic source execution.'),bytes(raw)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--rom',type=Path,required=True);p.add_argument('--output',type=Path,required=True);a=p.parse_args();d,raw=extract(a.rom.read_bytes());a.output.mkdir(parents=True,exist_ok=True)
    (a.output/'original_animation_timing.json').write_text(json.dumps(d,indent=2)+'\n');(a.output/'original_animation_records.bin').write_bytes(raw)
    print('PASS',len(d['raw_blocks']),'byte-exact source blocks;',sum(len(b['unique_sequences']) for b in d['camera_banks']),'camera sequences;',len(raw),'bytes')
