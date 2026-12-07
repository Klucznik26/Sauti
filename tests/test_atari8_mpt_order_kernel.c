#define _GNU_SOURCE
#include "../src/decoders/retro/atari8/atari8_mpt_order_kernel.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
Atari8MptResult sauti_mpt_order_reference(Atari8MptChannel *,const uint8_t *,size_t,size_t,bool,uint8_t[2]);
typedef struct { uint8_t before[16]; Atari8MptChannel channel; uint8_t between[16],io[2],after[16]; } State;
static uint64_t cases;
static State initial(unsigned position)
{
    State s; memset(&s,0xa5,sizeof s);
    s.channel=(Atari8MptChannel){3,255,42,31,63,200,15,63,127,255,true};
    s.io[0]=(uint8_t)position; s.io[1]=0xa5; return s;
}
static Atari8MptResult compare(const State *initial,const uint8_t *p,size_t physical,size_t logical,bool padded)
{
    State native=*initial,reference=*initial;
    Atari8MptResult actual=sauti_mpt_order(&native.channel,p,physical,logical,padded,native.io);
    Atari8MptResult expected=sauti_mpt_order_reference(&reference.channel,p,physical,logical,padded,reference.io);
    CHECK(actual==expected && !memcmp(&native,&reference,sizeof native));
    if (actual!=ATARI8_MPT_OK) CHECK(!memcmp(&native,initial,sizeof native));
    else if (native.io[1]) {
        State stopped=*initial; stopped.io[1]=1;
        CHECK(!memcmp(&native,&stopped,sizeof native));
    } else {
        CHECK(!native.channel.offset && !native.channel.skip && native.channel.order_position==native.io[0]);
    }
    ++cases; return actual;
}
static void entries_and_chains(void)
{
    uint8_t p[256]; const unsigned starts[]={0,63,127};
    for (unsigned i=0;i<sizeof starts/sizeof starts[0];++i) {
        memset(p,254,sizeof p); unsigned position=starts[i];
        for (unsigned pattern=0;pattern<256;++pattern) for (unsigned argument=0;argument<256;++argument)
            for (unsigned padded=0;padded<2;++padded) {
                p[position*2]=(uint8_t)pattern; p[position*2+1]=(uint8_t)argument;
                State s=initial(position);
                Atari8MptResult r=compare(&s,p,sizeof p,sizeof p,padded!=0);
                if (pattern<64 || pattern==254 || (pattern==255 && argument!=position)) CHECK(r==ATARI8_MPT_OK);
                else if (pattern==255) CHECK(r==ATARI8_MPT_LIMIT);
                else CHECK(r==ATARI8_MPT_UNSUPPORTED);
            }
    }
    for (unsigned start=0;start<128;++start) for (unsigned length=1;length<=128;++length)
        for (unsigned ending=0;ending<3;++ending) {
            memset(p,254,sizeof p);
            for (unsigned i=0;i<length;++i) {
                unsigned position=(start+i)&127u;
                p[position*2]=255; p[position*2+1]=(uint8_t)((position+1u)&127u);
            }
            unsigned last=(start+length-1u)&127u;
            p[last*2]=(uint8_t)(ending==0 ? length&63u : (ending==1 ? 254 : 255));
            p[last*2+1]=(uint8_t)(ending==2 ? start : 255);
            State s=initial(start);
            CHECK(compare(&s,p,sizeof p,sizeof p,false)==(ending==2 ? ATARI8_MPT_LIMIT : ATARI8_MPT_OK));
        }
    puts("PASS: MPT order all entry bytes, 128-position jump chains, cycles and stop");
}
static void lengths_and_invalid(void)
{
    uint8_t p[256]; memset(p,254,sizeof p); const unsigned starts[]={0,1,63,127};
    for (unsigned physical=0;physical<=256;++physical) for (unsigned logical=0;logical<=256;++logical)
        for (unsigned i=0;i<sizeof starts/sizeof starts[0];++i) for (unsigned padded=0;padded<2;++padded) {
            unsigned position=starts[i]; State s=initial(position);
            Atari8MptResult expected=ATARI8_MPT_OK;
            if (position>=logical/2) expected=ATARI8_MPT_BAD_FORMAT;
            else if (!(padded && position*2>=physical) && position>=physical/2) expected=ATARI8_MPT_OUT_OF_RANGE;
            CHECK(compare(&s,p,physical,logical,padded!=0)==expected);
        }
    const unsigned physicals[]={0,1,2,255,256};
    for (unsigned position=128;position<256;++position) for (unsigned i=0;i<sizeof physicals/sizeof physicals[0];++i)
        for (unsigned padded=0;padded<2;++padded) {
            State s=initial(position);
            CHECK(compare(&s,p,physicals[i],256,padded!=0)==ATARI8_MPT_BAD_FORMAT);
        }
    const unsigned null_physical[]={0,1,256},logicals[]={0,1,2,255,256};
    for (unsigned position=0;position<128;++position) for (unsigned i=0;i<sizeof null_physical/sizeof null_physical[0];++i)
        for (unsigned j=0;j<sizeof logicals/sizeof logicals[0];++j) for (unsigned padded=0;padded<2;++padded) {
            State s=initial(position);
            (void)compare(&s,NULL,null_physical[i],logicals[j],padded!=0);
        }
    uint32_t seed=0x4d50544f;
    for (unsigned run=0;run<4096;++run) {
        for (unsigned i=0;i<256;++i) { seed=seed*1664525u+1013904223u; p[i]=(uint8_t)(seed>>24); }
        State s=initial(run&127u);
        (void)compare(&s,p,(run*37u)%257u,(run*73u)%257u,(run&1u)!=0);
    }
    puts("PASS: MPT order logical/physical bounds, padded repair, invalid positions and mutations");
}
static void protected_edges(void)
{
    long value=sysconf(_SC_PAGESIZE); CHECK(value>=256); size_t page=(size_t)value;
    uint8_t *maps[3];
    for (unsigned i=0;i<3;++i) {
        maps[i]=mmap(NULL,page*3,PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
        CHECK(maps[i]!=MAP_FAILED && !mprotect(maps[i]+page,page,PROT_READ|PROT_WRITE));
    }
    const unsigned starts[]={0,1,63,127},logicals[]={0,1,2,255,256};
    for (unsigned edge=0;edge<2;++edge) for (unsigned size=0;size<=256;++size) for (unsigned kind=0;kind<3;++kind) {
        CHECK(!mprotect(maps[2]+page,page,PROT_READ|PROT_WRITE));
        uint8_t *p=maps[2]+page+(edge ? page-size : 0);
        for (unsigned i=0;i<size;++i) p[i]=(uint8_t)((i&1u) ? i/2 : (kind==0 ? 254 : (kind==1 ? 63 : 255)));
        CHECK(!mprotect(maps[2]+page,page,PROT_READ));
        Atari8MptChannel *s=(Atari8MptChannel *)(maps[0]+page+(edge ? page-sizeof *s : 0));
        uint8_t *io=maps[1]+page+(edge ? page-2 : 0);
        for (unsigned l=0;l<sizeof logicals/sizeof logicals[0];++l)
            for (unsigned i=0;i<sizeof starts/sizeof starts[0];++i) for (unsigned padded=0;padded<2;++padded) {
                State expected=initial(starts[i]),before=expected;
                *s=expected.channel; memcpy(io,expected.io,2);
                Atari8MptResult actual=sauti_mpt_order(s,p,size,logicals[l],padded!=0,io);
                Atari8MptResult wanted=sauti_mpt_order_reference(&expected.channel,p,size,logicals[l],padded!=0,expected.io);
                CHECK(actual==wanted && !memcmp(s,&expected.channel,sizeof *s) && !memcmp(io,expected.io,2));
                if (actual!=ATARI8_MPT_OK) CHECK(!memcmp(s,&before.channel,sizeof *s) && !memcmp(io,before.io,2));
            }
    }
    Atari8MptChannel *s=(Atari8MptChannel *)(maps[0]+page);
    uint8_t *io=maps[1]+page,*p=maps[2]+page;
    State before=initial(0); *s=before.channel; memcpy(io,before.io,2);
    CHECK(!mprotect(maps[0]+page,page,PROT_READ));
    CHECK(sauti_mpt_order(s,NULL,0,2,true,io)==ATARI8_MPT_OK && io[1]==1 && !memcmp(s,&before.channel,sizeof *s));
    CHECK(!mprotect(maps[2]+page,page,PROT_READ|PROT_WRITE));
    p[0]=255; p[1]=0; CHECK(!mprotect(maps[2]+page,page,PROT_READ));
    memcpy(io,before.io,2); CHECK(!mprotect(maps[1]+page,page,PROT_READ));
    CHECK(sauti_mpt_order(s,p,2,2,false,io)==ATARI8_MPT_LIMIT && !memcmp(io,before.io,2));
    CHECK(sauti_mpt_order(s,p,2,0,false,io)==ATARI8_MPT_BAD_FORMAT && !memcmp(io,before.io,2));
    for (unsigned i=0;i<3;++i) CHECK(!munmap(maps[i],page*3));
    puts("PASS: MPT order channel/result/track page edges, read-only repair/stop and error state");
}
int main(void)
{
    entries_and_chains(); lengths_and_invalid(); protected_edges();
    printf("PASS: MPT order kernel/reference: %llu differential cases plus protected pages\n",(unsigned long long)cases);
    return 0;
}
