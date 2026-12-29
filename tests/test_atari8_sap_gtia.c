#include "../src/decoders/retro/atari8/atari8_sap_stream.h"
#include "sap_gtia_fixture.h"
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)

/* Independently integrated held speaker levels. Includes the write's
 * entire bus cycle at the OLD level, all GTIA mirrors, ignored low bits,
 * both PCM scales and isolation from the plain non-SAP machine profile. */
static void bus_timing(void)
{
    unsigned cases=0;
    for (unsigned tone=0;tone<3;++tone)
    for (unsigned profile=0;profile<4;++profile)
    for (unsigned analog=0;analog<2;++analog)
    for (unsigned stereo=0;stereo<2;++stereo)
    for (unsigned ntsc=0;ntsc<2;++ntsc) {
        Atari8Machine m; Atari8Pcm expected;
        CHECK(atari8_machine_init(&m,ntsc,stereo,48000,false,NULL,NULL));
        m.sap_host_scheduled=(profile&1)!=0; m.sap_continuous=(profile&2)!=0;
        m.nonlinear_mix=analog!=0; expected=m.pcm;
        for (unsigned ch=0;ch<(stereo?2u:1u);++ch)
            for (unsigned voice=0;voice<tone*2u;++voice)
                CHECK(atari8_core_write(&m.core,(uint16_t)(0xd201u+16u*ch+2u*voice),0x1f));
        unsigned char latch=8; uint64_t writes=0,edges=0;
        for (unsigned cycle=0;cycle<1800;++cycle) {
            bool on=profile && !(latch&8u);
            unsigned wide_level=atari8_pokey_curve[tone*30u]+(on?8738u:0u);
            unsigned linear_level=tone*30u+(on?8u:0u);
            int32_t wide[2]={(int32_t)wide_level,0};
            uint8_t linear[2]={(uint8_t)(linear_level>60u?60u:linear_level),0};
            if (stereo) { wide[1]=wide[0]; linear[1]=linear[0]; }
            int16_t frame[2]={0};
            (void)(analog ? atari8_pcm_feed_s32(&expected,wide,frame) :
                           atari8_pcm_feed(&expected,linear,frame));
            /* bus writes advance one clock; avoid refresh slots in the
             * scheduled profile so the expected bus time is explicit. */
            unsigned h=cycle%114u;
            if (cycle%7u==0 && !(h>=25u && h<=57u && (h-25u)%4u==0)) {
                uint8_t value=(uint8_t)((cycle/7u)&15u);
                uint16_t address=(uint16_t)(0xd01fu+32u*((cycle/7u)%8u));
                m.cpu.write(m.cpu.bus,address,value);
                if (profile) { ++writes; edges+=((latch^value)&8u)!=0; }
                latch=value;
            } else CHECK(atari8_machine_idle(&m,1)==ATARI8_MACHINE_OK);
            CHECK(m.master_cycles==cycle+1u && m.status==ATARI8_MACHINE_OK);
            CHECK(m.pcm.phase==expected.phase && m.pcm.area[0]==expected.area[0] &&
                  m.pcm.area[1]==expected.area[1]);
        }
        CHECK(m.sap_consol_writes==writes && m.sap_consol_edges==edges);
        ++cases;
    }
    printf("PASS: GTIA bus timing: %u configurations, 172800 clocks\n",cases);
}

static void last_frame(void *context,const int16_t frame[2])
{
    memcpy(context,frame,2*sizeof(*frame));
}

/* A steady full-scale primary chip and a silent secondary chip should
 * pass the same GTIA step once their DC blockers have settled. */
