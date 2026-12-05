#include "../src/decoders/retro/atari8/atari8_rmt_voice.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    unsigned long distortion=10;
    char *end;
    if (argc==2) {
        distortion=strtoul(argv[1],&end,0);
        if (*end || distortion>14 || (distortion&1u)) return 2;
    } else if (argc!=1) return 2;
    for (unsigned note=0;note<=60u;++note) {
        uint8_t data[19]={0};
        Atari8RmtInstrument instrument={0};
        Atari8RmtVoice voice;
        Atari8RmtVoiceOutput output;
        data[13]=data[16]=0xff;
        data[14]=data[17]=(uint8_t)distortion;
        instrument.data=data; instrument.size=sizeof(data);
        instrument.table_end=instrument.table_loop=12;
        instrument.envelope_end=16; instrument.envelope_loop=13;
        if (atari8_rmt_voice_init_note(&voice,&instrument,(uint8_t)note)!=ATARI8_RMT_OK ||
            atari8_rmt_voice_tick(&voice,15,&output)!=ATARI8_RMT_OK) return 1;
        printf("%u %u %u\n",note,(unsigned)output.audf,(unsigned)output.audc);
    }
    return ferror(stdout) ? 1 : 0;
}
