#include "../src/decoders/retro/atari8/atari8_rmt_voice.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

static bool number(const char *s, unsigned long max, unsigned long *out)
{
    char *end;
    unsigned long n;
    errno=0;
    if (!s || !*s || *s=='-') return false;
    n=strtoul(s,&end,0);
    if (errno || *end || n>max) return false;
    *out=n;
    return true;
}

int main(int argc, char **argv)
{
    unsigned long delay,shift,command,param,ticks,vibrato=0;
    uint8_t data[19]={0};
    Atari8RmtInstrument instrument={0};
    Atari8RmtVoice voice;
    if ((argc!=6 && argc!=7) || !number(argv[1],255,&delay) || !number(argv[2],255,&shift) ||
        !number(argv[3],7,&command) || !number(argv[4],255,&param) ||
        !number(argv[5],1000,&ticks) || (argc==7 && !number(argv[6],3,&vibrato))) return 2;
    data[13]=data[16]=0xff;
    data[14]=data[17]=(uint8_t)((command<<4)|0x0a);
    data[15]=data[18]=(uint8_t)param;
    instrument.data=data; instrument.size=sizeof(data);
    instrument.table_end=instrument.table_loop=12;
    instrument.envelope_end=16; instrument.envelope_loop=13;
    instrument.delay=(uint8_t)delay; instrument.frequency_shift=(uint8_t)shift;
    instrument.vibrato=(uint8_t)vibrato;
    if (atari8_rmt_voice_init_note(&voice,&instrument,24)!=ATARI8_RMT_OK) return 1;
    for (unsigned i=0;i<ticks;++i) {
        Atari8RmtVoiceOutput out;
        if (atari8_rmt_voice_tick(&voice,15,&out)!=ATARI8_RMT_OK) return 1;
        printf("%02X/%02X\n",(unsigned)out.audf,(unsigned)out.audc);
    }
    return ferror(stdout) ? 1 : 0;
}
