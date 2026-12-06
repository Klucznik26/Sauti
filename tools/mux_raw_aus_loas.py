#!/usr/bin/env python3
"""Test tool (not a product): wraps the raw access units of tools/sauti_aac_gen.c or tools/sauti_usac_gen.c (PREFIX.asc / PREFIX.aus, USAC also PREFIX.ascbits) in a LOAS / LATM stream (AudioSyncStream): every frame carries its StreamMuxConfig
(audioMuxVersion 0, one program, one layer, frameLengthType 0) with the AudioSpecificConfig, then the payload length and the payload.  For the object types FFmpeg's LATM muxer cannot write
(ER AAC LC / LTP, Main with 960 lines, ...).  usage: mux_raw_aus_loas.py PREFIX OUT.loas"""
import os, struct, sys

def main():
    prefix, out = sys.argv[1], sys.argv[2]
    same = len(sys.argv) > 3 and sys.argv[3] == 'same'          # 'same': the StreamMuxConfig only in the first element, then useSameStreamMux = 1
    asc = open(prefix + '.asc', 'rb').read(); raw = open(prefix + '.aus', 'rb').read()
    asc_bits = ''.join(format(b, '08b') for b in asc)
    # the ASC length in bits: the generator writes it byte-padded; the decoders parse it by syntax, so the padding bits must not be counted: find the end from the object type
    aot = int(asc_bits[:5], 2)
    n = 5 + 4 + 4 + 3                                           # aot, rate, config, GASpecificConfig's three flags
    if aot == 31: aot = 32 + int(asc_bits[5:11], 2)
    if aot == 42: n = int(open(prefix + '.ascbits').read())    # USAC: the generator (tools/sauti_usac_gen.c) writes the exact length of its AudioSpecificConfig
    if aot == 22:
        n = 9 + (24 if asc_bits[5:9] == '1111' else 0) + 4
        n += 1  # frameLengthFlag
        core = asc_bits[n] == '1'; n += 1
        if core: n += 14
        extension = asc_bits[n] == '1'; n += 1
        if extension: n += 17  # numOfSubFrame, layer_length, extensionFlag3
        n += 2  # epConfig (present even without extensionFlag)
        if n > len(asc_bits): raise ValueError('truncated BSAC ASC')
    if aot == 39 and os.path.exists(prefix + '.ascbits'): n = int(open(prefix + '.ascbits').read())   # ELD with the low-delay SBR: the exact ASC length (the ELDSpecificConfig is longer than the plain ER one)
    elif aot in (17, 19, 23): n += 3 + 1 + 2                      # ER (the generator sets extensionFlag = 1): resilience flags (3), extensionFlag3, epConfig (2)
    asc_bits = asc_bits[:n]
    p = 0; res = b''; first = True
    while p + 4 <= len(raw):
        ln = struct.unpack('>I', raw[p:p+4])[0]; au = raw[p+4:p+4+ln]; p += 4 + ln
        if same and not first:
            b = '1'                                             # useSameStreamMux = 1: no config
        else:
            b = '0'                                             # useSameStreamMux = 0: the config follows
            b += '0' + '1' + format(0, '06b') + format(0, '04b') + format(0, '03b')    # audioMuxVersion, allStreamsSameTimeFraming, numSubFrames, numProgram, numLayer
            b += asc_bits
            b += format(0, '03b') + format(0xff, '08b') + '0' + '0'                # frameLengthType, latmBufferFullness, otherDataPresent, crcCheckPresent
        first = False
        l = len(au)
        while l >= 255: b += format(255, '08b'); l -= 255
        b += format(l, '08b')                                   # PayloadLengthInfo
        b += ''.join(format(x, '08b') for x in au)
        b += '0' * (-len(b) % 8)
        body = int(b, 2).to_bytes(len(b) // 8, 'big')
        hdr = (0x2b7 << 13) | len(body)
        res += struct.pack('>H', hdr >> 8)[0:0] + bytes([(hdr >> 16) & 0xff, (hdr >> 8) & 0xff, hdr & 0xff]) + body
    open(out, 'wb').write(res)

main()
