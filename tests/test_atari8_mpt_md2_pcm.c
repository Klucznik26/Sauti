#include "../src/decoders/retro/atari8/atari8_mpt_md2_pcm.h"
#include "mpt_md2_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static size_t drain(Atari8MptPcm *s,int16_t pcm[128][2],size_t chunk)
{
    size_t total=0,n;Atari8MptResult r;
    do{CHECK(total+chunk<=128);r=atari8_mpt_pcm_read(s,pcm+total,chunk,&n);total+=n;}while(r==ATARI8_MPT_OK);
    CHECK(r==ATARI8_MPT_EOF);return total;
}
int main(void)
{
    uint8_t music[4096],bytes[8224],dac[256];size_t ms=mpt_md2_control_music(music),bs=mpt_md1_fixture_bank(bytes,2);
    Atari8Mpt module;Atari8MptBank bank;
    CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    for(unsigned i=0;i<256;++i)dac[i]=(uint8_t)(0x10|(i&15u));
    Atari8MptMd2Tables tables={NULL,NULL,dac,0,256};
    Atari8MptMd2PcmProfile profile={0xbcd,0xaff,false};
    const unsigned rates[]={8000,44100,192000};unsigned configs=0;uint64_t frames=0;
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned rate=0;rate<3;++rate)
    for(unsigned nonlinear=0;nonlinear<2;++nonlinear)for(unsigned warm=0;warm<2;++warm)for(unsigned refresh=0;refresh<2;++refresh){
        profile.refresh=refresh!=0;
        Atari8MptMd2Player s[2];Atari8MptPcm audio[2];
        for(unsigned j=0;j<2;++j){
            CHECK(atari8_mpt_md2_player_open(&s[j],&module,&bank,0,128)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_pcm_open(&audio[j],rates[rate],ntsc!=0,true,nonlinear!=0)==ATARI8_MPT_OK);
            if(warm){
                s[j].control.volume_ready=true;s[j].control.volume_level=7;
                memcpy(s[j].control.volume,dac+112,16);s[j].control.sampler.melody.fraction=0x80;
                s[j].control.sampler.melody.end_page=0xa7;s[j].control.sampler.drum.address=0xffff;
                s[j].control.sampler.drum.pages=0;s[j].control.sampler.drum.enabled=true;
            }
        }
        Atari8MptMd2Player before=s[0];Atari8MptPcm saved=audio[0];
        Atari8MptSamplerInitFrame out,guard;memset(&out,0xa5,sizeof out);guard=out;
        if(!warm){CHECK(atari8_mpt_md2_pcm_init(&s[0],&audio[0],NULL,&profile,0,&out)==ATARI8_MPT_UNSUPPORTED);
            CHECK(!memcmp(&s[0],&before,sizeof before)&&!memcmp(&audio[0],&saved,sizeof saved)&&!memcmp(&out,&guard,sizeof out));}
        CHECK(atari8_mpt_md2_pcm_init(&s[0],&audio[0],&tables,&profile,UINT64_MAX,&out)==ATARI8_MPT_LIMIT);
        CHECK(!memcmp(&s[0],&before,sizeof before)&&!memcmp(&audio[0],&saved,sizeof saved)&&!memcmp(&out,&guard,sizeof out));
        for(unsigned j=0;j<2;++j){
            CHECK(atari8_mpt_md2_pcm_init(&s[j],&audio[j],warm?NULL:&tables,&profile,13,&out)==ATARI8_MPT_OK);
            CHECK((refresh?out.end_cycle>90:out.end_cycle==90)&&s[j].control.sampler.melody.address==0xd11&&s[j].control.sampler.melody.fraction==(warm?0x80:0));
            CHECK(!s[j].control.sampler.drum.enabled&&!s[j].control.sampler.melody.step);
        }
        Atari8MptMd2TimedPair pair[2],pair_guard;memset(&pair_guard,0xa5,sizeof pair_guard);pair[0]=pair_guard;
        before=s[0];saved=audio[0];
        CHECK(atari8_mpt_md2_pcm_pair(&s[0],&audio[0],&profile,NULL,true,&pair[0])==ATARI8_MPT_BAD_FORMAT);
        CHECK(!memcmp(&s[0],&before,sizeof before)&&!memcmp(&audio[0],&saved,sizeof saved)&&!memcmp(&pair[0],&pair_guard,sizeof pair_guard));
        int16_t pcm[2][128][2];size_t n=drain(&audio[0],pcm[0],1),m=drain(&audio[1],pcm[1],17);
        CHECK(n==m&&!memcmp(pcm[0],pcm[1],n*sizeof pcm[0][0]));frames+=n;
        for(unsigned i=0;i<520;++i){
            if(i==2)for(unsigned j=0;j<2;++j){
                CHECK(atari8_mpt_md2_melody_trigger(&s[j].control.sampler.melody,0,256)==ATARI8_MPT_OK);
                CHECK(atari8_mpt_md2_drum_trigger(&s[j].control.sampler.drum,1)==ATARI8_MPT_OK);
            }
            /* After reaching the end page, the frozen melodic address can
             * read the next mapped sample; no false EOF or silent fallback. */
            for(unsigned j=0;j<2;++j)CHECK(atari8_mpt_md2_pcm_pair(&s[j],&audio[j],&profile,NULL,i!=519,&pair[j])==ATARI8_MPT_OK);
            CHECK(!memcmp(&pair[0],&pair[1],sizeof pair[0]));
            n=drain(&audio[0],pcm[0],1);m=drain(&audio[1],pcm[1],17);
            CHECK(n==m&&!memcmp(pcm[0],pcm[1],n*sizeof pcm[0][0]));frames+=n;
        }
        CHECK(!memcmp(&s[0],&s[1],sizeof s[0])&&!memcmp(&audio[0].core,&audio[1].core,sizeof audio[0].core)&&!memcmp(&audio[0].pcm,&audio[1].pcm,sizeof audio[0].pcm));
        /* Missing non-idle guest memory must not become the resident $18. */
        s[0].control.sampler.melody.address=0x1234;s[0].control.sampler.melody.step=0;
        before=s[0];saved=audio[0];pair[0]=pair_guard;
        CHECK(atari8_mpt_md2_pcm_pair(&s[0],&audio[0],&profile,NULL,true,&pair[0])==ATARI8_MPT_UNSUPPORTED);
        CHECK(!memcmp(&s[0],&before,sizeof before)&&!memcmp(&audio[0],&saved,sizeof saved)&&!memcmp(&pair[0],&pair_guard,sizeof pair_guard));
        const uint8_t guest[]={0x45,0x67};
        CHECK(atari8_mpt_md2_pcm_pair(&s[0],&audio[0],&profile,guest,true,&pair[0])==ATARI8_MPT_OK);
        (void)drain(&audio[0],pcm[0],17);
        /* First read mapped, only the second missing: no first-half commit. */
        s[0].control.sampler.melody.address=0x92fc;s[0].control.sampler.melody.step=0x200;
        s[0].control.sampler.melody.fraction=0;s[0].control.sampler.melody.end_page=0xa0;
        before=s[0];saved=audio[0];pair[0]=pair_guard;
        CHECK(atari8_mpt_md2_pcm_pair(&s[0],&audio[0],&profile,NULL,true,&pair[0])==ATARI8_MPT_UNSUPPORTED);
        CHECK(!memcmp(&s[0],&before,sizeof before)&&!memcmp(&audio[0],&saved,sizeof saved)&&!memcmp(&pair[0],&pair_guard,sizeof pair_guard));
        CHECK(atari8_mpt_md2_pcm_pair(&s[0],&audio[0],&profile,guest,true,&pair[0])==ATARI8_MPT_OK);
        CHECK(!pair[0].pair.melody[0].external&&pair[0].pair.melody[1].external);
        (void)drain(&audio[0],pcm[0],17);
        /* Fail after the complete sampler pair has been staged, when PCM
         * queue publication would overflow its output-frame counter. */
        uint64_t position=audio[0].position;audio[0].position=UINT64_MAX;
        before=s[0];saved=audio[0];pair[0]=pair_guard;
        CHECK(atari8_mpt_md2_pcm_pair(&s[0],&audio[0],&profile,guest,true,&pair[0])==ATARI8_MPT_LIMIT);
        CHECK(!memcmp(&s[0],&before,sizeof before)&&!memcmp(&audio[0],&saved,sizeof saved)&&!memcmp(&pair[0],&pair_guard,sizeof pair_guard));
        audio[0].position=position;
        audio[0].cycle=audio[0].end_cycle=UINT64_MAX-8;before=s[0];saved=audio[0];pair[0]=pair_guard;
        CHECK(atari8_mpt_md2_pcm_pair(&s[0],&audio[0],&profile,guest,true,&pair[0])==ATARI8_MPT_LIMIT);
        CHECK(!memcmp(&s[0],&before,sizeof before)&&!memcmp(&audio[0],&saved,sizeof saved)&&!memcmp(&pair[0],&pair_guard,sizeof pair_guard));
        ++configs;
    }
    printf("PASS: native MD2 INIT-to-pair PCM bridge: %u configurations, %llu frames; fresh/warm entry, idle/mapped/external reads, chunk invariance and atomic errors\n",configs,(unsigned long long)frames);return 0;
}
