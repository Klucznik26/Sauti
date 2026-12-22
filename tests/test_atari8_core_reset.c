/* Reset must produce the same complete snapshot from dirty storage.
 * Padding is part of copied native snapshots, not a POKEY register. */
#include "../src/decoders/retro/atari8/atari8_core.h"
#include <stdio.h>
#include <string.h>
int main(void)
{
    const unsigned fills[]={0,1,0x55,0xaa,0xfe,0xff};unsigned cases=0;
    for(unsigned ntsc=0;ntsc<2u;++ntsc)for(unsigned stereo=0;stereo<2u;++stereo)
    for(unsigned i=0;i<sizeof fills/sizeof fills[0];++i){
        Atari8Core a,b;memset(&a,fills[i],sizeof a);memset(&b,fills[(i+1u)%6u],sizeof b);
        atari8_core_reset(&a,ntsc!=0,stereo!=0);atari8_core_reset(&b,ntsc!=0,stereo!=0);
        if(memcmp(&a,&b,sizeof a)){
            fputs("FAIL: complete core reset depends on previous storage\n",stderr);return 1;
        }
        if(a.stereo!=(stereo!=0)||a.pokey[0].clock_hz!=(ntsc?1789773u:1773447u)||a.pokey[0].skctl!=3u||a.pokey[1].skctl!=3u)return 1;
        if(!atari8_core_write(&a,0xd200,7)||!atari8_core_write(&a,0xd201,0xaf))return 1;
        atari8_core_step(&a,997);atari8_core_reset(&a,ntsc!=0,stereo!=0);
        if(memcmp(&a,&b,sizeof a)){fputs("FAIL: reset after playback changed snapshot\n",stderr);return 1;}
        ++cases;
    }
    printf("PASS: deterministic whole core reset: %u dirty-storage PAL/NTSC mono/stereo cases\n",cases);return 0;
}
