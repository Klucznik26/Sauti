#define _GNU_SOURCE
#include "../src/decoders/retro/atari8/atari8_mpt_envelope_kernel.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
bool sauti_mpt_envelope_reference(Atari8MptEnvelope *,const uint8_t *,size_t,uint8_t,uint8_t,Atari8MptEnvelopeFrame *);
static const Atari8Mpt module={0};
static uint64_t cases;
static Atari8MptEnvelope state(unsigned offset,unsigned volume,unsigned period,unsigned counter)
{
    Atari8MptEnvelope s;
    memset(&s,0xa5,sizeof s);
    s.module=&module; s.offset=(uint8_t)offset; s.volume=(uint8_t)volume;
    s.audctl=0x64; s.fade_period=(uint8_t)period; s.fade_counter=(uint8_t)counter;
    return s;
}
static void compare(const Atari8MptEnvelope *initial,const uint8_t *p,size_t size,uint8_t attenuation,uint8_t flags)
{
    struct { uint8_t before[16]; Atari8MptEnvelope s; uint8_t after[16]; } native,reference,saved;
    struct { uint8_t before[16]; Atari8MptEnvelopeFrame f; uint8_t after[16]; } out,expected,saved_out;
    memset(&native,0xa5,sizeof native); memcpy(&native.s,initial,sizeof *initial);
    memcpy(&reference,&native,sizeof native); memcpy(&saved,&native,sizeof native);
    memset(&out,0xa5,sizeof out); memcpy(&expected,&out,sizeof out); memcpy(&saved_out,&out,sizeof out);
    bool actual=sauti_mpt_envelope_step(&native.s,p,size,attenuation,flags,&out.f);
    bool wanted=sauti_mpt_envelope_reference(&reference.s,p,size,attenuation,flags,&expected.f);
    CHECK(actual==wanted && !memcmp(&native,&reference,sizeof native) && !memcmp(&out,&expected,sizeof out));
    if (!actual) CHECK(!memcmp(&native,&saved,sizeof native) && !memcmp(&out,&saved_out,sizeof out));
    ++cases;
}
static void byte_cases(void)
{
    uint8_t p[48]={0}; p[34]=2; p[35]=0x64;
    const uint8_t controls[]={0,1,7,255};
    for (unsigned volume=0;volume<256;++volume) for (unsigned attenuation=0;attenuation<256;++attenuation)
        for (unsigned c=0;c<sizeof controls;++c) {
            p[0]=(uint8_t)volume; p[1]=controls[c];
            Atari8MptEnvelope s=state(0,0x8f,9,3);
            compare(&s,p,sizeof p,(uint8_t)attenuation,0);
        }
    for (unsigned control=0;control<256;++control) {
        for (unsigned i=0;i<16;++i) { p[i*2]=(uint8_t)(i*13u); p[i*2+1]=(uint8_t)control; }
        for (unsigned i=40;i<48;++i) p[i]=(uint8_t)(i*29u);
        for (unsigned offset=0;offset<=32;offset+=2) for (unsigned size=0;size<=48;++size)
            for (unsigned note=0;note<2;++note) {
                Atari8MptEnvelope s=state(offset,0x8f,9,3);
                compare(&s,p,size,3,(uint8_t)note);
            }
    }
    puts("PASS: MPT envelope volume/control, selected parameter bounds and retrigger byte cases");
}
static void fade_stop_absence(void)
{
    uint8_t p[48]={0}; p[34]=17; p[35]=0x64;
    const uint8_t volumes[]={0,15,16,31,127,128,255},edges[]={0,1,127,255};
    const uint8_t flags[]={0,1,128,129};
    for (unsigned period=0;period<256;++period) for (unsigned counter=0;counter<256;++counter)
        for (unsigned v=0;v<sizeof volumes;++v) {
            Atari8MptEnvelope s=state(32,volumes[v],period,counter);
            compare(&s,p,sizeof p,0,0);
        }
    for (unsigned offset=0;offset<=32;offset+=2) for (unsigned period=0;period<256;++period)
        for (unsigned c=0;c<sizeof edges;++c) for (unsigned v=0;v<sizeof edges;++v)
            for (unsigned f=0;f<sizeof flags;++f) for (unsigned present=0;present<2;++present) {
                Atari8MptEnvelope s=state(offset,edges[v],period,edges[c]);
                compare(&s,present ? p : NULL,present ? sizeof p : 0,15,flags[f]);
            }
    puts("PASS: MPT envelope cached fade, counter wrap, absence and original stop state");
}
static void protected_edges(void)
{
    long value=sysconf(_SC_PAGESIZE); CHECK(value>=256); size_t page=(size_t)value;
    uint8_t *sm=mmap(NULL,page*3,PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    uint8_t *om=mmap(NULL,page*3,PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    uint8_t *im=mmap(NULL,page*3,PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    CHECK(sm!=MAP_FAILED && om!=MAP_FAILED && im!=MAP_FAILED);
    CHECK(!mprotect(sm+page,page,PROT_READ|PROT_WRITE));
    CHECK(!mprotect(om+page,page,PROT_READ|PROT_WRITE));
    const uint8_t controls[]={0,1,7,231};
    for (unsigned edge=0;edge<2;++edge) for (unsigned size=0;size<=48;++size)
        for (unsigned c=0;c<sizeof controls;++c) {
            CHECK(!mprotect(im+page,page,PROT_READ|PROT_WRITE));
            uint8_t *p=im+page+(edge ? page-size : 0);
            for (unsigned i=0;i<size;++i) p[i]=(uint8_t)(i*29u);
            for (unsigned i=1;i<32 && i<size;i+=2) p[i]=controls[c];
            CHECK(!mprotect(im+page,page,PROT_READ));
            Atari8MptEnvelope *s=(Atari8MptEnvelope *)(sm+page+(edge ? page-sizeof *s : 0));
            Atari8MptEnvelopeFrame *out=(Atari8MptEnvelopeFrame *)(om+page+(edge ? page-sizeof *out : 0));
            for (unsigned offset=0;offset<=32;offset+=2) for (unsigned note=0;note<2;++note) {
                Atari8MptEnvelope initial=state(offset,0xaf,2,1),expected;
                Atari8MptEnvelopeFrame before,frame;
                memcpy(s,&initial,sizeof initial); memcpy(&expected,&initial,sizeof expected);
                memset(&before,0xa5,sizeof before); memcpy(out,&before,sizeof before); memcpy(&frame,&before,sizeof frame);
                bool actual=sauti_mpt_envelope_step(s,p,size,15,(uint8_t)note,out);
                bool wanted=sauti_mpt_envelope_reference(&expected,p,size,15,(uint8_t)note,&frame);
                CHECK(actual==wanted && !memcmp(s,&expected,sizeof expected) && !memcmp(out,&frame,sizeof frame));
                if (!actual) CHECK(!memcmp(s,&initial,sizeof initial) && !memcmp(out,&before,sizeof before));
            }
        }
    CHECK(!munmap(sm,page*3) && !munmap(om,page*3) && !munmap(im,page*3));
    puts("PASS: MPT envelope state/output/instrument page edges, read-only instrument, truncations 0..48");
}
int main(void)
{
    byte_cases(); fade_stop_absence(); protected_edges();
    printf("PASS: checked MPT envelope kernel/reference: %llu differential cases plus protected pages\n",(unsigned long long)cases);
    return 0;
}
