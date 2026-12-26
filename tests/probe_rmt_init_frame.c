/* Compare the entire core after observed INIT and a silent video frame.
 * No tracker ticks or PCM are generated before PLAY. */
#ifdef RMT_INIT_REFERENCE
#include "../src/decoders/retro/atari8/atari8_core.h"
#include "c012294.h"
#include <string.h>

/* Observe precisely the same validated events in the independent model.
 * Start both copies from one initialized byte image to preserve padding. */
static ad_pokey replay[2],idle[2];

static bool observed_write(Atari8Core *core,uint16_t addr,uint8_t value)
{
    if (!atari8_core_write(core,addr,value)) return false;
    unsigned chip=core->stereo && (addr&16u);
    ad_pokey_write(&replay[chip],addr&15u,value);
    return true;
}

static void observed_step(Atari8Core *core,uint32_t ticks)
{
    atari8_core_step(core,ticks);
    for (unsigned i=0;i<atari8_core_channels(core);i++) ad_pokey_advance(&replay[i],ticks);
}
#define atari8_core_write observed_write
#define atari8_core_step observed_step
#endif
#include "atari8_startup_events.h"
#ifdef RMT_INIT_REFERENCE
#undef atari8_core_write
#undef atari8_core_step
#endif

int main(int argc,char **argv)
{
    if (argc!=3 || (strcmp(argv[2],"1") && strcmp(argv[2],"2"))) return 2;
    unsigned chips=(unsigned)(argv[2][0]-'0');
    for (unsigned hold=0;hold<2;++hold) {
        Atari8Core silent,observed;
        atari8_core_reset(&silent,false,chips==2);
        if (hold) {
            for (unsigned i=0;i<chips;++i)
                if (!atari8_core_write(&silent,(uint16_t)(0xd20f+16*i),0)) return 2;
            atari8_core_step(&silent,64);
            for (unsigned i=0;i<chips;++i)
                if (!atari8_core_write(&silent,(uint16_t)(0xd20f+16*i),3)) return 2;
        }
#ifdef RMT_INIT_REFERENCE
        for (unsigned i=0;i<chips;i++) {
            ad_pokey_init(&idle[i],1773447,48000);
            ad_pokey_write(&idle[i],15,3);
            if (hold) {
                ad_pokey_write(&idle[i],15,0);
                ad_pokey_advance(&idle[i],64);
                ad_pokey_write(&idle[i],15,3);
            }
            memcpy(&replay[i],&idle[i],sizeof idle[i]);
            ad_pokey_advance(&idle[i],35568);
        }
#endif
        memcpy(&observed,&silent,sizeof silent);
        FILE *f=fopen(argv[1],"r");
        if (!f) return 2;
        unsigned n;
        uint32_t t;
        bool ok=atari8_startup_events(&observed,f,&n,&t);
        if (fclose(f) || !ok) return 2;
        atari8_core_step(&silent,312u*114u);
        if (t!=312u*114u || n!=11u*chips || memcmp(&silent,&observed,sizeof silent)) return 1;
#ifdef RMT_INIT_REFERENCE
        if (memcmp(idle,replay,chips*sizeof(*idle))) return 3;
#endif
    }
#ifdef RMT_INIT_REFERENCE
    puts("PASS native skctl64 C012294");
#else
    puts("PASS native skctl64");
#endif
    return 0;
}
