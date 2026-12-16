#!/usr/bin/env python3
"""Build a test-only metadata observer from separately obtained libvgm.

No external implementation is committed or linked into Sauti. The extracted
functions and lookup table remain verbatim. The surrounding stub provides
file bytes, loader size and the POKEY base clock, not native parser results.
"""
import hashlib
from pathlib import Path
import re
import sys

source = Path(sys.argv[1]).read_bytes()
expected = 'f1661f89171fea9e674b90e99747236970f89a843bfad9d928e567030f9cdb54'
actual = hashlib.sha256(source).hexdigest()
if actual != expected:
    raise SystemExit(f'Unreviewed libvgm source: {actual}; expected {expected}')
text = source.decode()

def function(signature):
    start = text.index(signature)
    opening = text.index('{', start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (text[end] == '{') - (text[end] == '}')
        end += 1
    return text[start:end] + '\n'

preamble = r'''
#include <cstdint>
#include <cstddef>
#include <vector>
using UINT8=uint8_t;using UINT16=uint16_t;using UINT32=uint32_t;
#define INLINE static inline
struct XHDR_DATA32 {UINT8 type;UINT32 data;};
struct XHDR_DATA16 {UINT8 type,flags;UINT16 data;};
static size_t DataLoader_GetSize(const size_t *size){return *size;}
class VGMPlayer {
public:
    const UINT8 *_fileData;size_t bytes;size_t *_dLoad;
    std::vector<XHDR_DATA32> _xHdrChipClk;
    std::vector<XHDR_DATA16> _xHdrChipVol;
    enum {_CHIP_COUNT=48};
    static const UINT16 _CHIP_VOLUME[_CHIP_COUNT];
    UINT32 GetHeaderChipClock(UINT8) const;
    UINT32 GetChipCount(UINT8) const;
    UINT32 GetChipClock(UINT8,UINT8) const;
    UINT16 GetChipVolume(UINT8,UINT8,UINT8) const;
    void ParseXHdr_Data32(UINT32,std::vector<XHDR_DATA32>&);
    void ParseXHdr_Data16(UINT32,std::vector<XHDR_DATA16>&);
};
'''
helpers = ''.join(function(s) for s in (
    'INLINE UINT16 ReadLE16(', 'INLINE UINT32 ReadLE32(',
    'INLINE UINT32 ReadRelOfs(', 'INLINE UINT16 MulFixed8x8('))
array = re.search(r'/\*static\*/ const UINT16 VGMPlayer::_CHIP_VOLUME\[_CHIP_COUNT\] =\s*\{.*?\};', text, re.S)
assert array
functions = ''.join(function(s) for s in (
    'void VGMPlayer::ParseXHdr_Data32(', 'void VGMPlayer::ParseXHdr_Data16(',
    'inline UINT32 VGMPlayer::GetChipCount(', 'UINT32 VGMPlayer::GetChipClock(',
    'UINT16 VGMPlayer::GetChipVolume('))
bridge = r'''
UINT32 VGMPlayer::GetHeaderChipClock(UINT8 chip) const
{return chip==0x1e?ReadLE32(_fileData+0xb0):0;}
extern "C" void vgm_libvgm_metadata(const UINT8 *p,size_t n,UINT32 clock[2],UINT16 volume[2])
{
    VGMPlayer v;v._fileData=p;v.bytes=n;v._dLoad=&v.bytes;
    UINT32 start=ReadRelOfs(p,0x34);
    UINT32 extra=start>=0xc0?ReadRelOfs(p,0xbc):0;
    if(extra){
        UINT32 size=ReadLE32(p+extra);
        if(size>=8)v.ParseXHdr_Data32(ReadRelOfs(p,extra+4),v._xHdrChipClk);
        if(size>=12)v.ParseXHdr_Data16(ReadRelOfs(p,extra+8),v._xHdrChipVol);
    }
    for(unsigned chip=0;chip<2;++chip){
        clock[chip]=v.GetChipClock(0x1e,chip);
        volume[chip]=v.GetChipVolume(0x1e,chip,0);
    }
}
'''
Path(sys.argv[2]).write_text(preamble+helpers+array.group()+'\n'+functions+bridge)
print(f'libvgm b27cbcd54955513c4a4d88b5f5ebd9e853acca0d: SHA256 {actual}; verbatim metadata functions/table')
