/* Scalar bus oracle for refreshed MD1 interventions. No clock kernel/CPU
 * oracle inside this reference: count slots, RDY reads and WSYNC writes. */
#include "../src/decoders/retro/atari8/atari8_mpt_md1_clock.h"
#include "mpt_md1_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
typedef struct {uint64_t at,start,release;} Bus;
static void cycles(Bus *b,unsigned n,bool read)
{
    while(n--){
        for(;;){unsigned h=(unsigned)(b->at%114u);
            if((read&&b->at>=b->start&&b->at<b->release)||
                (h>=25u&&h<=57u&&(h-25u)%4u==0)){++b->at;continue;}
            break;
        }
        ++b->at;
    }
}
static void window(Bus *b,uint64_t end)
{
    uint64_t slot=end-1u,base=slot-slot%114u;
    b->start=end+1u;b->release=base+105u+(slot%114u>=104u?114u:0u);
}
static void sync_store(Bus *b)
{cycles(b,3,true);cycles(b,1,false);window(b,b->at);}
static void dac(Bus *b){cycles(b,4,true);cycles(b,1,false);}
static uint64_t j7(uint64_t at,bool d8,bool fresh)
{
    Bus b={at,0,0};cycles(&b,(d8?41u:47u)-(fresh?0u:7u)-4u,true);
    sync_store(&b);if(d8)sync_store(&b);dac(&b);return b.at;
}
static Atari8MptResult resume(Atari8MptMd1Clock *c,const Atari8MptMd1 *s,
    uint64_t at,Atari8MptMd1HalfChange action,unsigned point,const uint8_t *guest)
{
    if(point==0)return atari8_mpt_md1_clock_resume_half(c,s,at,action,guest);
    if(point==1)return atari8_mpt_md1_clock_resume_loaded(c,s,at,action);
    if(point==2)return atari8_mpt_md1_clock_resume_prepared(c,s,at,action);
    return atari8_mpt_md1_clock_resume_sync(c,s,at,action,
        point==3?ATARI8_MD1_SYNC_AFTER_PATCH:ATARI8_MD1_SYNC_BEFORE_DAC);
}
int main(void)
{
    uint8_t music[4096],bytes[8224];Atari8Mpt module;Atari8MptBank bank;
    size_t ms=mpt_md1_fixture_music(music),bs=mpt_md1_fixture_bank(bytes,2);
    CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
    const unsigned positions[]={0,255,511};unsigned cases=0;
    for(unsigned d8=0;d8<2;++d8){
        CHECK(atari8_mpt_bank_parse(bytes,bs,d8?ATARI8_MPT_D8:ATARI8_MPT_D15,&bank)==ATARI8_MPT_OK);
        for(unsigned point=0;point<5;++point)for(unsigned p=0;p<3;++p)
        for(unsigned phase=0;phase<116;++phase)for(unsigned action=0;action<4;++action){
            Atari8MptMd1 s;Atari8MptMd1Clock c;Atari8MptMd1TimedFrame out;
            CHECK(atari8_mpt_md1_open(&s,&module,&bank)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md1_trigger(&s,2,2)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md1_clock_open_timed(&c,&s,0,true)==ATARI8_MPT_OK);
            for(unsigned i=0;i<positions[p]*2u+1u;++i)CHECK(atari8_mpt_md1_clock_next(&c,&s,&out)==ATARI8_MPT_OK);
            unsigned elapsed=point==0?0u:point==1?5u:point==2?7u:point==3?(d8?11u:13u):(d8?113u:17u);
            uint64_t checkpoint=out.cycle+elapsed;
            uint64_t entry=phase<114?checkpoint+(phase+114u-checkpoint%114u)%114u+228u:checkpoint+phase-114u;
            uint8_t packed=bank.samples[1].data[positions[p]],guest=0xab;
            Atari8MptMd1HalfChange change=ATARI8_MD1_HALF_KEEP;
            if(action==1){CHECK(atari8_mpt_md1_cancel(&s)==ATARI8_MPT_OK);change=ATARI8_MD1_HALF_CANCEL;}
            if(action>=2){CHECK(atari8_mpt_md1_trigger(&s,action==2?1u:0u,1)==ATARI8_MPT_OK);change=ATARI8_MD1_HALF_TRIGGER;
                if(!point)packed=action==2?bank.samples[0].data[(uint8_t)positions[p]]:guest;}
            Atari8MptMd1Clock saved=c;Atari8MptMd1 before=s;
            CHECK(resume(&c,&s,UINT64_MAX,change,point,&guest)==ATARI8_MPT_LIMIT);
            CHECK(!memcmp(&c,&saved,sizeof c)&&!memcmp(&s,&before,sizeof s));
            Bus b={entry,0,0};
            if(point<3){cycles(&b,(d8?11u:17u)-elapsed-4u,true);sync_store(&b);if(d8)sync_store(&b);dac(&b);}
            else{if(point==4||d8)window(&b,checkpoint);if(point==3)sync_store(&b);dac(&b);}
            CHECK(resume(&c,&s,entry,change,point,&guest)==ATARI8_MPT_OK&&c.refresh);
            CHECK(c.next_cycle==b.at);
            CHECK(atari8_mpt_md1_clock_next(&c,&s,&out)==ATARI8_MPT_OK);
            CHECK(out.cycle==b.at&&out.write.address==0xd205&&out.write.value==(uint8_t)(packed|0x10u));
            bool page=(uint8_t)positions[p]==255u;
            if(s.active){
                cycles(&b,page?18u:5u,true);uint64_t boundary;
                CHECK(atari8_mpt_md1_clock_boundary(&c,&s,&boundary)==ATARI8_MPT_OK&&boundary==b.at);
                uint64_t first=j7(b.at,d8!=0,action>=2||!s.position);
                CHECK(c.next_cycle==first);
                CHECK(c.finish_cycle==first+(c.remaining-1u)*c.period+27u-(first%114u-109u));
            }else{
                bool direct=action<2?positions[p]==511u:action==2;
                cycles(&b,direct?27u:page?31u:18u,true);
                CHECK(!c.remaining&&c.finish_cycle==b.at);
            }
            ++cases;
        }
    }
    /* The other two checkpoints: after the lower STA and at J7 entry.
     * Their pointer tails are CPU clocks, not already elapsed master time. */
    for(unsigned d8=0;d8<2;++d8){
        CHECK(atari8_mpt_bank_parse(bytes,bs,d8?ATARI8_MPT_D8:ATARI8_MPT_D15,&bank)==ATARI8_MPT_OK);
        for(unsigned point=0;point<2;++point)for(unsigned p=0;p<3;++p)
        for(unsigned phase=0;phase<116;++phase)for(unsigned action=0;action<4;++action){
            Atari8MptMd1 s;Atari8MptMd1Clock c;Atari8MptMd1TimedFrame out;
            CHECK(atari8_mpt_md1_open(&s,&module,&bank)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md1_trigger(&s,2,2)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md1_clock_open_timed(&c,&s,0,true)==ATARI8_MPT_OK);
            for(unsigned i=0;i<positions[p]*2u+2u;++i)CHECK(atari8_mpt_md1_clock_next(&c,&s,&out)==ATARI8_MPT_OK);
            bool page=(uint8_t)positions[p]==255u;
            Bus old={out.cycle,0,0};if(point)cycles(&old,page?18u:5u,true);
            uint64_t checkpoint=1234;
            Atari8MptResult br=point?atari8_mpt_md1_clock_boundary(&c,&s,&checkpoint):
                atari8_mpt_md1_clock_byte_boundary(&c,&s,&checkpoint);
            if(point&&p==2){CHECK(br==ATARI8_MPT_EOF&&checkpoint==1234);continue;}
            CHECK(br==ATARI8_MPT_OK&&checkpoint==old.at);
            uint64_t entry=phase<114?checkpoint+(phase+114u-checkpoint%114u)%114u+228u:checkpoint+phase-114u;
            Atari8MptMd1HalfChange change=ATARI8_MD1_HALF_KEEP;
            if(action==1){CHECK(atari8_mpt_md1_cancel(&s)==ATARI8_MPT_OK);change=ATARI8_MD1_HALF_CANCEL;}
            if(action>=2){CHECK(atari8_mpt_md1_trigger(&s,action==2?1u:0u,1)==ATARI8_MPT_OK);change=ATARI8_MD1_HALF_TRIGGER;}
            Atari8MptMd1Clock saved=c;Atari8MptMd1 before=s;
            CHECK((point?atari8_mpt_md1_clock_resume(&c,&s,UINT64_MAX):
                atari8_mpt_md1_clock_resume_byte(&c,&s,UINT64_MAX,change))==ATARI8_MPT_LIMIT);
            CHECK(!memcmp(&c,&saved,sizeof c)&&!memcmp(&s,&before,sizeof s));
            CHECK((point?atari8_mpt_md1_clock_resume(&c,&s,entry):
                atari8_mpt_md1_clock_resume_byte(&c,&s,entry,change))==ATARI8_MPT_OK&&c.refresh);
            Bus b={entry,0,0};bool direct=!point&&(action<2?p==2:action==2&&page);
            if(direct)cycles(&b,27,true);
            else{
                if(!point)cycles(&b,page?18u:5u,true);
                if(!s.active)cycles(&b,13,true);
            }
            if(s.active){
                uint64_t first=j7(b.at,d8!=0,action>=2||!s.position);
                CHECK(c.next_cycle==first);
                CHECK(c.finish_cycle==first+(c.remaining-1u)*c.period+27u-(first%114u-109u));
                uint8_t level=bank.samples[s.sample].data[s.position]>>4;unsigned ch=s.channel;
                CHECK(atari8_mpt_md1_clock_next(&c,&s,&out)==ATARI8_MPT_OK);
                CHECK(out.cycle==first&&out.write.address==0xd201+2*ch&&out.write.value==(uint8_t)(level|0x10u));
            }else{
                CHECK(!c.remaining&&c.finish_cycle==b.at);
                Atari8MptMd1TimedFrame guard;memset(&guard,0xa5,sizeof guard);out=guard;saved=c;before=s;
                CHECK(atari8_mpt_md1_clock_next(&c,&s,&out)==ATARI8_MPT_EOF);
                CHECK(!memcmp(&out,&guard,sizeof out)&&!memcmp(&c,&saved,sizeof c)&&!memcmp(&s,&before,sizeof s));
            }
            ++cases;
        }
    }
    printf("PASS: refreshed MD1 all-seven-checkpoint resumes: %u scalar bus cases, all entry phases plus zero/one delay, keep/cancel/retrigger/empty, Y=255/final byte, tail RTS and atomic overflow\n",cases);
    return 0;
}
