/* Batched rendering against one feed and one full step per clock: the same
 * frames at the same clocks, the same chip state, and the same integrator. */
#include "../src/decoders/retro/atari8/atari8_core_pcm.h"
#include <stdio.h>
#include <string.h>
static uint64_t seed;
static uint32_t rnd(void){seed^=seed<<13;seed^=seed>>7;seed^=seed<<17;return (uint32_t)(seed>>16);}
int main(void)
{
    static const uint32_t rates[]={8000,44100,48000,96000,192000};
    uint64_t clocks=0,frames=0,runs=0;
    for (unsigned c=0;c<600u;++c) {
        seed=UINT64_C(0x9e3779b97f4a7c15)*(c+1u);
        Atari8Core a,b; Atari8Pcm pa,pb; bool stereo=(c&1u)!=0;
        double gain=c%7u ? 1.0 : 0.37;
        atari8_core_reset(&a,(c&2u)!=0,stereo);
        if (!atari8_pcm_init(&pa,a.pokey[0].clock_hz,rates[c%5u],stereo ? 2u : 1u,c%3u!=0)) return 1;
        atari8_pcm_set_band_limited(&pa,c%4u!=0);
        b=a; pb=pa;
        for (unsigned burst=0;burst<25u;++burst) {
            unsigned writes=rnd()%10u;
            while (writes--) {
                unsigned reg=rnd()%10u; if (reg==9u) reg=15u;
                uint8_t v=reg==15u ? (rnd()%4u ? 3u : (uint8_t)rnd()) : (uint8_t)rnd();
                uint16_t at=(uint16_t)(0xd200u+16u*(stereo ? rnd()&1u : 0u)+reg);
                if (atari8_core_write(&a,at,v)!=atari8_core_write(&b,at,v)) { printf("FAIL write\n"); return 1; }
            }
            uint32_t left=1u+rnd()%3000u;
            while (left) {
                int16_t fa[2]={7,7},fb[2]={7,7}; bool ready,plain=false;
                uint32_t n=atari8_core_pcm_run(&a,&pa,left,gain,fa,&ready);
                if (!n || n>left) { printf("FAIL %u clocks of %u\n",n,left); return 1; }
                for (uint32_t i=0;i<n;++i) {
                    if (plain) { printf("FAIL run passes a frame, case %u\n",c); return 1; }
                    uint16_t level[2]={atari8_pcm_pokey_dac(&b.pokey[0]),stereo ? atari8_pcm_pokey_dac(&b.pokey[1]) : 0};
                    plain=atari8_pcm_feed_u16_gain(&pb,level,gain,fb);
                    atari8_pokey_step_full(&b.pokey[0],1u); if (stereo) atari8_pokey_step_full(&b.pokey[1],1u);
                }
                if (!ready && n!=left) { printf("FAIL run stops without a frame, case %u\n",c); return 1; }
                if (ready!=plain || memcmp(fa,fb,sizeof fa) || memcmp(&a,&b,sizeof a) || memcmp(&pa,&pb,sizeof pa)) {
                    printf("FAIL case %u burst %u: frame %d/%d samples %d/%d\n",c,burst,ready,plain,fa[0],fb[0]); return 1; }
                left-=n; clocks+=n; frames+=ready; ++runs;
            }
        }
    }
    printf("PASS: batched rendering equals single clocks, %llu clocks, %llu frames, %llu runs\n",
        (unsigned long long)clocks,(unsigned long long)frames,(unsigned long long)runs);
    return 0;
}
