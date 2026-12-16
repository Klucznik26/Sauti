#ifndef ATARI8_MPT_MEMORY_H
#define ATARI8_MPT_MEMORY_H
#include "atari8_mpt_engine.h"
#include <string.h>
/* Shared physical storage, not a CPU, allocator or implicit whole RAM. */
typedef struct { uint8_t bytes[256]; } Atari8MptZeroPage;
/* Explicit cold image after INIT 0/3/2. Those INITs only change FE/FF in ZP.
 * NULL means declared zero cold RAM. Musical state must agree with the
 * supplied workspace; this operation does not seed instruments/executors. */
static inline Atari8MptResult atari8_mpt_zero_page_open_mode0(Atari8MptZeroPage *s,
    const uint8_t initial[256],uint16_t bank_header)
{
    if(!s)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptZeroPage next={0};if(initial)memcpy(next.bytes,initial,256);
    next.bytes[0xfe]=(uint8_t)bank_header;next.bytes[0xff]=(uint8_t)(bank_header>>8);
    *s=next;return ATARI8_MPT_OK;
}
/* Internal common projection. mode: 0 ordinary four voices, 1 MD1 owner,
 * 2 MD2 normal voices 1/0. live describes physical instrument pointers.
 * Only address/envelope metadata is read; no module image is required. */
static inline Atari8MptResult atari8_mpt_zero_page_play_state(Atari8MptZeroPage *s,
    const Atari8Mpt *module,const Atari8MptInstrument *instrument,
    const Atari8MptSequenceFrame *control,const Atari8MptInstrumentFrame *registers,
    uint8_t live,unsigned mode)
{
    if(!s||!module||!instrument||!control||!registers||
       mode>2u||live>15u)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptZeroPage next=*s;uint16_t address=0;
    if(control->stopped){
        if(control->stop_channel>=4u)return ATARI8_MPT_BAD_FORMAT;
        address=module->tracks[control->stop_channel].address;
    }else for(int ch=mode==2?1:3;ch>=0;--ch){
        const Atari8MptChannel *voice=&control->channels[ch];
        if(voice->instrument>=32u)return ATARI8_MPT_BAD_FORMAT;
        address=(live&(1u<<ch))?module->instruments[voice->instrument].address:0;
        if((control->flags[ch]&ATARI8_MPT_EVENT_NOTE)&&(mode!=1||voice->instrument!=31u)){
            next.bytes[0xee]=(uint8_t)address;next.bytes[0xef]=(uint8_t)(address>>8);
        }
        next.bytes[0xf0u+ch]=instrument->envelopes[ch].audctl;
        if(mode==1||registers->envelopes[ch].active)
            next.bytes[0xf4u+ch]=instrument->envelopes[ch].offset;
    }
    next.bytes[0xec]=(uint8_t)address;next.bytes[0xed]=(uint8_t)(address>>8);
    *s=next;return ATARI8_MPT_OK;
}
/* A successful completed mode-0 PLAY only. No sampler advances, bank reads,
 * stack/driver bytes or PCM. Source/result must describe the same call;
 * failed operations leave the full physical page unchanged. */
static inline Atari8MptResult atari8_mpt_zero_page_mode0_play(Atari8MptZeroPage *s,
    const Atari8MptEngine *after,const Atari8MptEngineFrame *frame)
{
    if(!after||!frame||!after->sequence.module)return ATARI8_MPT_BAD_FORMAT;
    uint8_t live=0;
    for(unsigned ch=0;ch<4;++ch){
        if(frame->control.channels[ch].instrument_selected)live|=(uint8_t)(1u<<ch);
    }
    return atari8_mpt_zero_page_play_state(s,after->sequence.module,&after->instrument,
        &frame->control,&frame->registers,live,0);
}
/* INIT 5 leaves ZP intact. INIT 6 changes only ADRS1 to the real resident
 * idle byte; it retains fraction, end page, drum pointer/pages and workspace.
 * This is not an executor initialization or a warm-state validator. */
static inline Atari8MptResult atari8_mpt_zero_page_mode0_sampler_init(Atari8MptZeroPage *s,
    unsigned command,uint16_t idle_address)
{
    if(!s)return ATARI8_MPT_BAD_FORMAT;
    if(command!=5&&command!=6)return ATARI8_MPT_UNSUPPORTED;
    if(command==6){s->bytes[0xfa]=(uint8_t)idle_address;s->bytes[0xfb]=(uint8_t)(idle_address>>8);}
    return ATARI8_MPT_OK;
}
static inline bool atari8_mpt_zero_page_read(const Atari8MptZeroPage *s,
    uint16_t address,uint8_t *out)
{
    if(!s||!out||address>=256u)return false;
    *out=s->bytes[address];return true;
}
#endif
