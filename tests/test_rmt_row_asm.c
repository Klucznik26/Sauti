#define _GNU_SOURCE
#include "../src/decoders/retro/atari8/atari8_rmt_voice.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

Atari8RmtResult rmt_row_nasm(Atari8RmtTrackCursor *, Atari8RmtRow *);
static unsigned checks;

static void compare(const uint8_t *data,size_t size,size_t at,bool stale,unsigned pause,bool ended)
{
    Atari8RmtTrack track={data,size,0x4000};
    Atari8RmtTrackCursor a={track,at,pause,ended,stale},b=a;
    Atari8RmtRow x,y;
    memset(&x,0x55,sizeof x);
    memcpy(&y,&x,sizeof x);
    Atari8RmtResult r=atari8_rmt_track_next_row(&a,&x);
    assert(rmt_row_nasm(&b,&y)==r);
    assert(a.track.data==b.track.data && a.track.size==b.track.size && a.track.address==b.track.address);
    assert(a.offset==b.offset && a.pause_remaining==b.pause_remaining && a.ended==b.ended && a.stale==b.stale);
    if(r!=ATARI8_RMT_OK) assert(!memcmp(&x,&y,sizeof x));
    else {
        assert(x.has_event==y.has_event && x.has_speed==y.has_speed && x.ended==y.ended);
        assert(x.stale_event==y.stale_event && x.has_pending_note==y.has_pending_note);
        assert(x.pending_note==y.pending_note && x.speed==y.speed);
        assert(x.event.type==y.event.type && x.event.note==y.event.note);
        assert(x.event.instrument==y.event.instrument && x.event.volume==y.event.volume);
        assert(x.event.value==y.event.value && x.event.size==y.event.size);
    }
    ++checks;
}

Atari8RmtResult rmt_envelope_nasm(Atari8RmtEnvelopeCursor *,Atari8RmtEnvelopeStep *);

static unsigned envelope_checks,envelope_ok;
static void check_step(Atari8RmtEnvelopeCursor cursor,Atari8RmtEnvelopeStep *out)
{
    Atari8RmtEnvelopeCursor other;
    Atari8RmtEnvelopeStep expected;
    unsigned char before[sizeof cursor];
    memcpy(before,&cursor,sizeof cursor);
    memcpy(&other,&cursor,sizeof cursor);
    memset(&expected,0x55,sizeof expected);
    memset(out,0x55,sizeof *out);
    Atari8RmtResult r=atari8_rmt_envelope_next(&cursor,&expected);
    assert(rmt_envelope_nasm(&other,out)==r);
    assert(!memcmp(&expected,out,sizeof expected));
    assert(!memcmp(before,&other,sizeof other.instrument));
    assert(cursor.offset==other.offset && cursor.looped==other.looped);
    if (r==ATARI8_RMT_OK) ++envelope_ok;
    else assert(!memcmp(before,&other,sizeof other));
    ++envelope_checks;
}

