from pathlib import Path
root=Path(__file__).resolve().parents[1]
p=root/'tools/import_vrd_32x_explorer.py'
s=p.read_text()
s=s.replace('SIDE = 512\nGAME_WORLD = 16384', 'GAME_WORLD = 16384')
s=s.replace('ROAD_SUBDIV = 8\nPIXEL_WORLD = GAME_WORLD // SIDE', 'ROAD_SUBDIV = 8   # 8=legacy; 16=higher-fidelity collisions, ROM-only\nSIDE = 64 * ROAD_SUBDIV\nPIXEL_WORLD = GAME_WORLD // SIDE')
s=s.replace('ex=(nxtnext[1]-xn)*32;ez=(nxtnext[0]-yn)*32','ex=(nxtnext[1]-xn)*PIXEL_WORLD;ez=(nxtnext[0]-yn)*PIXEL_WORLD')
s=s.replace("data=['// PRIVATE GENERATED source-ROM-derived road height tiles. Do NOT commit.','// Source SHA256 '+ROM_SHA256,'// Heights are calibrated for study play, not original 32X units.']",'''data=['// PRIVATE GENERATED source-ROM-derived road height tiles. Do NOT commit.',
          '// Source SHA256 '+ROM_SHA256,
          '// Heights are calibrated for study play, not original 32X units.',
          f'#define VRD_SAMPLE_SHIFT {int(math.log2(PIXEL_WORLD))}',
          f'#define VRD_TILE_SHIFT {int(math.log2(ROAD_SUBDIV))}',
          f'#define VRD_TILE_AREA {ROAD_SUBDIV*ROAD_SUBDIV}']''')
s=s.replace('''for row in range(8):
                for col in range(8):
                    h=samples[(cy*8+row)*SIDE+(cx*8+col)]''','''for row in range(ROAD_SUBDIV):
                for col in range(ROAD_SUBDIV):
                    h=samples[(cy*ROAD_SUBDIV+row)*SIDE+(cx*ROAD_SUBDIV+col)]''')
s=s.replace('''                               road_tile_count=len(active),valid_sample_pixels=int(mask.sum()),''','''                               road_tile_count=len(active),valid_sample_pixels=int(mask.sum()),
                               sample_subdivision=ROAD_SUBDIV,
                               collision_sample_pitch_gba=PIXEL_WORLD,''')
s=s.replace('''    p.add_argument('--out-dir',type=Path,required=True)
    a=p.parse_args()''','''    p.add_argument('--out-dir',type=Path,required=True)
    p.add_argument('--samples-per-cell',type=int,choices=(8,16),default=8,
                   help='Private ROM sampling density; 16 doubles linear collision precision')
    a=p.parse_args()
    global SIDE, ROAD_SUBDIV, PIXEL_WORLD
    ROAD_SUBDIV=a.samples_per_cell
    SIDE=64*ROAD_SUBDIV
    PIXEL_WORLD=GAME_WORLD//SIDE''')
p.write_text(s)
p=root/'src/vrd32x_study.c';s=p.read_text()
a='''// 512x512 raster = 64x64 verified 32X cells, 8 samples/cell. In GBA
// coordinates each sample represents 32x32 world units. 0 means no tile;
// 0xFFFF means an unsupported/offroad sample, never interpreted as height.
static s32 sample(s32 slot,s32 x,s32 z)'''
b='''// The source-generated ROM pack chooses 8 or 16 samples per original
// 512-unit BSP cell. The optional 16x density improves edge fidelity while
// retaining exactly the same bounded runtime lookup and no EWRAM allocation.
// Legacy hand-built synthetic fixtures default to the previous 8x layout.
#ifndef VRD_SAMPLE_SHIFT
#define VRD_SAMPLE_SHIFT 5
#define VRD_TILE_SHIFT 3
#define VRD_TILE_AREA 64
#endif
#define VRD_SAMPLE_PITCH (1 << VRD_SAMPLE_SHIFT)
#define VRD_TILE_SIZE (1 << VRD_TILE_SHIFT)
#define VRD_TILE_MASK (VRD_TILE_SIZE - 1)
static s32 sample(s32 slot,s32 x,s32 z)'''
assert a in s;s=s.replace(a,b)
a='''    u32 sx=(u32)x>>5, sz=(u32)z>>5;
    u32 tile=(sz>>3)*64+(sx>>3);
    u32 id=vrd_study_lookups[slot][tile];
    if (!id) return -1;
    u16 height=vrd_study_heights[slot][(id-1)*64+(sz&7)*8+(sx&7)];'''
b='''    u32 sx=(u32)x>>VRD_SAMPLE_SHIFT, sz=(u32)z>>VRD_SAMPLE_SHIFT;
    u32 tile=(sz>>VRD_TILE_SHIFT)*64+(sx>>VRD_TILE_SHIFT);
    u32 id=vrd_study_lookups[slot][tile];
    if (!id) return -1;
    u16 height=vrd_study_heights[slot][(id-1)*VRD_TILE_AREA+
              (sz&VRD_TILE_MASK)*VRD_TILE_SIZE+(sx&VRD_TILE_MASK)];'''
assert a in s;s=s.replace(a,b)
s=s.replace('''// The 32X BSP source is sampled every 32 world units; taking the nearest
// sample for each wheel creates 32-unit stair steps on long inclines.''','''// Taking the nearest sample for each wheel can create stair steps on
// long inclines (16 units in high-detail builds; 32 in legacy builds).''')
s=s.replace('''// and no extra tables. Exact 32-unit grid vertices remain byte-identical.''','''// and no extra tables. Exact sample vertices retain their raw height.''')
s=s.replace('''    s32 fx=x&31,fz=z&31;''','''    s32 fx=x&(VRD_SAMPLE_PITCH-1),fz=z&(VRD_SAMPLE_PITCH-1);''')
s=s.replace('''b=sample(slot,x+32,z);''','''b=sample(slot,x+VRD_SAMPLE_PITCH,z);''')
s=s.replace('''c=sample(slot,x,z+32);''','''c=sample(slot,x,z+VRD_SAMPLE_PITCH);''')
s=s.replace('''d=sample(slot,x+32,z+32);''','''d=sample(slot,x+VRD_SAMPLE_PITCH,z+VRD_SAMPLE_PITCH);''')
s=s.replace('''    s32 h0=a*32+(b-a)*fx;
    s32 h1=c*32+(d-c)*fx;
    return (h0*(32-fz)+h1*fz)/4;''','''    s32 h0=a*VRD_SAMPLE_PITCH+(b-a)*fx;
    s32 h1=c*VRD_SAMPLE_PITCH+(d-c)*fx;
    // Q8 exactly. PITCH is 16 or 32, so denominator is 1 or 4.
    return (h0*(VRD_SAMPLE_PITCH-fz)+h1*fz) /
           ((VRD_SAMPLE_PITCH*VRD_SAMPLE_PITCH)/256);''')
p.write_text(s)
print('Added source-fidelity sample resolution switch with legacy compatibility.')
