#include "../src/decoders/retro/atari8/atari8_mpt_md2_sampler.h"
#include "../src/decoders/retro/atari8/atari8_cpu_clock.h"
#include "mpt_md1_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
static void split_pairs(const Atari8Mpt *module,const Atari8MptBank *bank)
{
    const uint64_t delays[]={0,1,227,1140};const uint8_t external=0xbc;
    uint8_t volume[16],changed[16];for(unsigned i=0;i<16;i++){volume[i]=(uint8_t)(0x10u|i);changed[i]=(uint8_t)(0x10u|(15u-i));}
    unsigned cases=0;
    for(unsigned ntsc=0;ntsc<2;ntsc++)for(unsigned phase=0;phase<4;phase++)
        for(unsigned melody=0;melody<3;melody++)for(unsigned drum=0;drum<4;drum++)for(unsigned d=0;d<4;d++)for(unsigned refresh=0;refresh<2;refresh++){
            Atari8MptMd2Sampler s;CHECK(atari8_mpt_md2_sampler_open(&s,module,bank)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md2_melody_trigger(&s.melody,0,128)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md2_drum_trigger(&s.drum,0)==ATARI8_MPT_OK);
            s.drum.address=0x90ff;s.drum.pages=1;
            Atari8MptMd2Sampler original=s;
            Atari8MptMd2PairTiming timing={phase*113u,0x32e5,0x332d,0x3000,ntsc!=0,true,refresh!=0};
            Atari8MptMd2TimedHalf first,last,guard;memset(&guard,0xa5,sizeof guard);
            Atari8MptMd2PairBoundary boundary;
            CHECK(atari8_mpt_md2_sampler_begin(&s,volume,&external,&timing,&boundary,&first)==ATARI8_MPT_OK);
            CHECK(boundary.pending && boundary.cycle==first.next_cycle);
            CHECK(!memcmp(&s.drum,&original.drum,sizeof s.drum));
            CHECK(first.write_count==2 && first.writes[0].address==0xd207 && first.writes[1].address==0xd205);
            CHECK(first.drum.write_upper && !first.drum.write_lower && !first.drum.ended);
            if(melody)CHECK(atari8_mpt_md2_melody_trigger(&s.melody,melody==1?31u:1u,384)==ATARI8_MPT_OK);
            if(drum==1 || drum==2)CHECK(atari8_mpt_md2_drum_trigger(&s.drum,drum==1?1u:31u)==ATARI8_MPT_OK);
            if(drum==3){s.drum.enabled=false;s.drum.address=0xffff;s.drum.pages=0;}
            Atari8MptMd2Sampler expected=s,saved=s;Atari8MptMd2PairBoundary kept=boundary;
            Atari8MptMd2DrumFrame expected_drum;Atari8MptMd2MelodyFrame expected_melody;
            CHECK(atari8_mpt_md2_drum_next(&expected.drum,&expected_drum)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md2_melody_next(&expected.melody,changed,&external,&expected_melody)==ATARI8_MPT_OK);
            timing.entry_cycle=first.next_cycle-1u;last=guard;
            CHECK(atari8_mpt_md2_sampler_resume(&s,changed,&external,&timing,&boundary,&last)==ATARI8_MPT_BAD_FORMAT);
            CHECK(!memcmp(&s,&saved,sizeof s)&&!memcmp(&boundary,&kept,sizeof boundary)&&!memcmp(&last,&guard,sizeof last));
            timing.entry_cycle=first.next_cycle;
            for(unsigned invalid=0;invalid<4;invalid++) {
                Atari8MptMd2PairTiming wrong=timing;
                if(invalid==0)++wrong.pair_address;
                else if(invalid==1)++wrong.melody_address;
                else if(invalid==2)wrong.ntsc=!wrong.ntsc;
                else wrong.refresh=!wrong.refresh;
                CHECK(atari8_mpt_md2_sampler_resume(&s,changed,&external,&wrong,&boundary,&last)==ATARI8_MPT_BAD_FORMAT);
                CHECK(!memcmp(&s,&saved,sizeof s)&&!memcmp(&boundary,&kept,sizeof boundary)&&!memcmp(&last,&guard,sizeof last));
            }
            timing.entry_cycle=UINT64_MAX;
            CHECK(atari8_mpt_md2_sampler_resume(&s,changed,&external,&timing,&boundary,&last)==ATARI8_MPT_LIMIT);
            CHECK(!memcmp(&s,&saved,sizeof s)&&!memcmp(&boundary,&kept,sizeof boundary)&&!memcmp(&last,&guard,sizeof last));
            timing.entry_cycle=first.next_cycle+delays[d];timing.volume_address=0x30ff;timing.repeat=(phase&1u)!=0;
            if(melody==1){
                CHECK(atari8_mpt_md2_sampler_resume(&s,changed,NULL,&timing,&boundary,&last)==ATARI8_MPT_UNSUPPORTED);
                CHECK(!memcmp(&s,&saved,sizeof s)&&!memcmp(&boundary,&kept,sizeof boundary)&&!memcmp(&last,&guard,sizeof last));
            }
            CHECK(atari8_mpt_md2_sampler_resume(&s,changed,&external,&timing,&boundary,&last)==ATARI8_MPT_OK);
            CHECK(!boundary.pending && !memcmp(&s,&expected,sizeof s));
            CHECK(last.write_count==1u+(unsigned)expected_drum.write_lower);
            CHECK(last.writes[last.write_count-1u].address==0xd205 && last.writes[last.write_count-1u].value==expected_melody.value);
            if(expected_drum.write_lower)CHECK(last.writes[0].address==0xd207 && last.writes[0].value==expected_drum.lower);
            CHECK(last.cycles[0]>timing.entry_cycle && last.next_cycle>last.cycles[last.write_count-1u]);
            saved=s;kept=boundary;last=guard;
            CHECK(atari8_mpt_md2_sampler_resume(&s,changed,&external,&timing,&boundary,&last)==ATARI8_MPT_BAD_FORMAT);
            CHECK(!memcmp(&s,&saved,sizeof s)&&!memcmp(&boundary,&kept,sizeof boundary)&&!memcmp(&last,&guard,sizeof last));
            ++cases;
        }
    {
        Atari8MptMd2Sampler s;CHECK(atari8_mpt_md2_sampler_open(&s,module,bank)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md2_melody_trigger(&s.melody,1,256)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md2_drum_trigger(&s.drum,0)==ATARI8_MPT_OK);
        s.melody.address=0x92ff;s.drum.address=0x90ff;s.drum.pages=1;
        Atari8MptMd2Sampler saved=s;
        Atari8MptMd2PairTiming timing={0,0x3200,0x3248,0x3000,false,true,false};
        Atari8MptMd2TimedPair pair,guard;memset(&guard,0xa5,sizeof guard);pair=guard;
        CHECK(atari8_mpt_md2_sampler_next_timed(&s,volume,NULL,&timing,&pair)==ATARI8_MPT_UNSUPPORTED);
        CHECK(!memcmp(&s,&saved,sizeof s)&&!memcmp(&pair,&guard,sizeof pair));
        Atari8MptMd2PairBoundary boundary;Atari8MptMd2TimedHalf first,last,halfguard;
        memset(&halfguard,0xa5,sizeof halfguard);last=halfguard;
        CHECK(atari8_mpt_md2_sampler_begin(&s,volume,NULL,&timing,&boundary,&first)==ATARI8_MPT_OK && first.melody.stopped);
        CHECK(s.drum.address==0x90ff&&s.drum.pages==1&&s.melody.address==0x9300);
        saved=s;Atari8MptMd2PairBoundary kept=boundary;timing.entry_cycle=first.next_cycle;
        CHECK(atari8_mpt_md2_sampler_resume(&s,volume,NULL,&timing,&boundary,&last)==ATARI8_MPT_UNSUPPORTED);
        CHECK(!memcmp(&s,&saved,sizeof s)&&!memcmp(&boundary,&kept,sizeof boundary)&&!memcmp(&last,&halfguard,sizeof last));
        CHECK(atari8_mpt_md2_sampler_resume(&s,volume,&external,&timing,&boundary,&last)==ATARI8_MPT_OK);
        CHECK(last.melody.external&&last.drum.ended&&last.write_count==1&&!boundary.pending);
    }
    printf("PASS: MD2 split pairs: %u interventions, retrigger/empty/volume/delay, retained drum cursor, atomic retry and single consumption\n",cases);
}
int main(void)
{
    uint8_t music[4096],bytes[8224],volume[16]; size_t size=mpt_md1_fixture_music(music);
    Atari8Mpt module; Atari8MptBank bank; Atari8MptMd2Sampler s;
    CHECK(atari8_mpt_parse(music,size,ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK);
    size_t bs=mpt_md1_fixture_bank(bytes,2);
    CHECK(atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md2_sampler_open(&s,&module,&bank)==ATARI8_MPT_OK);
    for (unsigned j=0;j<16;++j) volume[j]=(uint8_t)(0x10u|j);
    Atari8MptMd2SamplerFrame f,guard; memset(&guard,0xa5,sizeof guard); f=guard;
    Atari8MptMd2Sampler saved=s;
    CHECK(atari8_mpt_md2_sampler_next(&s,volume,NULL,&f)==ATARI8_MPT_UNSUPPORTED && !memcmp(&s,&saved,sizeof s) && !memcmp(&f,&guard,sizeof f));
    CHECK(atari8_mpt_md2_melody_trigger(&s.melody,1,128)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md2_drum_trigger(&s.drum,0)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md2_sampler_next(&s,volume,NULL,&f)==ATARI8_MPT_OK && f.write_count==4);
    const uint16_t addresses[]={0xd207,0xd205,0xd207,0xd205};
    const uint8_t values[]={0x10,0x1d,0x10,0x14};
    for (unsigned j=0;j<4;++j) CHECK(f.writes[j].address==addresses[j] && f.writes[j].value==values[j]);
    CHECK(s.melody.address==0x9101 && s.melody.fraction==0 && s.drum.address==0x9001);
    s.drum.address=0x90ff; s.drum.pages=1; s.drum.enabled=true;
    s.melody.address=0x92ff; s.melody.fraction=0; s.melody.step=256;
    saved=s; f=guard;
    CHECK(atari8_mpt_md2_sampler_next(&s,volume,NULL,&f)==ATARI8_MPT_UNSUPPORTED && !memcmp(&s,&saved,sizeof s) && !memcmp(&f,&guard,sizeof f));
    const uint8_t external[]={0,0xbc};
    CHECK(atari8_mpt_md2_sampler_next(&s,volume,external,&f)==ATARI8_MPT_OK && f.write_count==3);
    CHECK(f.writes[0].address==0xd207 && f.writes[0].value==0x1d);
    CHECK(f.writes[1].address==0xd205 && f.writes[1].value==0x93 && f.melody[0].stopped);
    CHECK(f.writes[2].address==0xd205 && f.writes[2].value==0x1b && f.melody[1].external);
    CHECK(f.drum.ended && !s.drum.enabled && s.drum.address==0x9100 && !s.melody.step);
    CHECK(atari8_mpt_md2_melody_trigger(&s.melody,31,65535)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md2_drum_trigger(&s.drum,31)==ATARI8_MPT_OK);
    const uint8_t empty[]={0xab,0xcd};
    CHECK(atari8_mpt_md2_sampler_next(&s,volume,empty,&f)==ATARI8_MPT_OK && f.write_count==2);
    CHECK(f.writes[0].address==0xd205 && f.writes[0].value==0x1a && f.writes[1].address==0xd205 && f.writes[1].value==0x1c);
    unsigned timed_cases=0,stretched_mismatches=0;
    for (unsigned ntsc=0;ntsc<2;ntsc++) for(unsigned phase=0;phase<238;phase++)
        for(unsigned path=0;path<4;path++) for(unsigned refresh=0;refresh<2;refresh++) {
            CHECK(atari8_mpt_md2_sampler_open(&s,&module,&bank)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md2_melody_trigger(&s.melody,0,0x180)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md2_drum_trigger(&s.drum,0)==ATARI8_MPT_OK);
            s.drum.address=(uint16_t)(path ? 0x90ffu : 0x9001u);
            s.drum.pages=path==1?2u:1u;s.drum.enabled=path!=3;
            if(path==2){s.melody.address=0x90ff;s.melody.step=0x100;s.melody.end_page=0x91;}
            Atari8MptMd2Sampler expected=s;
            CHECK(atari8_mpt_md2_sampler_next(&expected,volume,empty,&f)==ATARI8_MPT_OK);
            uint64_t entry=phase<228u?phase:(ntsc?262u:312u)*114u-10u+(phase-228u);
            Atari8MptMd2PairTiming timing={entry,0x32e5,0x33f1,0x30ff,ntsc!=0,(phase&1u)!=0,refresh!=0};
            Atari8MptMd2Sampler raw=s;
            Atari8MptMd2TimedPair timed,guarded;memset(&guarded,0xa5,sizeof guarded);timed=guarded;
            CHECK(atari8_mpt_md2_sampler_next_timed(&s,volume,empty,&timing,&timed)==ATARI8_MPT_OK);
            CHECK(!memcmp(&s,&expected,sizeof s) && timed.pair.write_count==f.write_count);
            for(unsigned k=0;k<f.write_count;k++){
                CHECK(timed.pair.writes[k].address==f.writes[k].address && timed.pair.writes[k].value==f.writes[k].value);
                CHECK(timed.cycles[k]>timing.entry_cycle && timed.cycles[k]<timed.next_cycle);
                if(k)CHECK(timed.cycles[k]>timed.cycles[k-1]);
            }
            CHECK(timed.next_cycle>entry && timed.next_cycle<entry+1024u);
            if(refresh){
                Atari8MptMd2PairTiming raw_time=timing;raw_time.refresh=false;
                Atari8MptMd2TimedPair raw_frame;
                CHECK(atari8_mpt_md2_sampler_next_timed(&raw,volume,empty,&raw_time,&raw_frame)==ATARI8_MPT_OK);
                CHECK(!memcmp(&s,&raw,sizeof raw));
                /* Stretching timestamps after a raw VCOUNT loop cannot
                 * replace polling at the actual refreshed bus-read edges. */
                uint64_t stretched=entry+sauti_atari8_cpu_clocks((uint32_t)(entry%114u),(uint32_t)(raw_frame.next_cycle-entry));
                stretched_mismatches+=stretched!=timed.next_cycle;
            }
            saved=s;timing.entry_cycle=UINT64_MAX;timed=guarded;
            CHECK(atari8_mpt_md2_sampler_next_timed(&s,volume,empty,&timing,&timed)==ATARI8_MPT_LIMIT);
            CHECK(!memcmp(&s,&saved,sizeof s) && !memcmp(&timed,&guarded,sizeof timed));
            ++timed_cases;
        }
    CHECK(atari8_mpt_md2_melody_trigger(&s.melody,31,0)==ATARI8_MPT_OK);
    saved=s;Atari8MptMd2TimedPair timed,guarded;memset(&guarded,0xa5,sizeof guarded);timed=guarded;
    Atari8MptMd2PairTiming timing={0,0x3200,0x3248,0x3000,false,true,false};
    CHECK(atari8_mpt_md2_sampler_next_timed(&s,volume,NULL,&timing,&timed)==ATARI8_MPT_UNSUPPORTED);
    CHECK(!memcmp(&s,&saved,sizeof s) && !memcmp(&timed,&guarded,sizeof timed));
    CHECK(stretched_mismatches);
    printf("PASS: MD2 timed pairs: %u raw/refreshed PAL/NTSC phases, %u raw-stretch counterexamples, ordinary-step equality, write order, overflow/missing RAM rollback\n",timed_cases,stretched_mismatches);
    split_pairs(&module,&bank);
    s.drum.bank=NULL; saved=s; f=guard;
    CHECK(atari8_mpt_md2_sampler_next(&s,volume,empty,&f)==ATARI8_MPT_BAD_FORMAT && !memcmp(&s,&saved,sizeof s) && !memcmp(&f,&guard,sizeof f));
    puts("PASS: MD2 combined byte pair: ordered DAC writes, both voices/end/empty, second-step failure rolls back both voices and output");
    return 0;
}
