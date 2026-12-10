/* Optional external AcidSAP/Acid800 WSYNC, VCOUNT or CPU timing oracle.
 * Supply Avery Lee's separately built antic_wsync.sap or antic_vcount.sap.
 * No upstream code or binary is bundled. WSYNC runs $200D..2075; optional argument vcount runs
 * $200A..2043 and $20DF..2113. CPU mode starts at $200D and executes all
 * 16 original assertions, stopping before library pass/failure reporting.
 * Bypass only screen/OS initialization (and VCOUNT assertion reporting). */
#include "../src/decoders/retro/atari8/atari8_sapb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);} } while(0)
static unsigned word(const uint8_t *p) {return p[0]|(unsigned)p[1]<<8;}
int main(int argc,char **argv)
{
    CHECK(argc==2 || (argc==3&&(!strcmp(argv[2],"vcount")||!strcmp(argv[2],"cpu"))));
    bool vcount=argc==3&&!strcmp(argv[2],"vcount"),cpu=argc==3&&!strcmp(argv[2],"cpu");FILE *f=fopen(argv[1],"rb");CHECK(f&&!fseek(f,0,SEEK_END));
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
        if(cpu){
            CHECK(m.ram[0x200d]==0xa9&&!m.ram[0x200e]&&m.ram[0x2012]==0xee&&
                m.ram[0x430d]==0x20&&m.ram[0x4322]==0x20);
            m.sap_host_scheduled=true;m.sap_continuous=true;m.count_only=true;
            m.cpu.pc=0x200d;m.cpu.p|=4u;
            CHECK(atari8_machine_idle(&m,phase)==ATARI8_MACHINE_OK);
            while(m.cpu.pc!=0x430d){
                if(m.cpu.pc==0x4322||m.cpu.pc==0x4349){
                    fprintf(stderr,"AcidSAP CPU timing ntsc=%u phase=%u failed: A=%02X X=%02X cycle=%llu\n",
                        ntsc,phase,m.cpu.a,m.cpu.x,(unsigned long long)m.master_cycles);CHECK(false);
                }
                CHECK(m.master_cycles<2000000);
                CHECK(atari8_machine_step(&m)==ATARI8_MACHINE_OK);
            }
            ++cases;continue;
        }
        CHECK(vcount ? m.ram[0x200a]==0xa9&&m.ram[0x200b]==1&&m.ram[0x2043]==0xa5&&
            m.ram[0x20df]==0xa2&&m.ram[0x2113]==0xad :
            m.ram[0x200d]==0xa9&&m.ram[0x200e]==0x80&&m.ram[0x2075]==0xa5);
        m.sap_host_scheduled=true;m.sap_continuous=true;m.count_only=true;
        m.cpu.pc=vcount?0x200a:0x200d;m.cpu.p|=4u;
        CHECK(atari8_machine_idle(&m,phase)==ATARI8_MACHINE_OK);
        while(m.cpu.pc!=(vcount?0x2043:0x2075)){
            CHECK(m.master_cycles<10000);
            CHECK(atari8_machine_step(&m)==ATARI8_MACHINE_OK);
        }
        static const uint8_t wsync_expected[]={0x95,0x4b,0x0d,0x44,0xe2,0x34},vcount_expected[]={1,2,3,3};
        const uint8_t *expected=vcount?vcount_expected:wsync_expected;
        unsigned count=vcount?4u:6u;
        if(memcmp(m.ram+0xc8,expected,count)){
            fprintf(stderr,"AcidSAP initial ntsc=%u phase=%u:",ntsc,phase);
            for(unsigned i=0;i<count;++i)fprintf(stderr," %02X",m.ram[0xc8+i]);
            fputc('\n',stderr);CHECK(false);
        }
        if(vcount){
            m.cpu.pc=0x20df;
            while(m.cpu.pc!=0x2113){
                CHECK(m.master_cycles<200000);
                CHECK(atari8_machine_step(&m)==ATARI8_MACHINE_OK);
            }
            if(m.ram[0xc8]!=(ntsc?131u:156u)||m.ram[0xc9]){
                fprintf(stderr,"AcidSAP rollover ntsc=%u phase=%u: %02X %02X\n",ntsc,phase,m.ram[0xc8],m.ram[0xc9]);CHECK(false);
            }
        }
        ++cases;
    }
    free(data);
    if(cpu)printf("PASS: external AcidSAP CPU timing: %u PAL/NTSC entry phases, 16 original instruction-loop assertions each\n",cases);
    else printf("PASS: external AcidSAP %s: %u PAL/NTSC entry phases, six hardware checks each\n",vcount?"VCOUNT":"WSYNC",cases);
    return 0;
}
