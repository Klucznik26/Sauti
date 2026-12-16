#include "atari8_mpt_engine.h"

Atari8MptResult atari8_mpt_engine_open_mode0(Atari8MptEngine *s,
    const Atari8Mpt *module,unsigned start_position,uint64_t call_limit)
{
    if (!s || !module) return ATARI8_MPT_BAD_FORMAT;
    if (module->variant!=ATARI8_MPT_MPT && module->variant!=ATARI8_MPT_MPD &&
        module->variant!=ATARI8_MPT_MD1 && module->variant!=ATARI8_MPT_MD2)
        return ATARI8_MPT_UNSUPPORTED;
    Atari8MptEngine next={0};
    Atari8MptResult r=atari8_mpt_sequence_open(&next.sequence,module,start_position,call_limit);
    if (r!=ATARI8_MPT_OK) return r;
    r=atari8_mpt_instrument_open(&next.instrument,module);
    if (r!=ATARI8_MPT_OK) return r;
    *s=next; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_engine_open(Atari8MptEngine *s,
    const Atari8Mpt *module,unsigned start_position,uint64_t call_limit)
{
    if (!s || !module) return ATARI8_MPT_BAD_FORMAT;
    if (module->variant!=ATARI8_MPT_MPT && module->variant!=ATARI8_MPT_MPD)
        return ATARI8_MPT_UNSUPPORTED;
    return atari8_mpt_engine_open_mode0(s,module,start_position,call_limit);
}
Atari8MptResult atari8_mpt_engine_step(Atari8MptEngine *s,
    const uint8_t random[4],const Atari8MptBassTable *bass,Atari8MptEngineFrame *out)
{
    if (!s || !out || !s->sequence.module ||
        s->sequence.module!=s->instrument.module) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptEngine next=*s; Atari8MptEngineFrame frame={0};
    Atari8MptResult r=atari8_mpt_sequence_step(&next.sequence,&frame.control);
    if (r==ATARI8_MPT_EOF) {
        /* Only the finite end policy may have updated sequence metadata. */
        s->sequence=next.sequence; return r;
    }
    if (r!=ATARI8_MPT_OK) return r;
    r=atari8_mpt_instrument_tick(&next.instrument,&frame.control,random,bass,&frame.registers);
    if (r!=ATARI8_MPT_OK) return r;
    frame.bass_pitch=next.instrument.channels[1].pitch;
    if (frame.control.stopped) {
        for (unsigned i=0;i<9;++i)
            frame.writes[i]=(Atari8MptWrite){(uint16_t)(0xd208u-i),0};
        frame.write_count=9;
    } else {
        frame.writes[0]=(Atari8MptWrite){0xd20f,3};
        for (unsigned ch=0;ch<4;++ch) {
            frame.writes[1+ch]=(Atari8MptWrite){(uint16_t)(0xd200u+ch*2u),frame.registers.audf[ch]};
            frame.writes[5+ch]=(Atari8MptWrite){(uint16_t)(0xd201u+ch*2u),frame.registers.audc[ch]};
        }
        frame.writes[9]=(Atari8MptWrite){0xd208,frame.registers.audctl};
        frame.write_count=10;
    }
    *s=next; *out=frame; return ATARI8_MPT_OK;
}

static unsigned branch_page_cross(uint16_t play,unsigned after,unsigned target)
{
    uint16_t a=(uint16_t)(play+after), b=(uint16_t)(play+target);
    return (a&0xff00u)!=(b&0xff00u);
}
Atari8MptResult atari8_mpt_engine_write_offsets(const Atari8MptEngineFrame *frame,
    uint16_t play_address,uint16_t bass_low_address,uint16_t bass_high_address,uint16_t offsets[10])
{
    if (!frame || !offsets) return ATARI8_MPT_BAD_FORMAT;
    uint16_t result[10]={0};
    /* Offsets are relative to PLAY=$0503 in the original code: BEQ W1
     * $0606->$0615, BNE W2 $0639->$063e, BPL K9 $0c3f->$0c39. */
    if (frame->control.stopped) {
        if (frame->write_count!=9) return ATARI8_MPT_BAD_FORMAT;
        unsigned spacing=10u+branch_page_cross(play_address,0x73cu,0x736u);
        for (unsigned i=0;i<9;++i) result[i]=(uint16_t)(spacing*i);
    } else {
        if (frame->write_count!=10) return ATARI8_MPT_BAD_FORMAT;
        unsigned first=16u+branch_page_cross(play_address,0x103u,0x112u);
        if (frame->registers.envelopes[1].audctl&0x10u) {
            unsigned pitch=frame->bass_pitch;
            first=35u+((bass_low_address&255u)+pitch>255u)+
                ((bass_high_address&255u)+pitch>255u);
        }
        static const uint8_t relative[]={0,8,16,24,43,55,71,83,103};
        for (unsigned i=1;i<10;++i) result[i]=(uint16_t)(first+relative[i-1]);
        unsigned volume_branch=branch_page_cross(play_address,0x136u,0x13bu);
        for (unsigned i=5;i<10;++i) result[i]=(uint16_t)(result[i]+volume_branch);
    }
    for (unsigned i=0;i<frame->write_count;++i) offsets[i]=result[i];
    return ATARI8_MPT_OK;
}
