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
    unsigned long command,param,second_command,second_param;
    uint8_t data[19]={0};
    Atari8RmtInstrument instrument={0};
    Atari8RmtVoice voice;
    if ((argc!=3 && argc!=5) || !number(argv[1],7,&command) || !number(argv[2],255,&param))
        return 2;
    second_command=command; second_param=param;
    if (argc==5 && (!number(argv[3],7,&second_command) ||
                    !number(argv[4],255,&second_param))) return 2;
    data[13]=data[16]=0xff;
    data[14]=(uint8_t)((command<<4)|0x0a);
    data[17]=(uint8_t)((second_command<<4)|0x0a);
    data[15]=(uint8_t)param; data[18]=(uint8_t)second_param;
    instrument.data=data; instrument.size=sizeof(data);
    instrument.table_end=instrument.table_loop=12;
    instrument.envelope_end=16; instrument.envelope_loop=13;
    if (atari8_rmt_voice_init_note(&voice,&instrument,24)!=ATARI8_RMT_OK) return 1;
    for (unsigned i=0;i<4;++i) {
        Atari8RmtVoiceOutput out;
        if (atari8_rmt_voice_tick(&voice,15,&out)!=ATARI8_RMT_OK) return 1;
        printf("%02X/%02X\n",(unsigned)out.audf,(unsigned)out.audc);
    }
    return ferror(stdout) ? 1 : 0;
}
