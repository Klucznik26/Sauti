#ifndef SAUTI_AAC_TNS960_REFERENCE_H
#define SAUTI_AAC_TNS960_REFERENCE_H
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

/* Two identical AUs at 44100 Hz. Source and hashes in
 * tests/data/aac_scalable/tns960_reference.json. */
static const char *const tns_files[] = {
        "tests/data/aac_scalable/tns960_mono.f32le",
        "tests/data/aac_scalable/tns960_m0.f32le",
        "tests/data/aac_scalable/tns960_m2.f32le"
    };
static const uint8_t tns_payload[3][14] = {
        {0x00,0x6b,0x10,0x88,0xc8,0x21,0x7f,0x80},
        {0x00,0x4a,0xc4,0x22,0x56,0x21,0x09,0x90,0x42,0xff,0x08,0xc2,0x17,0xf8},
        {0x00,0x6a,0xc4,0x22,0x56,0x21,0x09,0x90,0x42,0xff,0x08,0xc2,0x17,0xf8}
    };
static float reference_f32le(FILE *input) {
    uint8_t bytes[4];
    uint32_t bits;
    float sample;
    assert(sizeof sample == sizeof bits);
    assert(fread(bytes, 1, sizeof bytes, input) == sizeof bytes);
    bits = (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 |
           (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
    memcpy(&sample, &bits, sizeof sample);
    assert(isfinite(sample));
    return sample;
}
#endif
