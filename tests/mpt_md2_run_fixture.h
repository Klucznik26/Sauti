#ifndef MPT_MD2_RUN_FIXTURE_H
#define MPT_MD2_RUN_FIXTURE_H
#include "../src/decoders/retro/atari8/atari8_mpt_md2_run.h"
#include "mpt_md2_fixture.h"
typedef struct {unsigned ntsc,refresh,lines,delay,rate,nonlinear,phase,partial;} Md2RunCase;
static const Md2RunCase md2_run_cases[]={
    {0,0,37,17,48000,0,0,0},{0,1,37,113,8000,1,17,0},
    {1,0,312,74,44100,0,0,0},{1,1,262,0,192000,1,113,0},
    {0,1,1,0,48000,0,0,0},{0,0,73,35,192000,1,113,0},
    {1,1,37,111,48000,1,104,0},{0,1,312,417,48000,1,114,0},
    {0,1,37,0,48000,1,0,1},{1,1,37,0,48000,1,113,2}
};
static inline size_t md2_run_music(uint8_t music[4096],unsigned mode,unsigned partial)
{
    if(!partial)return mode?mpt_md2_player_music(music,true):mpt_md2_control_music(music);
    const uint8_t quiet[]={0xfe,0xfe,0xfe,0xfe,0xfe,0xfe};
    const uint8_t stop[]={0xfe,0xfe,0xfe,0xfe,0xfe,0xd1,0xfe};
    const uint8_t melody[]={0x40,0xc3,1,0x41,0xfe,0xc0,0xfe,0x4f,5,0x40,6,0xfe};
    const uint8_t *patterns[]={stop,quiet,melody,quiet};
    const size_t sizes[]={sizeof stop,sizeof quiet,sizeof melody,sizeof quiet};
    const uint8_t tracks[4][8]={{0,0,0xfe,0},{1,0,0xfe,0},{2,4,0xfe,0},{3,0,0xfe,0}};
    return mpt_sequence_fixture(music,patterns,sizes,tracks,6,1);
}
static inline size_t md2_run_finite_music(uint8_t music[4096])
{
    const uint8_t row[]={0xfe},*patterns[]={row,row,row,row};
    const size_t sizes[]={1,1,1,1};
    const uint8_t tracks[4][8]={{0,0,0,0,0,0,0,0},{1,0,1,0,1,0,1,0},
        {2,0,2,0,2,0,2,0},{3,0,3,0,3,0,3,0}};
    return mpt_sequence_fixture(music,patterns,sizes,tracks,1,2);
}
typedef struct {uint64_t pcm,event,state,frames,writes,calls,end;} Md2RunStats;
static inline uint64_t md2_run_hash(uint64_t h,uint64_t word)
{return (h^word)*UINT64_C(1099511628211);}
static inline Md2RunStats md2_run_stats(void)
{Md2RunStats s={UINT64_C(14695981039346656037),UINT64_C(14695981039346656037),UINT64_C(14695981039346656037),0,0,0,0};return s;}
static inline void md2_run_pcm(Md2RunStats *s,const int16_t pcm[2])
{for(unsigned i=0;i<2;++i)s->pcm=md2_run_hash(s->pcm,(uint16_t)pcm[i]);++s->frames;}
static inline void md2_run_event(Md2RunStats *s,uint64_t cycle,uint16_t address,uint8_t value)
{s->event=md2_run_hash(md2_run_hash(md2_run_hash(s->event,cycle),address),value);++s->writes;}
static inline void md2_run_tables(uint8_t low[60],uint8_t high[60],uint8_t dac[256])
{
    for(unsigned i=0;i<60;++i){low[i]=(uint8_t)(128u+23u*i);high[i]=(uint8_t)(i%3u);}
    for(unsigned row=0;row<16;++row)for(unsigned i=0;i<16;++i)
        dac[16u*row+i]=(uint8_t)(0x10|(8+((int)(2u*i)-15)*(int)row/30));
}
/* Explicit cold test RAM, not a production fallback. The driver/stack/live
 * workspace are deliberately unavailable. Only immutable image regions and
 * untouched $00..$EB can be used without the optional original RAM oracle. */
typedef struct {const uint8_t *image;} Md2RunGuest;
static inline bool md2_run_guest(void *context,uint16_t address,uint64_t cycle,uint8_t *value)
{
    const Md2RunGuest *g=context;(void)cycle;
    if(address<0xecu||(address>=0x3000u&&address<0xd000u)){
        *value=g->image[address];return true;}
    return false;
}
static inline void md2_run_state(Md2RunStats *stats,const Atari8MptMd2Run *s)
{
    const Atari8MptMd2Exec *e=&s->sampler;
    const Atari8MptMd2Melody *m=&e->sampler.melody;const Atari8MptMd2Drum *d=&e->sampler.drum;
    const uint64_t words[]={e->cycle,e->pc,e->a,e->x,e->y,e->flags,
        m->address,m->fraction,m->step,m->end_page,d->address,d->pages,
        e->upper_write?0x8du:0xadu,e->lower_write?0x8du:0xadu,e->mode,e->volume_address,
        s->next_play,s->music_stopped};
    for(unsigned i=0;i<sizeof words/sizeof words[0];++i)stats->state=md2_run_hash(stats->state,words[i]);
}
#endif
