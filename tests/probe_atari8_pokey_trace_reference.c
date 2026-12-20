/* Diagnostic, strict digital replay of external normalized write traces.
 * Both chips receive an explicit controlled preamble before trace clock 0.
 * This does not reconstruct the captured emulator's internal power-on state.
 * Use probe_atari8_pokey_trace_reference.py to validate provenance and compile
 * against the optional pinned C012294; never link that source into Sauti.
 * Exit 0: equal; 1: digital differences; 2: invalid/unsupported input.
 * Input: chips writes end_cycle clock_hz, then cycle chip register value.
 * All numbers decimal. Observe after every master clock, including muted
 * voices, with no phase/gain/polarity fit and no imported reference state. */
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include "c012294.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SIGNAL_BITS=9 };
typedef struct { unsigned long long cycle; unsigned chip,reg,value; } Event;
static bool read_numbers(FILE *input,unsigned count,unsigned long long *values)
{
    char line[256];
    if(!fgets(line,sizeof line,input)||!strchr(line,'\n'))return false;
    char *part=strtok(line," \t\r\n");
    for(unsigned i=0;i<count;++i) {
        if(!part||*part=='-'||*part=='+')return false;
        char *end;errno=0;values[i]=strtoull(part,&end,10);
        if(errno||*end)return false;
        part=strtok(NULL," \t\r\n");
    }
    return part==NULL;
}
static void write_both(ad_pokey *r,Atari8Pokey *p,unsigned reg,unsigned value)
{
    ad_pokey_write(r,reg,value);
    if(!atari8_pokey_write(p,(uint8_t)reg,(uint8_t)value)) {
        fprintf(stderr,"unsupported register %u value %u\n",reg,value);exit(2);
    }
}
static unsigned difference(ad_pokey *r,Atari8Pokey *p)
{
    unsigned mask=0,level=0;uint8_t irq;
    for(unsigned ch=0;ch<4;++ch) {
        if(r->out[ch]!=p->output[ch])mask|=1u<<ch;
        unsigned bit=r->out[ch]^(ch<2?r->highpass_latch[ch]:0);
        if((r->AUDC[ch]&16u)||bit)level+=r->AUDC[ch]&15u;
    }
    for(unsigned ch=0;ch<2;++ch)
        if(r->highpass_latch[ch]!=p->filter_latch[ch])mask|=16u<<ch;
    if(!atari8_pokey_read(p,14,&irq))exit(2);
    if((irq^ad_pokey_read(r,R_IRQST))&7u)mask|=64u;
    if(level!=atari8_pokey_level(p))mask|=128u;
    if(atari8_pokey_irq(p)!=ad_pokey_irq_asserted(r))mask|=256u;
    return mask;
}
int main(int argc,char **argv)
{
    if(argc!=2)return 2;
    FILE *f=fopen(argv[1],"r");if(!f)return 2;
    Event *events=NULL;unsigned long long values[4];
    if(!read_numbers(f,4,values)||!values[0]||values[0]>2||
       !values[1]||values[1]>100000||!values[2]||values[2]>10000000||
       (values[3]!=1773447&&values[3]!=1789773))goto invalid;
    unsigned chips=(unsigned)values[0],count=(unsigned)values[1];
    unsigned long long end=values[2];unsigned hz=(unsigned)values[3];
    events=calloc(count,sizeof(*events));if(!events)goto invalid;
    unsigned long long last=0;
    for(unsigned i=0;i<count;++i) {
        Event *e=events+i;
        if(!read_numbers(f,4,values)||values[0]<last||values[0]>=end||
           values[1]>=chips||values[2]>15||values[3]>255)goto invalid;
        *e=(Event){values[0],(unsigned)values[1],(unsigned)values[2],(unsigned)values[3]};
        last=e->cycle;
    }
    char extra;if(fscanf(f," %c",&extra)!=EOF||ferror(f))goto invalid;
    if(fclose(f)){free(events);return 2;}f=NULL;
    ad_pokey reference[2];Atari8Pokey native[2];unsigned prefix_bad[2]={0};
    for(unsigned ch=0;ch<chips;++ch) {
        ad_pokey_init(reference+ch,hz,48000);atari8_pokey_reset(native+ch,hz==1789773u);
        native[ch].experimental_stimer=true;
        write_both(reference+ch,native+ch,15,0);
        ad_pokey_advance(reference+ch,64);atari8_pokey_step(native+ch,64);
        write_both(reference+ch,native+ch,8,0);
        for(unsigned voice=0;voice<4;++voice) {
            write_both(reference+ch,native+ch,2*voice,7);
            write_both(reference+ch,native+ch,2*voice+1,0);
        }
        write_both(reference+ch,native+ch,15,3);
        write_both(reference+ch,native+ch,9,0);
        for(unsigned t=0;t<4;++t) {
            ad_pokey_advance(reference+ch,1);atari8_pokey_step(native+ch,1);
            prefix_bad[ch]|=difference(reference+ch,native+ch);
        }
    }
    unsigned next=0;unsigned long long bad[2][SIGNAL_BITS]={{0}},first[2]={0};unsigned first_mask[2]={0};
    unsigned long long write_observations[2]={0},write_status_bad[2]={0},write_pin_bad[2]={0};
    unsigned long long asserted_clocks[2]={0},assertions[2]={0},enable_writes[2]={0};
    unsigned enabled_masks[2]={0};bool previous_irq[2]={false};
    for(unsigned long long cycle=0;cycle<end;++cycle) {
        while(next<count&&events[next].cycle==cycle) {
            Event *e=events+next++;write_both(reference+e->chip,native+e->chip,e->reg,e->value);
            /* Observe the write edge before any master clock can release
             * a held IRQ pad. Clock-only comparison misses early ACK. */
            unsigned chip=e->chip;uint8_t status;
            if(!atari8_pokey_read(native+chip,14,&status))exit(2);
            ++write_observations[chip];
            if((status^ad_pokey_read(reference+chip,R_IRQST))&7u)++write_status_bad[chip];
            if(atari8_pokey_irq(native+chip)!=ad_pokey_irq_asserted(reference+chip))++write_pin_bad[chip];
            if(e->reg==14u&&(e->value&7u)){
                ++enable_writes[chip];enabled_masks[chip]|=e->value&7u;
            }
        }
        for(unsigned ch=0;ch<chips;++ch) {
            ad_pokey_advance(reference+ch,1);atari8_pokey_step(native+ch,1);
            bool irq=ad_pokey_irq_asserted(reference+ch);
            if(irq){++asserted_clocks[ch];if(!previous_irq[ch])++assertions[ch];}
            previous_irq[ch]=irq;
            unsigned mask=difference(reference+ch,native+ch);
            if(mask&&!first[ch]) {
                first[ch]=cycle+1;first_mask[ch]=mask;
                fprintf(stderr,"first chip=%u clock=%llu mask=%u audctl=%u AUDF=%u,%u,%u,%u AUDC=%u,%u,%u,%u\n",ch,cycle+1,mask,native[ch].audctl,native[ch].audf[0],native[ch].audf[1],native[ch].audf[2],native[ch].audf[3],native[ch].audc[0],native[ch].audc[1],native[ch].audc[2],native[ch].audc[3]);
            }
            for(unsigned bit=0;bit<SIGNAL_BITS;++bit)if(mask&(1u<<bit))++bad[ch][bit];
        }
    }
    if(next!=count){free(events);return 2;}
    printf("{\"writes\":%u,\"clocks\":%llu,\"clock_hz\":%u,\"chips\":[",count,end,hz);
    for(unsigned ch=0;ch<chips;++ch) {
        printf("%s{\"prefix_mask\":%u,\"first_clock\":%llu,\"first_mask\":%u,\"mismatch_clocks_by_bit\":[",ch?",":"",prefix_bad[ch],first[ch],first_mask[ch]);
        for(unsigned bit=0;bit<SIGNAL_BITS;++bit)printf("%s%llu",bit?",":"",bad[ch][bit]);
        printf("],\"irq_write_observations\":%llu,\"irq_write_status_mismatches\":%llu,\"irq_write_pin_mismatches\":%llu,\"irq_asserted_clocks\":%llu,\"irq_assertions\":%llu,\"timer_enable_writes\":%llu,\"enabled_timer_mask\":%u}",
            write_observations[ch],write_status_bad[ch],write_pin_bad[ch],asserted_clocks[ch],assertions[ch],enable_writes[ch],enabled_masks[ch]);
    }
    printf("]}\n");free(events);
    unsigned failed=0;for(unsigned ch=0;ch<chips;++ch)failed|=prefix_bad[ch]|first_mask[ch];
    for(unsigned ch=0;ch<chips;++ch)if(write_status_bad[ch]||write_pin_bad[ch])failed|=1u;
    return failed?1:0;
invalid:
    if(f)fclose(f);
    free(events);return 2;
}
