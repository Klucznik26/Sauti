"""Authored SAP-D timer guests with a preserving, one-shot IRQ handler."""
import struct


def store(address, value):
    return [0xa9, value, 0x8d, address & 255, address >> 8]


def fixture(ntsc, layout, audctl, low, high, value, mask):
    assert layout in ('mono', 'base', 'both', 'secondary')
    # Each active chip executes its own real Init and STIMER. Configure
    # secondary first, so its IRQ has time to become visible before ACK.
    body = [0x78]+store(0xfffe, 0)+store(0xffff, 0x22)
    chips = [0] if layout in ('mono', 'base') else [1, 0] if layout == 'both' else [1]
    for chip in chips:
        base = 0xd200+16*chip
        body += store(base+14, 0)+[0x8d, (base+15) & 255, 0xd2]+[0xea]*16
        body += store(base+8, audctl)+store(base+low*2, value)
        if high is not None:
            body += store(base+high*2, 0)
        body += store(base+15, 3)+store(base+9, 0)+store(base+14, mask)
    body += [0xa2, 0x33, 0xa0, 0xcc, 0xa9, 0x5a, 0x58, 0xea]
    loop = 0x2000+len(body)
    body += [0x4c, loop & 255, loop >> 8]
    handler = [0x48, 0x8a, 0x48, 0x98, 0x48, 0xba]
    # Stack frame after PHA/TXA/PHA/TYA/PHA: Y, X, A, P, PCL, PCH.
    for offset, target in ((4, 1), (5, 2), (6, 3), (3, 4), (2, 5), (1, 6)):
        handler += [0xbd, offset, 1, 0x8d, target, 0x30]
    handler += [0xad, 14, 0xd2, 0x8d, 7, 0x30]
    handler += store(0xd20e, 0)+[0x8d, 30, 0xd2, 0xee, 0, 0x30]
    handler += store(0xd201, 0x1f)
    handler += [0x68, 0xa8, 0x68, 0xaa, 0x68, 0x40]
    image = bytearray(0x10fa)
    image[:len(body)] = bytes(body)
    image[0x200:0x200+len(handler)] = bytes(handler)
    image[0x10f0:0x10fa] = b'SAPIRQ1\0'+struct.pack('<H', loop)
    header = b'SAP\r\nTYPE D\r\nINIT 2000\r\nTIME 00:00.100\r\n'
    if ntsc:
        header += b'NTSC\r\n'
    if layout != 'mono':
        header += b'STEREO\r\n'
    return header+b'\xff\xff'+struct.pack('<HH', 0x2000, 0x2000+len(image)-1)+image


def fixtures():
    profiles = []
    for divisor in (0, 1):
        for channel, mask in ((0, 1), (1, 2), (3, 4)):
            for value in (0, 7, 31):
                profiles.append((f'{divisor}-{channel}-{value}', divisor, channel, None, value, mask))
        for low, high, link, mask in ((0, 1, 0x10, 2), (2, 3, 8, 4)):
            for value in (0, 7):
                profiles.append((f'linked-{divisor}-{low}-{value}', divisor | link, low, high, value, mask))
    for name, audctl, low, high, value, mask in profiles:
        for ntsc in (False, True):
            for layout in ('mono', 'base', 'both', 'secondary'):
                yield (f'{int(ntsc)}-{layout}-{name}', fixture(ntsc, layout, audctl, low, high, value, mask),
                       mask if layout != 'secondary' else 0,
                       {'ntsc': ntsc, 'layout': layout,
                        'timer_masks': [mask] if layout == 'mono' else
                        [mask, mask] if layout == 'both' else [0, mask] if layout == 'secondary' else [mask, 0]})
