#define _GNU_SOURCE
#include "../src/decoders/retro/atari8/atari8_mpt_pattern_kernel.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
Atari8MptResult sauti_mpt_pattern_reference(Atari8MptChannel *,const uint8_t *,size_t,uint8_t[3],uint8_t,uint8_t *);
typedef struct {
    uint8_t before[16]; Atari8MptChannel channel;
    uint8_t between[16],globals[3],flags,after[16];
} State;
static uint64_t cases;
static State initial(uint8_t cursor,uint8_t transpose,uint8_t flags)
{
    State s; memset(&s,0xa5,sizeof s);
    s.channel=(Atari8MptChannel){3,transpose,42,31,63,200,15,63,127,cursor,false};
    s.globals[0]=131; s.globals[1]=0; s.globals[2]=255; s.flags=flags;
    return s;
}
static Atari8MptResult compare(const State *initial,const uint8_t *p,size_t size,uint8_t rows)
{
    State native=*initial,reference=*initial;
    Atari8MptResult actual=sauti_mpt_pattern(&native.channel,p,size,native.globals,rows,&native.flags);
    Atari8MptResult expected=sauti_mpt_pattern_reference(&reference.channel,p,size,reference.globals,rows,&reference.flags);
    CHECK(actual==expected && !memcmp(&native,&reference,sizeof native));
    if (actual!=ATARI8_MPT_OK || !p) CHECK(!memcmp(&native,initial,sizeof native));
    ++cases; return actual;
}
static void commands_and_limits(void)
{
    uint8_t p[256]; const uint8_t cursors[]={0,254,255},transposes[]={0,127,255};
    for (unsigned c=0;c<sizeof cursors;++c) {
        memset(p,128,sizeof p); unsigned cursor=cursors[c]; p[(cursor+2u)&255u]=254;
        for (unsigned first=0;first<256;++first) for (unsigned second=0;second<256;++second)
            for (unsigned t=0;t<sizeof transposes;++t) {
                p[cursor]=(uint8_t)first; p[(cursor+1u)&255u]=(uint8_t)second;
                State s=initial((uint8_t)cursor,transposes[t],128);
                s.channel.instrument_selected=(first&1u)!=0;
                CHECK(compare(&s,p,sizeof p,(uint8_t)(first^second))==ATARI8_MPT_OK);
            }
    }
    puts("PASS: MPT pattern all two-byte prefixes, command order, transpose and cursor wrap");
    for (unsigned cursor=0;cursor<256;++cursor) for (unsigned length=1;length<=256;++length)
        for (unsigned terminator=0;terminator<2;++terminator) {
            memset(p,128,sizeof p); p[(cursor+length-1u)&255u]=terminator ? 63 : 254;
            State s=initial((uint8_t)cursor,255,128);
            CHECK(compare(&s,p,sizeof p,64)==ATARI8_MPT_OK);
        }
    const uint8_t prefixes[]={64,195,208,255};
    for (unsigned prefix=0;prefix<sizeof prefixes;++prefix) {
        memset(p,prefixes[prefix],sizeof p);
        for (unsigned cursor=0;cursor<256;++cursor) for (unsigned size=0;size<=256;++size) {
            State s=initial((uint8_t)cursor,127,128);
            CHECK(compare(&s,p,size,255)==(size==256 ? ATARI8_MPT_LIMIT : ATARI8_MPT_BAD_FORMAT));
        }
    }
    for (unsigned cursor=0;cursor<256;++cursor) for (unsigned flags=0;flags<256;++flags) {
        State s=initial((uint8_t)cursor,255,(uint8_t)flags);
        CHECK(compare(&s,NULL,0,0)==ATARI8_MPT_OK);
    }
    puts("PASS: MPT pattern exact 256-token limit, bounds rollback and absent-pattern retention");
}
static void protected_edges(void)
{
    long value=sysconf(_SC_PAGESIZE); CHECK(value>=256); size_t page=(size_t)value;
    uint8_t *maps[4];
    for (unsigned i=0;i<4;++i) {
        maps[i]=mmap(NULL,page*3,PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
        CHECK(maps[i]!=MAP_FAILED);
        CHECK(!mprotect(maps[i]+page,page,PROT_READ|PROT_WRITE));
    }
    const uint8_t controls[]={64,195,208,255};
    for (unsigned edge=0;edge<2;++edge) for (unsigned size=0;size<=256;++size)
        for (unsigned prefix=0;prefix<sizeof controls;++prefix) {
            CHECK(!mprotect(maps[3]+page,page,PROT_READ|PROT_WRITE));
            uint8_t *p=maps[3]+page+(edge ? page-size : 0);
            memset(p,controls[prefix],size);
            if (size && (prefix&1u)) p[size-1]=254;
            CHECK(!mprotect(maps[3]+page,page,PROT_READ));
            Atari8MptChannel *s=(Atari8MptChannel *)(maps[0]+page+(edge ? page-sizeof *s : 0));
            uint8_t *globals=maps[1]+page+(edge ? page-3 : 0);
            uint8_t *flags=maps[2]+page+(edge ? page-1 : 0);
            const uint8_t cursors[]={0,255,(uint8_t)(size ? size-1 : 0)};
            for (unsigned c=0;c<sizeof cursors;++c) {
                State expected=initial(cursors[c],255,128),before=expected;
                *s=expected.channel; memcpy(globals,expected.globals,3); *flags=expected.flags;
                Atari8MptResult actual=sauti_mpt_pattern(s,p,size,globals,255,flags);
                Atari8MptResult wanted=sauti_mpt_pattern_reference(&expected.channel,p,size,expected.globals,255,&expected.flags);
                CHECK(actual==wanted && !memcmp(s,&expected.channel,sizeof *s) &&
                    !memcmp(globals,expected.globals,3) && *flags==expected.flags);
                if (actual!=ATARI8_MPT_OK) CHECK(!memcmp(s,&before.channel,sizeof *s) &&
                    !memcmp(globals,before.globals,3) && *flags==before.flags);
            }
        }
    /* No writes at all on absence, even when caller state is read-only. */
    for (unsigned i=0;i<3;++i) CHECK(!mprotect(maps[i]+page,page,PROT_READ));
    CHECK(sauti_mpt_pattern((Atari8MptChannel *)(maps[0]+page),NULL,0,maps[1]+page,0,maps[2]+page)==ATARI8_MPT_OK);
    for (unsigned i=0;i<4;++i) CHECK(!munmap(maps[i],page*3));
    puts("PASS: MPT pattern/channel/globals/flags page edges and read-only pattern/absence state");
}
int main(void)
{
    commands_and_limits(); protected_edges();
    printf("PASS: MPT pattern kernel/reference: %llu differential cases plus protected pages\n",(unsigned long long)cases);
    return 0;
}
