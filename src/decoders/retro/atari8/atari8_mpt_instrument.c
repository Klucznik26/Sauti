/* Independent value/state model, externally checked against original code. */
#include "atari8_mpt_instrument.h"
#include "atari8_mpt_kernels.h"
#include <string.h>

static Atari8MptResult frequency_tick(Atari8MptFrequency *s,const Atari8Mpt *m,
    const Atari8MptChannel *voice,uint8_t events,const Atari8MptEnvelopeFrame *env,
    unsigned ch,uint8_t call,const uint8_t *random,uint8_t *extra)
{
    if (!env->active) return ATARI8_MPT_OK;
    const uint8_t *p=m->instruments[voice->instrument].data;
    if (!p) return ATARI8_MPT_BAD_FORMAT;
    size_t available=atari8_mpt_instrument_available(m,voice->instrument);
    if (events&ATARI8_MPT_EVENT_NOTE) {
        if (available<34) return ATARI8_MPT_BAD_FORMAT;
        uint16_t setup=(uint16_t)(p[32]|((unsigned)p[33]<<8));
        sauti_mpt_note(s,m->frequency_tables,voice->pitch,setup);
    }
    if (env->action) {
        if (env->action==7 && !random) return ATARI8_MPT_UNSUPPORTED;
        uint16_t command=(uint16_t)(env->action|((unsigned)env->parameter<<8));
        *extra|=sauti_mpt_action(s,m->frequency_tables,voice->pitch,command,ch,random ? *random : 0);
        return ATARI8_MPT_OK; /* actions suspend transpose/modulation/delay */
    }
    unsigned index=36u+s->transpose_phase;
    if (index>=available) return ATARI8_MPT_BAD_FORMAT;
    sauti_mpt_transpose(s,m->frequency_tables,voice->pitch,p[index],call);
    return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_instrument_open(Atari8MptInstrument *s,const Atari8Mpt *module)
{
    if (!s || !module || !module->data || !module->frequency_tables) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptInstrument next={0}; next.module=module;
    for (unsigned ch=0;ch<4;++ch) {
        Atari8MptResult r=atari8_mpt_envelope_open(&next.envelopes[ch],module);
        if (r!=ATARI8_MPT_OK) return r;
    }
    *s=next; return ATARI8_MPT_OK;
}
static Atari8MptResult instrument_tick(Atari8MptInstrument *s,
    const Atari8MptSequenceFrame *control,const uint8_t random[4],
    const Atari8MptBassTable *bass,Atari8MptInstrumentFrame *out,unsigned highest)
{
    if (!s || !s->module || !control || !out) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptInstrument next=*s; Atari8MptInstrumentFrame frame={0};
    next.call_phase=control->stopped ? 0 : (uint8_t)(next.call_phase+1u);
    if (control->stopped) { memset(next.channels,0,sizeof next.channels); highest=3; }
    /* In mode 2, skipped normal voices keep physical VOLUME/AUDZER latches
     * left by mode-0 PLAY. AUDCTL still ORs all four AUDZER bytes. */
    for(unsigned ch=highest+1u;ch<4;++ch){
        frame.envelopes[ch].volume=next.envelopes[ch].volume;
        frame.envelopes[ch].audctl=next.envelopes[ch].audctl;
    }
    for (int ch=(int)highest;ch>=0;--ch) {
        const Atari8MptChannel *voice=&control->channels[ch];
        Atari8MptResult r=atari8_mpt_envelope_tick(&next.envelopes[ch],voice,control->flags[ch],control->stopped,&frame.envelopes[ch]);
        if (r!=ATARI8_MPT_OK) return r;
        if (control->stopped) continue;
        r=frequency_tick(&next.channels[ch],s->module,voice,control->flags[ch],
            &frame.envelopes[ch],(unsigned)ch,next.call_phase,random ? &random[ch] : NULL,&frame.audctl);
        if (r!=ATARI8_MPT_OK) return r;
        uint8_t filter=ch==0 ? 4u : (ch==1 ? 2u : 0);
        if (frame.envelopes[ch].audctl&filter) {
            const uint8_t *p=s->module->instruments[voice->instrument].data;
            size_t available=atari8_mpt_instrument_available(s->module,voice->instrument);
            if (available<=40) return ATARI8_MPT_BAD_FORMAT;
            next.channels[ch+2].frequency=sauti_mpt_filter(&next.channels[ch],s->module->frequency_tables,p[40]);
        }
    }
    if (!control->stopped && (frame.envelopes[1].audctl&0x10u)) {
        unsigned pitch=next.channels[1].pitch;
        if (!bass || !bass->low || !bass->high || bass->count>256 || pitch>=bass->count)
            return ATARI8_MPT_UNSUPPORTED;
        next.channels[0].frequency=bass->low[pitch]; next.channels[1].frequency=bass->high[pitch];
    }
    for (unsigned ch=0;ch<4;++ch) {
        frame.audf[ch]=next.channels[ch].frequency; frame.audc[ch]=frame.envelopes[ch].volume;
        frame.audctl|=frame.envelopes[ch].audctl;
    }
    *s=next; *out=frame; return ATARI8_MPT_OK;
}

Atari8MptResult atari8_mpt_instrument_tick(Atari8MptInstrument *s,
    const Atari8MptSequenceFrame *control,const uint8_t random[4],
    const Atari8MptBassTable *bass,Atari8MptInstrumentFrame *out)
{
    return instrument_tick(s,control,random,bass,out,3);
}
Atari8MptResult atari8_mpt_instrument_tick_md2(Atari8MptInstrument *s,
    const Atari8MptSequenceFrame *control,const uint8_t random[4],
    const Atari8MptBassTable *bass,Atari8MptInstrumentFrame *out)
{
    if (!s || !s->module) return ATARI8_MPT_BAD_FORMAT;
    if (s->module->variant!=ATARI8_MPT_MD2) return ATARI8_MPT_UNSUPPORTED;
    return instrument_tick(s,control,random,bass,out,1);
}
