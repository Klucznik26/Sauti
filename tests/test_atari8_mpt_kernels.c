#define _GNU_SOURCE
#include "../src/decoders/retro/atari8/atari8_mpt_kernels.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
void sauti_mpt_modulate_reference(Atari8MptFrequency *,const uint8_t[256],uint8_t);
uint8_t sauti_mpt_action_reference(Atari8MptFrequency *,const uint8_t[256],uint8_t,uint16_t,unsigned,uint8_t);
void sauti_mpt_note_reference(Atari8MptFrequency *,const uint8_t[256],uint8_t,uint16_t);
void sauti_mpt_transpose_reference(Atari8MptFrequency *,const uint8_t[256],uint8_t,uint8_t,uint8_t);
uint8_t sauti_mpt_filter_reference(const Atari8MptFrequency *,const uint8_t[256],uint8_t);
typedef struct { uint8_t before[16]; Atari8MptFrequency state; uint8_t after[16]; } GuardedState;
static void note_transpose_filter(const uint8_t tables[256])
{
    const uint8_t pitches[]={0,63,64,127,128,255},delays[]={0,1,63,255},offsets[]={0,1,127,255};
    for (unsigned setup=0;setup<65536;++setup) for (unsigned i=0;i<sizeof pitches;++i) {
        GuardedState native,reference;
        memset(&native,0xa5,sizeof native); reference=native;
        sauti_mpt_note(&native.state,tables,pitches[i],(uint16_t)setup);
        sauti_mpt_note_reference(&reference.state,tables,pitches[i],(uint16_t)setup);
        CHECK(!memcmp(&native,&reference,sizeof native));
    }
    puts("PASS: MPT note kernel/reference: 393216 header/pitch cases and write canaries");
    for (unsigned bank=0;bank<4;++bank) for (unsigned delay=0;delay<4;++delay)
        for (unsigned base=0;base<256;++base) for (unsigned transpose=0;transpose<256;++transpose) {
            GuardedState native,reference;
            memset(&native,0xa5,sizeof native);
            native.state=(Atari8MptFrequency){81,19,(uint8_t)(base*13u),(uint8_t)(base^transpose),
                83,delays[delay],(uint8_t)(bank*64u),(uint8_t)(transpose&7u),(uint8_t)(base&3u)};
            reference=native;
            uint8_t call=(uint8_t)(base+transpose);
            sauti_mpt_transpose(&native.state,tables,(uint8_t)base,(uint8_t)transpose,call);
            sauti_mpt_transpose_reference(&reference.state,tables,(uint8_t)base,(uint8_t)transpose,call);
            CHECK(!memcmp(&native,&reference,sizeof native));
        }
    puts("PASS: MPT transpose kernel/reference: 1048576 raw-index/delay cases and write canaries");
    for (unsigned bank=0;bank<4;++bank) for (unsigned off=0;off<4;++off)
        for (unsigned pitch=0;pitch<256;++pitch) for (unsigned parameter=0;parameter<256;++parameter) {
            GuardedState native,saved;
            memset(&native,0xa5,sizeof native);
            native.state.pitch=(uint8_t)pitch; native.state.bank=(uint8_t)(bank*64u);
            native.state.offset=offsets[off]; saved=native;
            uint8_t actual=sauti_mpt_filter(&native.state,tables,(uint8_t)parameter);
            uint8_t expected=sauti_mpt_filter_reference(&saved.state,tables,(uint8_t)parameter);
            CHECK(actual==expected && !memcmp(&native,&saved,sizeof native));
        }
    puts("PASS: MPT filter kernel/reference: 1048576 carry/wrap cases, immutable source");
}
static void guard_pages(void)
{
    long page_size=sysconf(_SC_PAGESIZE); CHECK(page_size>=256);
    size_t page=(size_t)page_size;
    /* Exercise each end separately: no mapped byte before/after either input. */
    for (unsigned edge=0;edge<4;++edge) {
        uint8_t *state_map=mmap(NULL,page*3,PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
        uint8_t *table_map=mmap(NULL,page*3,PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
        CHECK(state_map!=MAP_FAILED && table_map!=MAP_FAILED);
        CHECK(!mprotect(state_map+page,page,PROT_READ|PROT_WRITE));
        CHECK(!mprotect(table_map+page,page,PROT_READ|PROT_WRITE));
        Atari8MptFrequency *s=(Atari8MptFrequency *)(state_map+page+((edge&1u) ? page-sizeof *s : 0));
        uint8_t *tables=table_map+page+((edge&2u) ? page-256 : 0);
        for (unsigned i=0;i<256;++i) tables[i]=(uint8_t)(i*37u+11u);
        CHECK(!mprotect(table_map+page,page,PROT_READ));
        for (unsigned mode=0;mode<8;++mode) {
            Atari8MptFrequency expected={0}; *s=expected;
            uint16_t setup=(uint16_t)(0xff00u|(mode<<4)|15u);
            sauti_mpt_note(s,tables,255,setup);
            sauti_mpt_note_reference(&expected,tables,255,setup);
            CHECK(!memcmp(s,&expected,sizeof expected));
            s->delay=expected.delay=0;
            sauti_mpt_transpose(s,tables,255,0,255);
            sauti_mpt_transpose_reference(&expected,tables,255,0,255);
            CHECK(!memcmp(s,&expected,sizeof expected));
            sauti_mpt_modulate(s,tables,255);
            sauti_mpt_modulate_reference(&expected,tables,255);
            CHECK(!memcmp(s,&expected,sizeof expected));
            for (unsigned action=1;action<8;++action) {
                uint16_t command=(uint16_t)(0xff00u|action);
                uint8_t actual=sauti_mpt_action(s,tables,255,command,2,255);
                uint8_t wanted=sauti_mpt_action_reference(&expected,tables,255,command,2,255);
                CHECK(actual==wanted && !memcmp(s,&expected,sizeof expected));
            }
        }
        s->pitch=255; s->bank=192; s->offset=255;
        CHECK(!mprotect(state_map+page,page,PROT_READ));
        for (unsigned parameter=0;parameter<256;++parameter)
            CHECK(sauti_mpt_filter(s,tables,(uint8_t)parameter)==sauti_mpt_filter_reference(s,tables,(uint8_t)parameter));
        CHECK(!munmap(state_map,page*3) && !munmap(table_map,page*3));
    }
    puts("PASS: MPT frequency inputs at protected page edges, read-only tables/filter state");
}
int main(void)
{
    uint8_t tables[256];
    for (unsigned i=0;i<256;++i) tables[i]=(uint8_t)(i*37u+11u);
    for (unsigned mode=0;mode<8;++mode) for (unsigned amount=0;amount<256;++amount)
        for (unsigned call=0;call<256;++call) {
            struct { uint8_t before[16]; Atari8MptFrequency state; uint8_t after[16]; } native,reference;
            memset(&native,0xa5,sizeof native);
            native.state=(Atari8MptFrequency){(uint8_t)(call*13u),(uint8_t)(call+amount),
                (uint8_t)amount,(uint8_t)(call^amount),(uint8_t)(call*17u),
                47,(uint8_t)((amount&3u)*64u),(uint8_t)mode,3};
            reference=native;
            sauti_mpt_modulate(&native.state,tables,(uint8_t)call);
            sauti_mpt_modulate_reference(&reference.state,tables,(uint8_t)call);
            CHECK(!memcmp(&native,&reference,sizeof native));
        }
    puts("PASS: MPT modulation kernel/reference: 524288 byte-state cases and write canaries");
    for (unsigned action=1;action<8;++action) for (unsigned parameter=0;parameter<256;++parameter)
        for (unsigned random=0;random<256;++random) {
            struct { uint8_t before[16]; Atari8MptFrequency state; uint8_t after[16]; } native,reference;
            memset(&native,0xa5,sizeof native);
            native.state=(Atari8MptFrequency){(uint8_t)(random*13u),(uint8_t)parameter,
                19,127,83,47,(uint8_t)((parameter&3u)*64u),6,3};
            reference=native;
            uint16_t command=(uint16_t)(action|(parameter<<8));
            uint8_t base=(uint8_t)(random+parameter);
            uint8_t actual=sauti_mpt_action(&native.state,tables,base,command,random&3u,(uint8_t)random);
            uint8_t expected=sauti_mpt_action_reference(&reference.state,tables,base,command,random&3u,(uint8_t)random);
            CHECK(actual==expected && !memcmp(&native,&reference,sizeof native));
        }
    puts("PASS: MPT action kernel/reference: 458752 parameter/RANDOM cases and write canaries");
    note_transpose_filter(tables); guard_pages();
    return 0;
}
