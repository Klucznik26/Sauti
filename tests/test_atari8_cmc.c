/* Song control, notes and stereo commands on small synthetic modules. */
#include "../src/decoders/retro/atari8/atari8_cmc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
enum { BASE=0x3000, SIZE=0x600 };
static uint8_t m[SIZE]; static Atari8CmcPitch pitch; static Atari8CmcPlayer p,work;
static void order(unsigned row,unsigned a,unsigned b,unsigned c)
{ m[0x200+row]=(uint8_t)a; m[0x255+row]=(uint8_t)b; m[0x2aa+row]=(uint8_t)c; }
static void pattern(unsigned number,unsigned offset)
{ m[0x14+number]=(uint8_t)offset; m[0x54+number]=(uint8_t)((BASE+offset)>>8); }
static void fresh(void)
{
    memset(m,0,sizeof m); m[0x13]=2; memset(m+0x54,255,64); memset(m+0x200,255,0x200);
    for (unsigned i=0;i<256;++i) { pitch.normal[i]=(uint8_t)i; pitch.bass[i]=(uint8_t)(i+100); pitch.wide[i]=(uint8_t)(255-i); }
    /* pattern 0: instrument 0, note 5, wait to the end; 1: note 6 */
    pattern(0,0x400); m[0x400]=0; m[0x401]=0x45; m[0x402]=0xbe;
    pattern(1,0x410); m[0x410]=0; m[0x411]=0x46; m[0x412]=0xbe;
    m[0x95]=0xa0; memset(m+0x130,0xaa,8);     /* pure tone, volume 10 */
}
static void open_song(Atari8CmcVariant variant,unsigned song)
{ CHECK(atari8_cmc_open(&p,m,SIZE,BASE,variant,song,&pitch)==ATARI8_CMC_OK); }
static void ticks(unsigned n) { while (n--) CHECK(atari8_cmc_tick(&p)); }
static void control(void)
{
    fresh(); order(0,0,255,255); order(1,1,255,255); order(2,0x9f,0,255); open_song(ATARI8_CMC_MONO,0);
    ticks(1); CHECK(p.registers[0]==5 && p.registers[1]==0xaa && !p.registers[8]);
    ticks(127); CHECK(p.registers[0]==5); ticks(1); CHECK(p.registers[0]==6);      /* 64 rows of 2 calls */
    ticks(128); CHECK(p.registers[0]==5 && p.row==0);                              /* jump to row 0 */
    m[0x402]=0xae; open_song(ATARI8_CMC_THREE_FOUR,0); ticks(96); CHECK(p.registers[0]==5); ticks(1); CHECK(p.registers[0]==6); m[0x402]=0xbe;
    order(1,0xcf,3,255); order(2,1,255,255); order(3,0x8f,255,255); open_song(ATARI8_CMC_MONO,0);
    ticks(129); CHECK(p.tempo==3 && p.registers[0]==6); ticks(192); CHECK(p.stopped && p.voice[0].state==0x80);
    order(1,0xaf,1,255); open_song(ATARI8_CMC_MONO,0); ticks(129); CHECK(p.row==0 && p.registers[0]==5);
    order(1,0xbf,2,255); order(3,1,255,255); open_song(ATARI8_CMC_MONO,0); ticks(129); CHECK(p.row==3 && p.registers[0]==6);
    order(1,254,255,255); order(2,1,255,255); open_song(ATARI8_CMC_MONO,0); ticks(129); CHECK(p.row==2);
    /* loop of one row, three passes */
    order(0,0xdf,1,3); order(1,0,255,255); order(2,1,255,255); open_song(ATARI8_CMC_MONO,0);
    ticks(1); CHECK(p.row==1); ticks(128); CHECK(p.row==1); ticks(128); CHECK(p.row==1); ticks(128); CHECK(p.row==2);
    /* second song starts after a separator; the third returns to its start */
    order(0,0,255,255); order(1,0x8f,255,255); order(2,1,255,255); order(3,0xef,255,255);
    order(4,0xfe,255,255); order(5,0x8f,255,255); order(6,0x9f,2,255);
    open_song(ATARI8_CMC_MONO,1); CHECK(atari8_cmc_songs(&p,&work)==3); order(4,255,255,255);
    ticks(1); CHECK(p.row==2 && p.registers[0]==6); ticks(128); CHECK(p.row==2);
    CHECK(atari8_cmc_open(&p,m,SIZE,BASE,ATARI8_CMC_MONO,90,&pitch)==ATARI8_CMC_OUT_OF_RANGE);
    for (unsigned i=0;i<85;++i) order(i,0xbf,0x80,255);
    CHECK(atari8_cmc_open(&p,m,SIZE,BASE,ATARI8_CMC_MONO,0,&pitch)==ATARI8_CMC_OUT_OF_RANGE);
    order(0,0,255,255); open_song(ATARI8_CMC_MONO,0); ticks(128); CHECK(!atari8_cmc_tick(&p) && !atari8_cmc_tick(&p));
    puts("PASS: CMC order list, tempo, loops and songs");
}
static void sounds(void)
{
    static const uint8_t expected[8][9]={   /* note 5, transposed by 1, second note +2, volume 10 */
        {6,0xaa,0,0,0,0,8,0,0},{6,0xaa,0,0,0,0,8,0,0},{6,0xaa,0,0,0,0,8,0,0},{106,0xaa,0,0,0,0,108,0,0},
        {6,0xaa,0,0,0,0,8,0xaa,0},{0,0,6,0xaa,0,0,7,0,2},{0,0,6,0xaa,0,0,7,0xaa,2},{0,0,0,0,243,0,242,0xaa,0x28}};
    for (unsigned type=0;type<8;++type) {
        fresh(); order(0,0,255,255); m[0x95]=(uint8_t)(0xa0|type); m[0x96]=0x12; open_song(ATARI8_CMC_MONO,0); ticks(1);
        if (memcmp(p.registers,expected[type],9)) {
            fprintf(stderr,"type %u:",type); for (unsigned i=0;i<9;++i) fprintf(stderr," %u",p.registers[i]); fputc('\n',stderr); exit(1);
        }
    }
    fresh(); order(0,0,255,255); m[0x98]=0x40; m[0x94]=0x21; open_song(ATARI8_CMC_MONO,0); /* alternate sound in the second step */
    ticks(1); CHECK(p.registers[0]==5); ticks(1); CHECK(p.registers[0]==7 && p.registers[1]==0xaa); ticks(1); CHECK(p.registers[0]==5);
    fresh(); order(0,0,255,255); m[0x97]=3; open_song(ATARI8_CMC_MONO,0);                  /* one step down every three calls */
    ticks(15); CHECK(p.registers[1]==0xaa); ticks(2); CHECK(p.registers[1]==0xaa); ticks(1); CHECK(p.registers[1]==0xa9);
    ticks(3); CHECK(p.registers[1]==0xa8); ticks(60); CHECK(p.registers[1]==0xa0);
    puts("PASS: CMC sound types, alternate sound and fading");
}
static void stereo(void)
{
    fresh(); order(0,0x87,8,4); order(1,0xa7,1,255); order(2,0,255,255); m[0x302]=1; open_song(ATARI8_CMC_STEREO,0); ticks(1);
    CHECK(p.registers[0]==5 && p.registers[9]==6 && p.level[0]==8 && p.level[1]==4 && p.twice==1);
    CHECK((p.registers[1]&15)==5 && (p.registers[10]&15)==3 && p.voice[0].step==2);
    fresh(); order(0,0,255,255); order(1,0x97,2,1); order(2,1,255,255); open_song(ATARI8_CMC_STEREO,0);
    ticks(128); ticks(3+50); CHECK(p.registers[0]==6 || p.row==1); ticks(1); CHECK(p.registers[0]==6);
    order(1,0xb7,1,255); open_song(ATARI8_CMC_STEREO,0); ticks(128); CHECK(!atari8_cmc_tick(&p) && p.broken);
    /* A mono editor with the same commands (Prodigy); $xF stays a plain command. */
    fresh(); order(0,0xa7,1,255); order(1,0x87,8,255); order(2,0,255,255); order(3,0x9f,2,255); open_song(ATARI8_CMC_MONO,0); ticks(1);
    CHECK(p.twice==1 && p.level[0]==8 && p.level[1]==8 && p.row==2 && p.voice[0].step==2 && (p.registers[1]&15)==5);
    order(0,0xaf,1,255); CHECK(atari8_cmc_open(&p,m,SIZE,BASE,ATARI8_CMC_MONO,0,&pitch)==ATARI8_CMC_OUT_OF_RANGE);
    puts("PASS: CMC stereo, side volume, double speed instruments and pause");
}
/* Order and distances of the register writes, traced on the original players. */
static void writes(void)
{
    static const uint8_t order_of[9]={6,7,4,5,2,3,0,1,8};
    uint8_t reg,value; uint32_t at,last;
    for (unsigned stereo=0;stereo<2;++stereo) for (unsigned twice=0;twice<2;++twice) {
        fresh(); order(0,twice ? 0xa7 : 0,1,255); order(1,0,255,255); m[0x300]=m[0x301]=0;
        open_song(stereo ? ATARI8_CMC_STEREO : ATARI8_CMC_MONO,0); ticks(1); last=0;
        unsigned size=stereo ? 18 : 9; CHECK(p.twice==twice && atari8_cmc_writes(&p)==size*(twice+1));
        for (unsigned i=0;i<size*(twice+1);++i) {
            at=atari8_cmc_write(&p,i,&reg,&value);
            CHECK(reg==order_of[i%9]+9*(i%size/9) && (i ? at>last : !at)); last=at;
            CHECK(value==(i<size*twice ? p.first : p.registers)[reg]);
        }
        CHECK(last==(stereo ? 695u : 296u)+(twice ? stereo ? 2542u : 748u : 0u));
        /* the envelope moves between the passes, so the first one is really different */
        if (twice) { m[0x130]=0xa3; open_song(stereo ? ATARI8_CMC_STEREO : ATARI8_CMC_MONO,0); ticks(1); CHECK(p.first[1]!=p.registers[1]); }
    }
    puts("PASS: CMC order and time of register writes");
}
static void lengths(void)
{
    uint32_t calls,loop;
    fresh(); order(0,0,255,255); order(1,1,255,255); order(2,0x9f,1,255); open_song(ATARI8_CMC_MONO,0);
    CHECK(atari8_cmc_length(&p,&work,100000,&calls,&loop) && calls==256 && loop==128);
    /* a finished repeat must not look like a different state */
    order(1,0xdf,1,2); order(2,1,255,255); order(3,0x9f,0,255); open_song(ATARI8_CMC_MONO,0);
    CHECK(atari8_cmc_length(&p,&work,100000,&calls,&loop) && calls==384 && loop==384);
    CHECK(!atari8_cmc_length(&p,&work,383,&calls,&loop));
    /* stop: the sound fades by one step in three calls; without decay the end is the command */
    fresh(); order(0,0,255,255); order(1,0x8f,255,255); m[0x97]=3; m[0x137]=0xfa; open_song(ATARI8_CMC_MONO,0);
    CHECK(atari8_cmc_length(&p,&work,100000,&calls,&loop) && calls==129 && !loop);
    order(0,0xcf,1,255); order(1,0,255,255); order(2,0x8f,255,255); m[0x97]=9; open_song(ATARI8_CMC_MONO,0);
    CHECK(atari8_cmc_length(&p,&work,100000,&calls,&loop) && calls>65 && calls<65+91 && !loop);
    m[0x97]=0; open_song(ATARI8_CMC_MONO,0); CHECK(atari8_cmc_length(&p,&work,100000,&calls,&loop) && calls==65 && !loop);
    puts("PASS: CMC song length, loops and fade out");
}
static void files(void)
{
    static uint8_t f[SIZE+6]={255,255,0,0x30,0xff,0x35}; const uint8_t *module; size_t size; uint16_t address;
    fresh(); memcpy(f+6,m,SIZE);
    CHECK(atari8_cmc_file(f,sizeof f,&module,&size,&address)==ATARI8_CMC_OK && module==f+6 && size==SIZE && address==BASE);
    CHECK(atari8_cmc_file(f,sizeof f-1,&module,&size,&address)==ATARI8_CMC_BAD_FORMAT);
    for (size_t n=0;n<6;++n) CHECK(atari8_cmc_file(f,n,&module,&size,&address)==ATARI8_CMC_BAD_FORMAT);
    f[5]=0x2f; CHECK(atari8_cmc_file(f,sizeof f,&module,&size,&address)==ATARI8_CMC_BAD_FORMAT);
    CHECK(atari8_cmc_open(&p,m,0x2ff,BASE,ATARI8_CMC_MONO,0,&pitch)==ATARI8_CMC_BAD_FORMAT);
    CHECK(atari8_cmc_open(&p,m,0x3ff,BASE,ATARI8_CMC_STEREO,0,&pitch)==ATARI8_CMC_BAD_FORMAT);
    CHECK(atari8_cmc_open(&p,m,SIZE,65536-SIZE+1,ATARI8_CMC_MONO,0,&pitch)==ATARI8_CMC_BAD_FORMAT);
    puts("PASS: CMC file bounds");
}
int main(void) { control(); sounds(); stereo(); writes(); lengths(); files(); return 0; }
