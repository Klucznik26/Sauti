/* Independent C012294 fingerprints; reference pins are in
 * atari8_pokey_reference_sources.json. PAL then NTSC, $20..$27 then $03.
 * This is a deterministic test checksum, not a cryptographic primitive. */
#ifndef ATARI8_POKEY_SERIAL_CLOCK_GOLDENS_H
#define ATARI8_POKEY_SERIAL_CLOCK_GOLDENS_H
#include <stdint.h>
static const uint64_t serial_clock_goldens[18]={
    UINT64_C(0xc2f7bd5a6b67bd1d),
    UINT64_C(0x0e158d67d90cbb2d),
    UINT64_C(0x0e158d67d90cbb2d),
    UINT64_C(0x0e158d67d90cbb2d),
    UINT64_C(0xc2f7bd5a6b67bd1d),
    UINT64_C(0x0e158d67d90cbb2d),
    UINT64_C(0x0e158d67d90cbb2d),
    UINT64_C(0x0e158d67d90cbb2d),
    UINT64_C(0xe9cec1cb6c6742a5),
    UINT64_C(0xc2f7bd5a6b67bd1d),
    UINT64_C(0x0e158d67d90cbb2d),
    UINT64_C(0x0e158d67d90cbb2d),
    UINT64_C(0x0e158d67d90cbb2d),
    UINT64_C(0xc2f7bd5a6b67bd1d),
    UINT64_C(0x0e158d67d90cbb2d),
    UINT64_C(0x0e158d67d90cbb2d),
    UINT64_C(0x0e158d67d90cbb2d),
    UINT64_C(0xe9cec1cb6c6742a5)
};
#endif
