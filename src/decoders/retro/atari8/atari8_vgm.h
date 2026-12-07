#ifndef ATARI8_VGM_H
#define ATARI8_VGM_H
#include "atari8_core.h"
#include "atari8_pcm.h"
#include <stddef.h>

typedef enum {
    ATARI8_VGM_OK=0, ATARI8_VGM_BAD_FORMAT, ATARI8_VGM_UNSUPPORTED,
    ATARI8_VGM_LIMIT, ATARI8_VGM_EOF
} Atari8VgmResult;
typedef struct {
    const uint8_t *data; /* Borrowed immutable image. */
    size_t start, end;
    uint32_t clock_hz, version;
    uint64_t ticks; /* 44100 Hz timeline; calculated from commands. */
} Atari8VgmInfo;
typedef struct {
    Atari8VgmInfo info;
    Atari8Core core;
    Atari8Pcm pcm;
    size_t offset;
    uint64_t ticks, cycle, until, position, length;
    Atari8VgmResult terminal;
} Atari8Vgm;

/* Initial mono POKEY-only uncompressed VGM 1.61/1.70/1.71 subset.
 * Supports BB writes, 61/62/63 and 70..7F waits, 66 end. One pass only;
 * native loops, VGZ, DAC/data blocks, extra-header and multi-chip playback
 * are unsupported. Limits: 8 MiB, 2M commands, one hour of waits.
 * Explicit header clock: 192000..20000000 Hz. All source commands are
 * validated at open; failed open/seek leaves caller state unchanged. */
Atari8VgmResult atari8_vgm_parse(const uint8_t *data,size_t size,Atari8VgmInfo *out);
Atari8VgmResult atari8_vgm_open(Atari8Vgm *s,const uint8_t *data,size_t size,uint32_t rate);
Atari8VgmResult atari8_vgm_next(Atari8Vgm *s,int16_t out[2]);
/* Sample-exact replay; seek target is capped at 600 seconds from start. */
Atari8VgmResult atari8_vgm_seek(Atari8Vgm *s,uint64_t position);
#endif
