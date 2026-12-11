/* Optional clock-boundary comparisons against a separately supplied C012294.
 * No reference code or music is bundled. Preambles use register-driven Init
 * and STIMER; full warmed states are copied for write variants. */
#include "c012294.h"
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdio.h>
#include <string.h>
static int captured_audf_test(void){
    const unsigned freq[]={0,1,7,31,255},changed[]={0,1,7,30,31,127,255};
    unsigned cases=0;unsigned long long clocks=0;
    for(unsigned pair=0;pair<2;++pair)for(unsigned slow=0;slow<2;++slow)
    for(unsigned mode=0;mode<8;++mode)for(unsigned fi=0;fi<5;++fi)
    for(unsigned pre=0;pre<228;pre+=mode==5?1u:37u){
        ad_pokey base_r;Atari8Pokey base_a;unsigned ch=pair*2u,n=freq[fi];
        unsigned bit=pair?0x20u:0x40u,ctl=slow|bit;
        ad_pokey_init(&base_r,1773447,48000);atari8_pokey_reset(&base_a,0);base_a.experimental_stimer=1;
        ad_pokey_write(&base_r,15,0);atari8_pokey_write(&base_a,15,0);
        ad_pokey_advance(&base_r,64);atari8_pokey_step(&base_a,64);
        ad_pokey_write(&base_r,8,ctl);atari8_pokey_write(&base_a,8,ctl);
        ad_pokey_write(&base_r,2*ch,n);atari8_pokey_write(&base_a,2*ch,n);
        ad_pokey_write(&base_r,2*ch+1,(mode<<5)|15);atari8_pokey_write(&base_a,2*ch+1,(mode<<5)|15);
        ad_pokey_write(&base_r,15,3);atari8_pokey_write(&base_a,15,3);
        ad_pokey_write(&base_r,9,0);atari8_pokey_write(&base_a,9,0);
        for(unsigned t=0;t<100+pre;++t){ad_pokey_advance(&base_r,1);atari8_pokey_step(&base_a,1);
            if(base_a.output[ch]!=base_r.out[ch]){fprintf(stderr,"FAIL preamble\n");return 1;}}
        if(base_a.counter[ch]!=1u||!base_a.fast_reload_valid[ch])continue;
        for(unsigned f=0;f<7;++f)for(unsigned timing=0;timing<2;++timing){
            ad_pokey r=base_r;Atari8Pokey a=base_a;a.experimental_stimer=timing;
            ad_pokey_write(&r,2*ch,changed[f]);atari8_pokey_write(&a,2*ch,changed[f]);
            ad_pokey_write(&r,8,slow);atari8_pokey_write(&a,8,slow);
            unsigned span=(n+changed[f]+2u)*(slow?114u:28u)+512u;
            for(unsigned t=0;t<span;++t){ad_pokey_advance(&r,1);atari8_pokey_step(&a,1);++clocks;
                if(a.output[ch]!=r.out[ch]){fprintf(stderr,"FAIL captured ch=%u slow=%u mode=%u old=%u new=%u pre=%u timing=%u tick=%u actual=%u ref=%u\n",ch,slow,mode,n,changed[f],pre,timing,t+1,a.output[ch],r.out[ch]);return 1;}}
            ++cases;
        }
    }
    printf("PASS: captured fast->slow AUDF: %u cases, %llu clocks\n",cases,clocks);return cases?0:1;
}

static int mux_filter_test(void){
    const unsigned freq[]={0,1,7,204,255};const int reset_at[]={-1,0,1,2,3,4,6,8};
    unsigned cases=0;unsigned long long clocks=0;
    for(unsigned filter=0;filter<2;++filter)for(unsigned slow=0;slow<2;++slow)
    for(unsigned mode=0;mode<8;++mode)for(unsigned pre=0;pre<228;pre+=mode==0?1u:37u){
        ad_pokey br;Atari8Pokey ba;unsigned source=filter,high=filter+2;
        ad_pokey_init(&br,1773447,48000);atari8_pokey_reset(&ba,0);ba.experimental_stimer=1;
        ad_pokey_write(&br,15,0);atari8_pokey_write(&ba,15,0);ad_pokey_advance(&br,64);atari8_pokey_step(&ba,64);
        ad_pokey_write(&br,8,slow);atari8_pokey_write(&ba,8,slow);
        ad_pokey_write(&br,2*source+1,(mode<<5)|15);atari8_pokey_write(&ba,2*source+1,(mode<<5)|15);
        ad_pokey_write(&br,2*high+1,0xaf);atari8_pokey_write(&ba,2*high+1,0xaf);
        ad_pokey_write(&br,15,3);atari8_pokey_write(&ba,15,3);ad_pokey_write(&br,9,0);atari8_pokey_write(&ba,9,0);
        for(unsigned t=0;t<1000+pre;++t){ad_pokey_advance(&br,1);atari8_pokey_step(&ba,1);
            if(ba.output[source]!=br.out[source]||ba.output[high]!=br.out[high]||ba.filter_latch[filter]!=br.highpass_latch[filter]){fprintf(stderr,"FAIL preamble\n");return 1;}}
        for(unsigned f=0;f<5;++f)for(unsigned reset=0;reset<8;++reset){
            ad_pokey r=br;Atari8Pokey a=ba;unsigned ctl=(slow^1u)|(filter?2u:4u);
            ad_pokey_write(&r,2*source,freq[f]);atari8_pokey_write(&a,2*source,freq[f]);
            ad_pokey_write(&r,2*high,freq[f]);atari8_pokey_write(&a,2*high,freq[f]);
            ad_pokey_write(&r,8,ctl);atari8_pokey_write(&a,8,ctl);
            for(unsigned t=0;t<1600;++t){
                if((int)t==reset_at[reset]){ad_pokey_write(&r,9,0);atari8_pokey_write(&a,9,0);}
                ad_pokey_advance(&r,1);atari8_pokey_step(&a,1);++clocks;
                unsigned level=15u*((r.out[source]^r.highpass_latch[filter])+r.out[high]);
                if(a.output[source]!=r.out[source]||a.output[high]!=r.out[high]||a.filter_latch[filter]!=r.highpass_latch[filter]||atari8_pokey_level(&a)!=level){
                    fprintf(stderr,"FAIL mux filter: filter=%u slow=%u mode=%u pre=%u freq=%u reset=%d tick=%u latch=%u/%u source=%u/%u high=%u/%u\n",filter,slow,mode,pre,freq[f],reset_at[reset],t+1,a.filter_latch[filter],r.highpass_latch[filter],a.output[source],r.out[source],a.output[high],r.out[high]);return 1;}
            }++cases;
        }
    }
    printf("PASS: mux filter enabling: %u cases, %llu clocks\n",cases,clocks);return 0;
}

int main(int argc,char **argv)
{
    if(argc==2&&!strcmp(argv[1],"--captured-audf"))return captured_audf_test();
    if(argc==2&&!strcmp(argv[1],"--mux-filter"))return mux_filter_test();
    return 2;
}
