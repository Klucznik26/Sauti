/* Optional external AcidSAP/Acid800 WSYNC timing oracle.
 * Supply Avery Lee's separately built antic_wsync.sap. No upstream code or
 * binary is bundled. Run only the unmodified measurement section $200D..2075,
 * bypassing the screen/OS test harness; validate its six hardware results. */
#include "../src/decoders/retro/atari8/atari8_sapb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);} } while(0)
static unsigned word(const uint8_t *p) {return p[0]|(unsigned)p[1]<<8;}
int main(int argc,char **argv)
{
    CHECK(argc==2);FILE *f=fopen(argv[1],"rb");CHECK(f&&!fseek(f,0,SEEK_END));
    long n=ftell(f);CHECK(n>0&&n<65536&&!fseek(f,0,SEEK_SET));
    uint8_t *data=malloc((size_t)n);CHECK(data&&fread(data,1,(size_t)n,f)==(size_t)n&&!fclose(f));
    Atari8SapbInfo info;CHECK(atari8_sapb_parse(data,(size_t)n,&info)==ATARI8_SAPB_OK);
    CHECK(info.type=='D'&&info.init==0x2000);
    unsigned cases=0;
    for(unsigned ntsc=0;ntsc<2;++ntsc) for(unsigned phase=0;phase<114;++phase) {
        Atari8Machine m;CHECK(atari8_machine_init(&m,ntsc,false,48000,false,NULL,NULL));
        size_t pos=info.binary_offset;
        while(pos<(size_t)n){
            CHECK((size_t)n-pos>=4);unsigned start=word(data+pos),end=word(data+pos+2);pos+=4;
            if(start==65535){pos-=2;continue;}
            CHECK(end>=start&&(size_t)n-pos>=end+1u-start);
            CHECK(atari8_machine_load(&m,(uint16_t)start,data+pos,end+1u-start));pos+=end+1u-start;
        }
        CHECK(m.ram[0x200d]==0xa9&&m.ram[0x200e]==0x80&&m.ram[0x2075]==0xa5);
        m.sap_host_scheduled=true;m.sap_continuous=true;
        m.cpu.pc=0x200d;m.cpu.p|=4u;
        CHECK(atari8_machine_idle(&m,phase)==ATARI8_MACHINE_OK);
        while(m.cpu.pc!=0x2075){
            CHECK(m.master_cycles<10000);
            CHECK(atari8_machine_step(&m)==ATARI8_MACHINE_OK);
        }
        static const uint8_t expected[]={0x95,0x4b,0x0d,0x44,0xe2,0x34};
        if(memcmp(m.ram+0xc8,expected,sizeof expected)){
            fprintf(stderr,"AcidSAP ntsc=%u phase=%u:",ntsc,phase);
            for(unsigned i=0;i<6;++i)fprintf(stderr," %02X",m.ram[0xc8+i]);
            fputc('\n',stderr);CHECK(false);
        }
        ++cases;
    }
    free(data);printf("PASS: external AcidSAP WSYNC: %u PAL/NTSC entry phases, six RANDOM checks each\n",cases);return 0;
}
