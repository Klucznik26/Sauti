#ifndef SAUTI_TEST_ATARI8_STARTUP_EVENTS_H
#define SAUTI_TEST_ATARI8_STARTUP_EVENTS_H
/* Test-only replay of observed ASAP INIT writes, at their recorded clocks.
 * Does not import CPU/player code, invent STIMER, or advance the PCM timeline.
 * B is the end-of-PlaySong boundary. Playback records after B are not replayed.
 * This reproduces the observed writes in Sauti, NOT ASAP's internal chip reset. */
#include "../src/decoders/retro/atari8/atari8_core.h"
#include <errno.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

/* Diagnostic approximation of the first chip's mono INIT. These are
 * instruction-entry estimates. The bus API requires full POKEY addresses. */
static inline bool atari8_approximate_mono_init(Atari8Core *core)
{
    Atari8Core next=*core;
    atari8_core_step(&next,3230);
    if (!atari8_core_write(&next,0xd208,0)) return false;
    atari8_core_step(&next,6);
    if (!atari8_core_write(&next,0xd20f,3)) return false;
    atari8_core_step(&next,7);
    for (int reg=8;reg>=0;--reg) {
        if (!atari8_core_write(&next,(uint16_t)(0xd200+reg),0)) return false;
        if (reg) atari8_core_step(&next,10);
    }
    atari8_core_step(&next,35568-3323);
    *core=next;
    return true;
}

static bool atari8_startup_number(const char *text, int base,
                                   unsigned long long limit, unsigned long long *value)
{
    char *end;
    if (!text || !*text || *text=='-' || *text=='+') return false;
    errno=0;
    unsigned long long parsed=strtoull(text,&end,base);
    if (errno || *end || parsed>limit) return false;
    *value=parsed;
    return true;
}

static bool atari8_startup_events(Atari8Core *core, FILE *input,
                                  unsigned *writes, uint32_t *clocks)
{
    if (!core || !input || !writes || !clocks) return false;
    Atari8Core next = *core;
    char line[256];
    unsigned count = 0;
    uint32_t now = 0;
    while (fgets(line, sizeof(line), input)) {
        char *parts[7];
        unsigned fields=0;
        unsigned long long phase=0, call=0, address=0, value=0, scanlines=0, cycle=0;
        if (!strchr(line,'\n')) return false;
        char *token=strtok(line," \t\r\n");
        while (token && fields<7u) {
            parts[fields++]=token;
            token=strtok(NULL," \t\r\n");
        }
        if (fields==6u && !strcmp(parts[0],"W")) {
            if (!atari8_startup_number(parts[1],10,0,&phase) ||
                !atari8_startup_number(parts[2],10,0xffffffffu,&call) ||
                !atari8_startup_number(parts[3],10,2000000u,&cycle) || cycle<now ||
                !atari8_startup_number(parts[4],16,0xd2ffu,&address) || address<0xd200u ||
                !atari8_startup_number(parts[5],16,255u,&value) || ++count>4096u)
                return false;
            atari8_core_step(&next, (uint32_t)cycle - now);
            if (!atari8_core_write(&next, (uint16_t)address, (uint8_t)value)) return false;
            now = (uint32_t)cycle;
        } else if (fields==4u && !strcmp(parts[0],"B")) {
            if (!atari8_startup_number(parts[1],10,2000000u,&cycle) || cycle<now ||
                !atari8_startup_number(parts[2],10,0xffffffffu,&call) ||
                !atari8_startup_number(parts[3],10,32767u,&scanlines) || !scanlines ||
                ferror(input)) return false;
            atari8_core_step(&next, (uint32_t)cycle - now);
            *core = next;
            *writes = count;
            *clocks = (uint32_t)cycle;
            return true;
        } else return false;
    }
    return false;
}
#endif
