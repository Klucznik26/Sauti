"""Authored nested timer IRQ guest; IRQ sources remain the real POKEY."""
import struct

def store(address, value):
    return [0xa9, value, 0x8d, address & 255, address >> 8]

def fixture(ntsc, stereo, outer, inner, divisor):
    assert outer in (0, 1, 3) and inner in (0, 1, 3) and outer != inner
    masks = {0: 1, 1: 2, 3: 4}
    body = [0x78]+store(0xfffe, 0)+store(0xffff, 0x22)
    body += store(0xd20e, 0)+store(0xd20f, 0)+[0xea]*64
    body += store(0xd208, divisor)+store(0xd200+2*outer, 7)
    body += store(0xd20f, 3)+store(0xd209, 0)+store(0xd20e, masks[outer])
    body += [0xa2, 0x33, 0xa0, 0xcc, 0xa9, 0x5a, 0x58, 0xea]
    loop = 0x2000+len(body)
    body += [0x4c, loop & 255, loop >> 8]
    save = [0x48, 0x8a, 0x48, 0x98, 0x48, 0xba]
    restore = [0x68, 0xa8, 0x68, 0xaa, 0x68, 0x40]
    h = save+[0x8e, 3, 0x30, 0xbd, 4, 1, 0x8d, 10, 0x30, 0xee, 0, 0x30]
    h += store(0xd20e, 0)+store(0xfffe, 0)+store(0xffff, 0x24)
    h += store(0xd200+2*inner, 3)+store(0xd209, 0)+store(0xd20e, masks[inner])
    # 256 iterations keep I set long enough for either real divisor.
    h += [0xa2, 0, 0xca, 0xd0, 0xfd]
    h += [0x18, 0xd8, 0xa2, 0x69, 0xa0, 0x96, 0xa9, 0xa5, 0x58, 0xea]
    h += [0x8d, 6, 0x30, 0x8e, 7, 0x30, 0x8c, 8, 0x30]
    h += [0x08, 0x68, 0x8d, 9, 0x30, 0xee, 2, 0x30]+restore
    inner_handler = save+[0x8e, 4, 0x30, 0xbd, 4, 1, 0x8d, 5, 0x30]
    inner_handler += store(0xd20e, 0)+[0xee, 1, 0x30]+store(0xd201, 0x1f)+restore
    image = bytearray(0x10fa)
    image[:len(body)] = bytes(body)
    image[0x200:0x200+len(h)] = bytes(h)
    image[0x400:0x400+len(inner_handler)] = bytes(inner_handler)
    image[0x10f0:0x10fa] = b'SAPNEST\0'+struct.pack('<H', loop)
    header = b'SAP\r\nTYPE D\r\nINIT 2000\r\nTIME 00:00.100\r\n'
    if ntsc: header += b'NTSC\r\n'
    if stereo: header += b'STEREO\r\n'
    return header+b'\xff\xff'+struct.pack('<HH', 0x2000, 0x2000+len(image)-1)+image, loop
