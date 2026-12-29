/* Optional test only. Compare a canonical mono LZSS source with the local
 * C012294 model. Link with --wrap=atari8_core_reset for controlled Init64. */
#include "atari8_lzss_reference.h"

int main(int argc,char **argv)
{
    if (argc!=3 || (strcmp(argv[2],"pal") && strcmp(argv[2],"ntsc"))) return 2;
    bool ntsc=!strcmp(argv[2],"ntsc");
    const unsigned rate=8000, period=114u*(ntsc?262u:312u);
    const unsigned clock=ntsc?1789773u:1773447u;
    static uint8_t input[64+30000*9+1];
    size_t header=(size_t)sprintf((char *)input,"SAP\r\nTYPE R\r\n%s\r\n",ntsc?"NTSC\r\n":"");
    FILE *f=fopen(argv[1],"rb");
    if (!f) return 2;
    size_t bytes=fread(input+header,1,30000*9+1,f);
    bool ok=!ferror(f);
    if (fclose(f) || !ok || !bytes || bytes%9) return 2;
    Atari8Sapr stream;
    if (atari8_sapr_open(&stream,input,bytes+header,rate)!=ATARI8_SAPR_OK) return 2;
    Atari8Core core;
    atari8_core_reset(&core,ntsc,false);
    ad_pokey ref;
    ad_pokey_init(&ref,clock,rate);
    ad_pokey_write(&ref,15,3);
    ad_pokey_write(&ref,15,0);
    ad_pokey_advance(&ref,64);
    ad_pokey_write(&ref,15,3);
    RmtReferencePcm pcm;
    /* SAP-R uses integer Hz for both clocks. */
    reference_pcm_init(&pcm,1,rate,false);
    pcm.period=clock;
    const uint64_t cycles=(bytes/9)*period;
    for (uint64_t t=0;t<cycles;t++) {
        if (t%period==0) {
            const uint8_t *row=input+header+9*(t/period);
            static const uint8_t order[]={0,2,4,6,8,1,3,5,7};
            for (unsigned j=0;j<9;j++) {
                unsigned reg=order[j];
                if (!atari8_core_write(&core,0xd200+reg,row[reg])) return 2;
                ad_pokey_write(&ref,reg,row[reg]);
            }
        }
        int32_t levels[2]={ref.audio_level,0};
        int16_t actual[2]={0};
        bool ready=(t+1)*rate/clock>pcm.frames;
        if (ready && atari8_sapr_next(&stream,actual)!=ATARI8_SAPR_OK) return 1;
        if (!reference_pcm_clock(&pcm,t,levels,ready,actual)) return 1;
        ad_pokey_advance(&ref,1);
        atari8_core_step(&core,1);
        if (!digital(&core.pokey[0],&ref)) {
            fprintf(stderr,"Digital mismatch at cycle %llu\n",(unsigned long long)t);
            return 1;
        }
    }
    int16_t end[2];
    if (pcm.frames!=cycles*rate/clock || atari8_sapr_next(&stream,end)!=ATARI8_SAPR_EOF) return 1;
    printf("PASS %s rows=%zu cycles=%llu frames=%llu peak=%u rms=%.8f\n",argv[2],bytes/9,
           (unsigned long long)cycles,(unsigned long long)pcm.frames,pcm.peak[0],sqrt(pcm.squares[0]/pcm.frames));
    return 0;
}
