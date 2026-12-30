#ifndef ATARI8_MPT_MD2_STREAM_H
#define ATARI8_MPT_MD2_STREAM_H
#include "atari8_mpt_load.h"
#include "atari8_mpt_md2_resident.h"
typedef struct Atari8MptMd2Stream Atari8MptMd2Stream;
typedef struct {
    void *context;
    void *(*alloc)(void *context,size_t size);
    void (*free)(void *context,void *pointer);
} Atari8MptMd2Allocator;
typedef struct {
    const uint8_t *resident;
    size_t resident_size; /* Exactly ATARI8_MPT_MD2_RESIDENT_SIZE. */
    const uint8_t *initial_low_ram; /* Optional explicit cold $00..$EB (236 bytes). */
    uint64_t call_limit,first_play_delay;
    uint32_t rate;
    unsigned start_position,scanlines;
    uint16_t play_address,wrapper_address;
    Atari8MptEndPolicy end_policy;
    bool ntsc,dc_block,nonlinear,refresh;
    bool framed_startup; /* Opt-in framed INIT + first mode-0 PLAY; see below. */
} Atari8MptMd2StreamConfig;
/* Private owning original-layout MD2/D8 stream with an explicit resident
 * profile, also used by the explicit-resource public MD2 adapter. Copies and canonicalizes module,
 * bank, cold resident and low RAM. No borrowed input survives successful
 * open. No driver binary, filesystem or default resident is provided.
 * Tables/addresses derive from this same profile; all 256 physical pitch
 * entries include initialized INIT-patch spill bytes, not invented zeros.
 * Remaining RAM has a declared zero cold image; only native zero-page,
 * stack, resident, immutable module/bank and wrapper writes can change it.
 * POKEY/VCOUNT use the existing core; unused I/O uses the explicit backing
 * RAM profile, with PAL/CONSOL/NMIST as documented in the MPT plan.
 * INIT 0/3/2/6 is silently drained with PCM/DC/clock state retained. Entry
 * follows the verified host convention: initial SP=$FD for completed INIT
 * calls, pending RTS=$FFFF at SP=$FD for the sampler, INIT 6 input P=$24,
 * X=Y=0. Wrapper is a 15-byte RAM block at >=$0200, below the resident.
 * first_play_delay is relative to K2; scanlines is explicit also on NTSC.
 * No full ASAP dispatcher, arbitrary player modifications or subsong scan.
 * Inputs/output must not alias; failed open preserves *out. NULL allocator
 * uses malloc/free; its context must outlive the stream. */
/* framed_startup requires cold resident, refresh=true, wrapper=$D200,
 * first_play_delay=0 (grid derives from frame origin). INIT frames are
 * excluded; first PLAY/INIT samples are retained with fresh user PCM phase.
 * Owns cold RAM/stack projections. Reads at $0200..$FFFF use cleared
 * backing memory after loaded/dynamic overlays and modeled devices.
 * The inactive drum pointer can traverse the entire address space.
 * MD1 guest_read override is unavailable in this owned framed profile.
 * STOP ends before the unframed outer RTS; initial mode-0 STOP ends after
 * its queued bootstrap interval. Other config fields retain their meaning.
 * Default false preserves the existing explicit callback profile. */
Atari8MptResult atari8_mpt_md2_stream_open(Atari8MptMd2Stream **out,
    const Atari8Mpt *module,const Atari8MptBank *bank,
    const Atari8MptMd2StreamConfig *config,const Atari8MptMd2Allocator *allocator);
void atari8_mpt_md2_stream_close(Atari8MptMd2Stream *s);
/* Mono in [0], [1]=0. INIT samples are excluded. Partial output is valid
 * on EOF/sticky error; zero capacity is a no-op on an open stream. STOP
 * drains the pending sampler through RTS; TRACK0 cuts at the due checkpoint.
 * Call limit is LIMIT, never EOF. Each instruction/PLAY commits together
 * with zero page, stack, resident and queued PCM, including late failures. */
Atari8MptResult atari8_mpt_md2_stream_read(Atari8MptMd2Stream *s,
    int16_t (*out)[2],size_t capacity,size_t *produced);
uint64_t atari8_mpt_md2_stream_tell(const Atari8MptMd2Stream *s);
/* Linear deterministic replay from owned cold inputs. Failed reset/seek
 * preserves current playback, queue, fractional state and sticky status.
 * Exact EOF is seekable; beyond finite EOF returns OUT_OF_RANGE. */
Atari8MptResult atari8_mpt_md2_stream_reset(Atari8MptMd2Stream *s);
Atari8MptResult atari8_mpt_md2_stream_seek(Atari8MptMd2Stream *s,uint64_t frame);
#endif
