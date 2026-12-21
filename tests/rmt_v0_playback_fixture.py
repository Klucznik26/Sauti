"""Authored fixtures for historical v0 output and table startup."""
import struct

def fixture(stereo, multi, control):
    m=bytearray(0x3a if stereo else 0x36)
    m[:4]=b"RMT8" if stereo else b"RMT4"
    m[4:8]=bytes((64,4,1,0))
    for offset,address in ((8,0x4010),(10,0x4012),(12,0x4013),(14,0x402e),(16,0x4014)):
        m[offset:offset+2]=address.to_bytes(2,"little")
    m[0x12]=0x2a; m[0x13]=0x40
    m[0x14]=0 if multi else 1; m[0x15]=1
    m[0x1c]=9 if multi else 8; m[0x1d]=0; m[0x1e]=control
    m[0x24:0x2a]=bytes((255,10,0,255,10,0))
    m[0x2a:0x2e]=bytes((0xd8,3,0x3e,63))
    channels=8 if stereo else 4
    m[0x2e:0x2e+channels]=b"\xff"*channels; m[0x2e]=0
    if stereo: m[0x32]=0
    m[0x2e+channels:]=bytes((0xfe,0,0x2e,0x40))
    return b"\xff\xff"+struct.pack("<HH",0x4000,0x4000+len(m)-1)+m


def command7_fixture(stereo, parameter):
    """Historical command 7 sets a note; $80 is not its DAC sentinel."""
    if not 0 <= parameter <= 255:
        raise ValueError("command parameter must be a byte")
    data=bytearray(fixture(stereo,False,0))
    data[6+0x14]=0
    data[6+0x24:6+0x2a]=bytes((255,0x7a,parameter))*2
    return bytes(data)
