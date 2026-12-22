/* Altirra Hardware Reference 1.2/4.8: physical bus slots are 0..113;
 * VBI status first reads as set on line 248, slot 7, independently of
 * NMIEN. SAP has no display list/NMI delivery. NMIRES collisions on
 * the set slot itself are outside this test's acceptance. */
#include "../src/decoders/retro/atari8/atari8_machine.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %u: %s\n",(unsigned)__LINE__,#x);exit(1);}}while(0)
static void until(Atari8Machine *m,uint64_t slot)
{
    CHECK(m->master_cycles<=slot&&slot-m->master_cycles<=UINT32_MAX);
    CHECK(atari8_machine_idle(m,(uint32_t)(slot-m->master_cycles))==ATARI8_MACHINE_OK);
}
int main(void)
{
    unsigned reads=0,cases=0;
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned mirror=0;mirror<16;++mirror)
    for(unsigned enable=0;enable<2;++enable){
        Atari8Machine *m=malloc(sizeof *m);CHECK(m);
        CHECK(atari8_machine_init(m,ntsc!=0,false,8000,false,NULL,NULL));
        m->sap_host_scheduled=true;m->count_only=true;
        uint16_t status=(uint16_t)(0xd40fu+16u*mirror);
        m->cpu.write(m->cpu.bus,(uint16_t)(status-1u),enable?0xc0u:0u);
        CHECK(m->status==ATARI8_MACHINE_OK&&m->antic_nmien==(enable?0xc0u:0u));
        uint64_t frame=(ntsc?262u:312u)*114u;
        for(unsigned pass=0;pass<3;++pass){
            uint64_t origin=2u*pass*frame,event=origin+248u*114u;
            until(m,origin+247u*114u);
            uint8_t prior=m->cpu.read(m->cpu.bus,status);
            CHECK(prior==(pass?0x5fu:0x1fu));++reads;
            /* Clear safely before VBI, not at a disputed write/set race. */
            m->cpu.write(m->cpu.bus,status,0);CHECK(!m->antic_nmist);
            until(m,event);
            for(unsigned h=0;h<=20;++h){
                CHECK(m->master_cycles==event+h);
                uint8_t value=m->cpu.read(m->cpu.bus,status);
                if(value!=(h<7u?0x1fu:0x5fu)){
                    fprintf(stderr,"NMIST ntsc=%u mirror=%u NMIEN=%u frame=%u slot=%u got=%02x\n",ntsc,mirror,enable,pass,h,value);
                    CHECK(false);
                }
                CHECK(m->status==ATARI8_MACHINE_OK&&!m->cpu.nmi_pending&&!m->cpu.nmi_line);++reads;
            }
            m->cpu.write(m->cpu.bus,status,0);CHECK(!m->antic_nmist);
            CHECK(m->cpu.read(m->cpu.bus,status)==0x1fu);++reads;
            until(m,origin+249u*114u);
            CHECK(m->cpu.read(m->cpu.bus,status)==0x1fu);++reads;
            /* The next frame reasserts even after this explicit clear. */
            until(m,origin+frame+248u*114u+8u);
            CHECK(m->antic_nmist==0x40u&&!m->cpu.nmi_pending);
        }
        free(m);++cases;
    }
    printf("PASS: SAP NMIST VBI slot7: %u PAL/NTSC mirror/NMIEN profiles, %u actual bus reads; clear/reassert, sticky status and no NMI delivery\n",cases,reads);
    return 0;
}
