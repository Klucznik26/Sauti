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
    unsigned long control,first,second,command;
    uint8_t data[20]={0};
    Atari8RmtInstrument instrument={0};
    Atari8RmtVoice voice;
    if (argc!=5 || !number(argv[1],255,&control) || !number(argv[2],255,&first) ||
        !number(argv[3],255,&second) || !number(argv[4],7,&command)) return 2;
    data[12]=(uint8_t)first; data[13]=(uint8_t)second;
    data[14]=data[17]=0xff;
    data[15]=data[18]=(uint8_t)((command<<4)|0x0a);
    instrument.data=data; instrument.size=sizeof(data);
    instrument.table_end=13; instrument.table_loop=12;
    instrument.envelope_end=17; instrument.envelope_loop=14;
    instrument.table_control=(uint8_t)control;
    if (atari8_rmt_voice_init_note(&voice,&instrument,24)!=ATARI8_RMT_OK) return 1;
    for (unsigned i=0;i<12u;++i) {
        Atari8RmtVoiceOutput output;
        if (atari8_rmt_voice_tick(&voice,15,&output)!=ATARI8_RMT_OK) return 1;
        printf("%02X/%02X\n",(unsigned)output.audf,(unsigned)output.audc);
    }
    return ferror(stdout) ? 1 : 0;
}