static void envelope_test(uint8_t *end,size_t page)
{
    uint8_t *guard=mmap(NULL,2*page,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    assert(guard!=MAP_FAILED && !mprotect(guard+page,page,PROT_NONE));
    Atari8RmtEnvelopeStep *out=(void *)(guard+page-sizeof *out);
    guard[page-sizeof *out-1]=0x57;
    Atari8RmtEnvelopeCursor c={0};
    assert(rmt_envelope_nasm(NULL,out)==ATARI8_RMT_BAD_FORMAT);
    assert(rmt_envelope_nasm(&c,NULL)==ATARI8_RMT_BAD_FORMAT);
    check_step(c,out);
    for (unsigned legacy=0;legacy<2;legacy++) {
        c.instrument.legacy_v0=legacy;
        c.instrument.table_end=12;
        c.instrument.envelope_end=c.instrument.envelope_loop=13;
        c.instrument.size=legacy?19:16;
        c.instrument.data=end-c.instrument.size;
        c.offset=13;
        for (unsigned v=0;v<65536;v++) {
            end[-3]=(uint8_t)v;
            end[-2]=(uint8_t)(v>>8);
            end[-1]=(uint8_t)(v^(v>>8));
            check_step(c,out);
        }
        for (unsigned i=1;i<=272;i++) end[-(int)i]=(uint8_t)(i*79u);
        for (unsigned last=0;last<=255;last++) {
            c.instrument.envelope_end=(uint8_t)last;
            for (unsigned table=0;table<=255;table++) {
                c.instrument.table_end=(uint8_t)table;
                c.instrument.envelope_loop=(uint8_t)(table+1);
                c.instrument.size=272;
                c.instrument.data=end-272;
                c.offset=last;
                c.looped=(table&1)!=0;
                check_step(c,out);
                c.offset=table+1;
                c.instrument.envelope_loop=(uint8_t)last;
                check_step(c,out);
            }
        }
        /* Every byte offset, including wrapped steps crossing the physical
         * v0 table, against every possible truncated prefix. */
        for (unsigned size=0;size<=272;size++) {
            c.instrument.data=end-size;
            c.instrument.size=size;
            c.instrument.table_end=15;
            c.instrument.envelope_loop=19;
            for (unsigned at=0;at<=256;at++) {
                c.offset=at;
                c.looped=(at&1)!=0;
                for (unsigned last=252;last<=255;last++) {
                    c.instrument.envelope_end=(uint8_t)last;
                    check_step(c,out);
                }
            }
            c.offset=SIZE_MAX;
            check_step(c,out);
        }
    }
    assert(guard[page-sizeof *out-1]==0x57);
    assert(!munmap(guard,2*page));
    printf("PASS RMT NASM envelopes: %u checks, %u decoded, guarded input/output\n",
           envelope_checks,envelope_ok);
}

void sauti_rmt_mono_s16(void *,int16_t (*)[2],size_t);

static void mono_test(uint8_t *src_end,size_t page)
{
    uint8_t *out=mmap(NULL,2*page,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    assert(out!=MAP_FAILED && !mprotect(out+page,page,PROT_NONE));
    for (size_t n=0;n<=128;++n) {
        int16_t (*src)[2]=(void *)(src_end-4*n);
        uint8_t *dst=out+page-2*n;
        for (unsigned base=0;base<65536;base+=128) {
            for (size_t i=0;i<n;++i) {
                src[i][0]=(int16_t)((int)(base+i)-32768);
                src[i][1]=(int16_t)~src[i][0];
            }
            dst[-1]=0x55;
            sauti_rmt_mono_s16(dst,src,n);
            assert(dst[-1]==0x55);
            for (size_t i=0;i<n;++i)
                assert(!memcmp(dst+2*i,&src[i][0],2));
        }
    }
    assert(!munmap(out,2*page));
    puts("PASS RMT4 NASM mono S16: 0..128 frames, all 65536 values, guarded input/output");
}

int rmt_modulate_nasm(Atari8RmtVoice *);
static unsigned mod_checks, mod_errors;

static int compare_modulation(Atari8RmtVoice *voice)
{
    Atari8RmtVoice other;
    memcpy(&other,voice,sizeof other);
    int expected=atari8_rmt_modulate(voice);
    int actual=rmt_modulate_nasm(&other);
    assert(expected==actual);
    assert(!memcmp(&other,voice,sizeof other));
    mod_checks++;
    if (expected==ATARI8_RMT_MODULATION_ERROR) mod_errors++;
    return expected;
}

static void modulation_test(uint8_t *end)
{
    for (unsigned i=1;i<=256;i++) end[-(int)i]=(uint8_t)(i*71u);
    for (unsigned legacy=0;legacy<=1;legacy++) {
        for (unsigned last=0;last<=255;last++) {
            size_t size=last+1;
            if (legacy && last>=12) size-=12;
            for (unsigned pos=0;pos<=255;pos++) {
                for (unsigned mode=0;mode<6;mode++) {
                    Atari8RmtVoice v={0};
                    Atari8RmtInstrument *ins=&v.envelope.instrument;
                    ins->legacy_v0=legacy!=0;
                    ins->table_end=(uint8_t)last;
                    ins->table_loop=(uint8_t)(mode==2 ? 11 : mode==3 ? last+1 : last);
                    ins->table_control=(uint8_t)pos;
                    ins->size=size-(mode==1);
                    ins->data=mode==4 ? NULL : end-ins->size;
                    v.table_offset=(uint8_t)pos;
                    v.table_ticks=mode==5 ? 1 : 0;
                    v.table_value=253;
                    compare_modulation(&v);
                }
            }
        }
        for (unsigned control=0;control<=255;control++) {
            Atari8RmtVoice v={0};
            Atari8RmtInstrument *ins=&v.envelope.instrument;
            ins->legacy_v0=legacy!=0;
            ins->table_end=15;
            ins->table_loop=13;
            ins->table_control=(uint8_t)control;
            ins->size=legacy ? 4 : 16;
            ins->data=end-ins->size;
            ins->vibrato=(uint8_t)(control%4);
            ins->frequency_shift=(uint8_t)control;
            v.table_offset=12;
            v.effects_enabled=true;
            v.effect_delay=(uint8_t)control;
            for (unsigned tick=0;tick<640;tick++)
                assert(compare_modulation(&v)!=ATARI8_RMT_MODULATION_ERROR);
        }
    }
    for (unsigned level=0;level<=255;level++)
        for (unsigned phase=0;phase<=255;phase++)
            for (unsigned delay=0;delay<4;delay++) {
                Atari8RmtVoice v={0};
                v.table_ticks=255;
                v.effects_enabled=delay!=3;
                v.effect_delay=delay%3;
                v.envelope.instrument.frequency_shift=255;
                v.envelope.instrument.vibrato=(uint8_t)level;
                v.vibrato_phase=(uint8_t)phase;
                compare_modulation(&v);
            }
    printf("PASS RMT NASM/C: %u modulation ticks, %u rejected\n",mod_checks,mod_errors);
}

int main(void)
{
    long page=sysconf(_SC_PAGESIZE);
    assert(page>=512);
    uint8_t *base=mmap(NULL,2*page,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    assert(base!=MAP_FAILED && !mprotect(base+page,page,PROT_NONE));
    modulation_test(base+page);
    envelope_test(base+page,(size_t)page);
    mono_test(base+page,(size_t)page);
    uint8_t *p=base+page-256;
    assert(rmt_row_nasm(NULL,NULL)==ATARI8_RMT_BAD_FORMAT);
    for(unsigned stale=0;stale<=1;++stale){
        compare(NULL,2,0,stale,0,false);
        compare(NULL,256,255,stale,0,false);
        compare(NULL,0,0,stale,11,false);
        compare(NULL,0,0,stale,0,true);
        compare(p,0,0,stale,0,false);
        compare(p,256,SIZE_MAX,stale,0,false);
        for(unsigned op=0;op<256;op++){
            p[255]=(uint8_t)op;
            compare(p+255,1,0,stale,0,false);
            for(unsigned arg=0;arg<256;arg++){
                p[254]=(uint8_t)op; p[255]=(uint8_t)arg;
                compare(p+254,2,0,stale,0,false);
                p[255]=(uint8_t)op; p[0]=(uint8_t)arg;
                compare(p,256,255,stale,0,false);
            }
        }
        const uint8_t chain[]={0x3f,1,0xbf,5,0xff,0x7f,211,0x81,7};
        compare(chain,sizeof chain,0,stale,0,false);
        const uint8_t cycle[]={0x3f,55,0xbf,0};
        compare(cycle,sizeof cycle,0,stale,0,false);
        const uint8_t broken[]={0x7f,31,0xbf,4};
        compare(broken,sizeof broken,0,stale,0,false);
    }
    assert(!munmap(base,2*page));
    printf("PASS RMT NASM/C: %u cursor and row comparisons\n",checks);
    return 0;
}
