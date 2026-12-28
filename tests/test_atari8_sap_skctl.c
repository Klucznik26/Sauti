#include "../src/decoders/retro/atari8/atari8_sap_stream.h"
#include "sap_skctl_fixture.h"
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static int16_t pcm[2][24000][2];
static void streams(const char *directory)
{
    const unsigned rates[]={8000,44100,192000};unsigned cases=0;
    for(unsigned type=0;type<2;++type)for(unsigned stereo=0;stereo<2;++stereo)
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned location=1;location<=3;++location)
    for(unsigned rate=0;rate<3;++rate){
        size_t expected=(size_t)rates[rate]*120u/1000u;
        for(unsigned serial=0;serial<2;++serial){
            uint8_t data[512];size_t size=sap_skctl_fixture(data,type?'C':'B',stereo!=0,ntsc!=0,location,serial!=0);
            CHECK(size);
            if(directory&&rate==0){char path[1024];CHECK(snprintf(path,sizeof path,"%s/%c-%u-%u-%u-%u.sap",directory,type?'C':'B',stereo,ntsc,location,serial)>0);
                FILE *f=fopen(path,"wb");CHECK(f&&fwrite(data,1,size,f)==size&&!fclose(f));}
            Atari8SapStream *stream=NULL;
            CHECK(atari8_sap_stream_open(&stream,data,size,-1,rates[rate],true,false)==ATARI8_SAPB_OK);
            memset(data,0,sizeof data);uint64_t length=0;
            CHECK(atari8_sap_stream_length(stream,&length)&&length==expected);
            size_t total=0,n;
            while(total<expected){size_t want=expected-total;if(want>257)want=257;
                Atari8SapbResult r=atari8_sap_stream_read(stream,pcm[serial]+total,want,&n);
                CHECK((r==ATARI8_SAPB_OK||r==ATARI8_SAPB_EOF)&&n==want);total+=n;}
            int16_t tail[37][2];
            CHECK(atari8_sap_stream_read(stream,tail,1,&n)==ATARI8_SAPB_EOF&&!n);
            const size_t targets[]={0,1,expected/2,expected-37};
            for(unsigned k=0;k<4;++k){CHECK(atari8_sap_stream_seek(stream,targets[k])==ATARI8_SAPB_OK);
                CHECK(atari8_sap_stream_read(stream,tail,37,&n)==ATARI8_SAPB_OK&&n==37);
                CHECK(!memcmp(tail,pcm[serial]+targets[k],sizeof tail));}
            CHECK(atari8_sap_stream_seek(stream,expected+1)==ATARI8_SAPB_BAD_FORMAT);
            CHECK(atari8_sap_stream_reset(stream)==ATARI8_SAPB_OK);
            CHECK(atari8_sap_stream_read(stream,tail,37,&n)==ATARI8_SAPB_OK&&n==37&&!memcmp(tail,pcm[serial],sizeof tail));
            atari8_sap_stream_close(stream);
        }
        CHECK(!memcmp(pcm[0],pcm[1],expected*sizeof pcm[0][0]));
        bool audible=false;for(size_t i=0;i<expected;++i)audible|=pcm[1][i][0]!=0;CHECK(audible);++cases;
    }
    printf("PASS: SAP-B/C SKCTL $23/$03: %u exact PCM/length/seek/reset/EOF pairs\n",cases);
}
static void serial_ready(void)
{
    Atari8Machine m;
    CHECK(atari8_machine_init(&m,false,false,48000,false,NULL,NULL));
    m.sap_continuous=m.sap_host_scheduled=true;
    m.cpu.write(m.cpu.bus,0xd20f,0x23);
    m.cpu.write(m.cpu.bus,0xd20e,0x10);
    m.cpu.write(m.cpu.bus,0xd20d,0xaa);
    for (unsigned byte=0;byte<2;++byte) {
        unsigned wait=0;
        while (m.cpu.read(m.cpu.bus,0xd20e)&16u) CHECK(++wait<1200);
        CHECK(m.cpu.irq_line && m.cpu.read(m.cpu.bus,0xd20e)==0xef);
        m.cpu.write(m.cpu.bus,0xd20e,0);
        CHECK(m.cpu.irq_line);
        CHECK(m.cpu.read(m.cpu.bus,0xd20e)==0xff && !m.cpu.irq_line);
        if (!byte) {
            m.cpu.write(m.cpu.bus,0xd20e,0x10);
            m.cpu.write(m.cpu.bus,0xd20d,0x55);
        }
    }
    m.cpu.write(m.cpu.bus,0xd20e,8);
    unsigned wait=0;
    while (m.cpu.read(m.cpu.bus,0xd20e)&8u) CHECK(++wait<1200);
    CHECK(m.cpu.irq_line && m.status==ATARI8_MACHINE_OK);
}
static void profile_guards(void)
{
    for(unsigned profile=0;profile<4;++profile)for(unsigned stereo=0;stereo<2;++stereo){
        Atari8Machine m;CHECK(atari8_machine_init(&m,false,stereo!=0,8000,false,NULL,NULL));
        m.sap_host_scheduled=(profile&1)!=0;m.sap_continuous=(profile&2)!=0;
        m.cpu.write(m.cpu.bus,0xd22f,0x23);
        /* Clock select 010 is now supported by the shared core as well.
         * Only the existing SAP adaptation counts serial-clock requests. */
        CHECK(m.status==ATARI8_MACHINE_OK);
        CHECK(m.core.pokey[0].skctl==0x23&&m.sap_serial_clock_requests==(profile?1u:0u));
        m.cpu.write(m.cpu.bus,0xd23f,0x23);
        CHECK(m.status==ATARI8_MACHINE_OK&&m.core.pokey[stereo?1:0].skctl==0x23&&
              m.sap_serial_clock_requests==(profile?2u:0u));
        CHECK(atari8_machine_init(&m,false,stereo!=0,8000,false,NULL,NULL));
        m.sap_host_scheduled=(profile&1)!=0;m.sap_continuous=(profile&2)!=0;
        m.cpu.write(m.cpu.bus,0xd20e,0xf8);
        CHECK(m.status==((profile&2)?ATARI8_MACHINE_OK:ATARI8_MACHINE_IO));
        if(profile&2){
            CHECK(m.sap_non_timer_irq_requests==1&&!m.core.pokey[0].irq_enable);
            CHECK(!m.cpu.irq_line);
            CHECK(atari8_machine_idle(&m,1)==ATARI8_MACHINE_OK&&m.cpu.irq_line);
            m.cpu.write(m.cpu.bus,0xd20e,0);
            CHECK(m.cpu.irq_line);
            CHECK(m.cpu.read(m.cpu.bus,0xd24e)==0xf7&&!m.cpu.irq_line);
            m.cpu.write(m.cpu.bus,0xd23e,8);
            CHECK(atari8_machine_idle(&m,1)==ATARI8_MACHINE_OK);
            CHECK(m.cpu.irq_line==!stereo);
            m.cpu.write(m.cpu.bus,0xd23f,3);
            m.cpu.write(m.cpu.bus,0xd23d,0);
            CHECK(m.cpu.read(m.cpu.bus,0xd21e)==0xf7&&m.cpu.irq_line==!stereo);
            m.cpu.write(m.cpu.bus,0xd21f,0x23);
            /* The shifter stays idle until timer 4 clocks the queued byte. */
            CHECK(m.cpu.read(m.cpu.bus,0xd21e)==0xf7&&m.cpu.irq_line==!stereo);
            unsigned wait=0;
            while (!(m.cpu.read(m.cpu.bus,0xd21e)&8u)) CHECK(++wait<600);
            CHECK(!m.cpu.irq_line);
            CHECK(m.cpu.read(m.cpu.bus,0xd20e)==(stereo?0xf7:0xff));
            m.cpu.write(m.cpu.bus,0xd21f,3);
            CHECK(m.cpu.read(m.cpu.bus,0xd21e)==0xff);
            m.cpu.write(m.cpu.bus,0xd21f,0);
            CHECK(m.cpu.read(m.cpu.bus,0xd21e)==0xf7&&m.cpu.irq_line==!stereo);
            m.cpu.write(m.cpu.bus,0xd21d,0xaa);
            m.cpu.write(m.cpu.bus,0xd21f,0x23);
            CHECK(m.cpu.read(m.cpu.bus,0xd21e)==0xf7&&m.cpu.irq_line==!stereo);
        }
        CHECK(atari8_machine_init(&m,false,stereo!=0,8000,false,NULL,NULL));
        m.sap_host_scheduled=(profile&1)!=0;m.sap_continuous=(profile&2)!=0;
        m.cpu.write(m.cpu.bus,0xd20f,0x33);CHECK(m.status==ATARI8_MACHINE_IO);
    }
    puts("PASS: SAP SKCTL profile/mirror counters, shared plain-machine clock select, idle SEROC and serial guards");
}
int main(int argc,char **argv){CHECK(argc==1||argc==2);profile_guards();serial_ready();streams(argc==2?argv[1]:NULL);return 0;}
