"""Compile original 68000 road-group decisions for every integer GBA position."""
import struct

import numpy as np

try:
    from tools.inspect_vrd_32x_tables import be16
    from tools.vrd32x_exact_bsp import group_halfplanes
except ModuleNotFoundError:
    from inspect_vrd_32x_tables import be16
    from vrd32x_exact_bsp import group_halfplanes


# 0 is empty, 1..65 select a group in the source tile. Larger codes index
# shared blocks or rows. The runtime never scans polygons to find a contact.
INDIRECT = 128
BLOCK = 16


def _code(values, table):
    first = values[0]
    if values.count(first) == len(values):
        return first
    code = table.setdefault(values, INDIRECT + len(table))
    if code > 65535:
        raise ValueError("contact table exceeds GBA u16 indices")
    return code


def _array(kind, name, values):
    lines = [', '.join(map(str, values[i:i+24])) for i in range(0, len(values), 24)]
    return f'static const {kind} {name}[] = {{\n' + ',\n'.join(lines or ['0']) + '\n};'


def contact_header(road, name, minimum):
    """Emit ROM-only occupancy and planes, preserving source first-group priority.

    A GBA tile spans 256 integer positions per axis (512 native units).
    A uniform 16x16 block needs just its group ID. Mixed blocks share row
    patterns, including exact one-position-wide strips and holes.
    """
    axis = np.arange(256, dtype=np.int32)*2
    x, z = axis, axis[:, None]
    ids, mixed_rows, mixed_blocks = {}, {}, {}
    lookup, first_groups, blocks, planes = [], [], [], []
    for marker in road.grid:
        if marker == road.background:
            lookup.append(0)
            continue
        if marker in ids:
            lookup.append(ids[marker])
            continue
        tile_id = len(ids)+1
        ids[marker] = tile_id
        lookup.append(tile_id)
        first_groups.append(len(planes))
        start = road.bank_start + 2*marker
        count = be16(road.rom, start) + 1
        if not 1 <= count <= 65 or marker+1+14*count > road.limit_word:
            raise ValueError('invalid 68000 road group count')
        groups = np.zeros((256,256), np.uint8)
        for i in range(count):
            at = start+2+28*i
            inside = groups == 0
            for ax, az, bound in group_halfplanes(road.rom, at):
                inside &= ax*x + az*z <= bound
            groups[inside] = i+1
            ax, az, constant, attr = struct.unpack_from('>hhhH', road.rom, at+18)
            planes.append((ax, az, constant, 5 if attr & 128 else 6))
        for this_block in groups.reshape(16,BLOCK,16,BLOCK).transpose(0,2,1,3).reshape(-1,BLOCK,BLOCK):
            data = this_block.tobytes()
            if data.count(data[0]) == len(data):
                blocks.append(data[0])
                continue
            rows = tuple(_code(data[j:j+BLOCK], mixed_rows) for j in range(0,len(data),BLOCK))
            # A block may have 16 identical *nonuniform* rows. It must still
            # point to a block of row codes; the levels use different tables.
            block_code = mixed_blocks.setdefault(rows, INDIRECT+len(mixed_blocks))
            if block_code > 65535:
                raise ValueError('contact block table exceeds GBA u16 indices')
            blocks.append(block_code)
    if not planes or len(planes) > 65535:
        raise ValueError('unsupported number of original contact planes')
    rows_flat = [code for row in mixed_blocks for code in row]
    pixels = [code for row in mixed_rows for code in row]
    plane_rows = ',\n'.join('{'+','.join(map(str, plane))+'}' for plane in planes)
    return '\n'.join([
        _array('u16',name+'_lookup',lookup), _array('u16',name+'_first',first_groups),
        _array('u16',name+'_blocks',blocks), _array('u16',name+'_rows',rows_flat),
        _array('u8',name+'_pixels',pixels),
        f'static const VrdContactPlane {name}_planes[] = {{\n{plane_rows}\n}};',
        f'static const VrdContactMap {name} = {{ {name}_lookup, {name}_first, {name}_blocks, '
        f'{name}_rows, {name}_pixels, {name}_planes, {minimum} }};',
    ])
