/* Portable equivalent/reference for the independent NASM row parser. */
#include "../decoders/retro/atari8/atari8_mpt_pattern_kernel.h"
Atari8MptResult sauti_mpt_pattern(Atari8MptChannel *s,const uint8_t *p,
    size_t available,uint8_t globals[3],uint8_t rows,uint8_t *flags)
{
    if (!p) return ATARI8_MPT_OK;
    Atari8MptChannel next=*s;
    uint8_t row=globals[0],timer=globals[1],tempo=globals[2],events=*flags;
    next.attenuation=0;
    for (unsigned count=0;count<256;++count) {
        if (next.offset>=available) return ATARI8_MPT_BAD_FORMAT;
        uint8_t token=p[next.offset++];
        if (token==0xfe) { events|=ATARI8_MPT_EVENT_NO_NOTE; goto commit; }
        if (token>=0xe0) {
            row=rows; events|=ATARI8_MPT_EVENT_BREAK;
        } else if (token>=0xd0) {
            tempo=timer=token&15u; events|=ATARI8_MPT_EVENT_TEMPO;
        } else if (token>=0xc0) {
            next.attenuation=(token&15u)^15u; events|=ATARI8_MPT_EVENT_VOLUME;
        } else if (token>=0x80) {
            next.spacing=token&63u; events|=ATARI8_MPT_EVENT_SPACING;
        } else if (token>=0x40) {
            next.instrument=token&31u; next.instrument_selected=true;
            next.attenuation=0; events|=ATARI8_MPT_EVENT_INSTRUMENT;
        } else {
            next.note=token; next.pitch=(uint8_t)(token+next.transpose);
            events|=ATARI8_MPT_EVENT_NOTE; goto commit;
        }
    }
    return ATARI8_MPT_LIMIT;
commit:
    *s=next; globals[0]=row; globals[1]=timer; globals[2]=tempo;
    *flags=events; return ATARI8_MPT_OK;
}
