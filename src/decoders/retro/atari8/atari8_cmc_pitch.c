/* Pitch data of the CMC format: the register values the original players
 * write for each note. Provenance: docs/ATARI8_CMC_FORMAT.md. */
#include "atari8_cmc.h"
#include <string.h>

static const uint8_t normal[64]={
    255,241,228,215,203,192,181,170,161,152,143,135,127,120,114,107,
    101,95,90,85,80,75,71,67,63,60,56,53,50,47,44,42,
    39,37,35,33,31,29,28,26,24,23,22,20,19,18,17,16,
    15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0
};
static const uint8_t bass[64]={
    0,0,0,0,242,233,218,206,191,182,170,161,152,143,137,128,
    122,113,107,101,95,0,86,80,103,96,90,85,81,76,72,67,
    63,61,57,52,51,57,45,42,40,37,36,33,31,30,0,0,
    15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0
};
static const uint8_t bass_alternate[64]={
    0,0,0,0,242,233,218,206,191,182,170,161,152,143,137,128,
    122,113,107,101,95,92,86,80,77,71,68,65,62,56,53,136,
    127,121,115,108,103,96,90,85,81,76,72,67,63,61,57,52,
    51,48,45,42,40,37,36,33,31,30,5,4,3,2,1,0
};
static const uint16_t wide[64]={
    2872,2700,2560,2410,2280,2154,2031,1920,1800,1710,1606,1510,
    1429,1345,1270,1200,1134,1072,1014,955,900,850,802,756,
    712,672,634,597,564,532,501,472,445,420,397,375,
    352,334,312,295,277,262,247,232,219,207,195,184,
    172,162,154,144,136,127,120,112,106,100,94,87,
    82,
    50,10,256
};

void atari8_cmc_default_pitch(Atari8CmcPitch *pitch,bool alternate)
{
    /* The players keep the tables one after another, one byte
     * apart, and high notes of real
     * songs read past the end of one table into the next. */
    uint8_t all[130+ATARI8_CMC_PITCH_BYTES];
    memset(all,0,sizeof all);
    memcpy(all,normal,64); memcpy(all+65,alternate ? bass_alternate : bass,64);
    for (unsigned i=0;i<64;++i) { all[130+2*i]=(uint8_t)wide[i]; all[131+2*i]=(uint8_t)(wide[i]>>8); }
    memcpy(pitch->normal,all,ATARI8_CMC_PITCH_BYTES);
    memcpy(pitch->bass,all+65,ATARI8_CMC_PITCH_BYTES);
    memcpy(pitch->wide,all+130,ATARI8_CMC_PITCH_BYTES);
}