static void speaker_headroom(void)
{
    Atari8Machine m;
    int16_t pcm[2]={0};
    CHECK(atari8_machine_init(&m,false,true,48000,true,last_frame,pcm));
    m.sap_host_scheduled=true;
    m.nonlinear_mix=true;
    for (unsigned v=0;v<4;++v)
        CHECK(atari8_core_write(&m.core,(uint16_t)(0xd201u+2u*v),0x1f));
    CHECK(atari8_machine_idle(&m,200000)==ATARI8_MACHINE_OK);
    CHECK(pcm[0]==0 && pcm[1]==0);
    m.cpu.write(m.cpu.bus,0xd01f,0);
    CHECK(atari8_machine_idle(&m,100)==ATARI8_MACHINE_OK);
    CHECK(pcm[0]>4000 && abs(pcm[0]-pcm[1])<=1);
    CHECK(atari8_machine_idle(&m,200000)==ATARI8_MACHINE_OK);
    m.cpu.write(m.cpu.bus,0xd03f,8);
    CHECK(atari8_machine_idle(&m,100)==ATARI8_MACHINE_OK);
    CHECK(pcm[0]<-4000 && abs(pcm[0]-pcm[1])<=1);
    puts("PASS: GTIA rising and falling PCM steps at full and zero POKEY volume");
}

static void stream_cases(const char *directory)
{
    unsigned cases=0;
    const unsigned rates[]={8000,44100,48000,192000};
    for (unsigned type=0;type<2;++type)
    for (unsigned stereo=0;stereo<2;++stereo)
    for (unsigned ntsc=0;ntsc<2;++ntsc)
    for (unsigned sound=0;sound<2;++sound) {
        uint8_t data[512]; char kind=type?'C':'B';
        size_t size=sap_gtia_fixture(data,kind,stereo,ntsc,sound); CHECK(size);
        if (directory) {
            char path[1024];
            CHECK(snprintf(path,sizeof(path),"%s/%c-%u-%u-%u.sap",directory,kind,stereo,ntsc,sound)>0);
            FILE *f=fopen(path,"wb"); CHECK(f);
            CHECK(fwrite(data,1,size,f)==size && fclose(f)==0);
        }
        for (unsigned rate=0;rate<4;++rate) {
            Atari8SapStream *s=NULL;
            int16_t (*pcm)[2]=calloc(rates[rate]*80u/1000u+1u,sizeof(*pcm));
            int16_t replay[97][2]; size_t got=0,total=0; unsigned nonzero=0;
            CHECK(pcm && atari8_sap_stream_open(&s,data,size,-1,rates[rate],true,false)==ATARI8_SAPB_OK);
            uint64_t length=0; CHECK(atari8_sap_stream_length(s,&length) && length==rates[rate]*80u/1000u);
            CHECK(atari8_sap_stream_info(s)->selected_song==1);
            Atari8SapbResult result;
            do {
                result=atari8_sap_stream_read(s,pcm+total,97,&got); total+=got;
                CHECK(result==ATARI8_SAPB_OK || result==ATARI8_SAPB_EOF);
            } while (result!=ATARI8_SAPB_EOF);
            CHECK(total==length);
            for (size_t i=0;i<total;++i) {
                nonzero+=pcm[i][0]!=0;
                CHECK(pcm[i][1]==(stereo?pcm[i][0]:0));
            }
            CHECK(sound ? nonzero>total/2u : nonzero==0);
            const uint64_t positions[]={0,17,length/2,length-1,length};
            for (unsigned i=0;i<5;++i) {
                CHECK(atari8_sap_stream_seek(s,positions[i])==ATARI8_SAPB_OK);
                result=atari8_sap_stream_read(s,replay,97,&got);
                CHECK(got==(length-positions[i]<97u ? length-positions[i] : 97u));
                CHECK(result==ATARI8_SAPB_OK || result==ATARI8_SAPB_EOF);
                CHECK(!memcmp(replay,pcm+positions[i],got*sizeof(*pcm)));
            }
            CHECK(atari8_sap_stream_reset(s)==ATARI8_SAPB_OK);
            CHECK(atari8_sap_stream_read(s,replay,97,&got)==ATARI8_SAPB_OK && got==97);
            CHECK(!memcmp(replay,pcm,got*sizeof(*pcm)));
            atari8_sap_stream_close(s); free(pcm); ++cases;
        }
    }
    printf("PASS: SAP-B/C GTIA PCM, negative controls, EOF, seek/reset: %u configurations\n",cases);
}
int main(int argc,char **argv)
{
    CHECK(argc<=2); bus_timing(); speaker_headroom(); stream_cases(argc==2 ? argv[1] : NULL); return 0;
}
