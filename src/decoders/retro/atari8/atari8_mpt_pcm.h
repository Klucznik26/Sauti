#ifndef ATARI8_MPT_PCM_H
#define ATARI8_MPT_PCM_H
#include "atari8_mpt.h"
#include "atari8_core.h"
#include "atari8_pcm.h"
#define ATARI8_MPT_PCM_EVENTS 16u
typedef struct { uint64_t cycle; uint16_t address; uint8_t value; } Atari8MptPcmEvent;
typedef struct {
    Atari8Core core;
    Atari8Pcm pcm;
    Atari8MptPcmEvent events[ATARI8_MPT_PCM_EVENTS];
    uint64_t cycle,end_cycle,position,end_position;
    unsigned count,index;
    bool nonlinear;
} Atari8MptPcm;
/* Private timed-write renderer for native MPT/MD1/MD2 scheduling. Clean mono
 * POKEY, 8..192 kHz, PAL or exact 1789772.5 Hz NTSC; optional DC blocker and
 * shared nonlinear transfer curve. No sample/player/IRQ timing is inferred. */
Atari8MptResult atari8_mpt_pcm_open(Atari8MptPcm *s,uint32_t rate,bool ntsc,
    bool dc_block,bool nonlinear);
/* Copy an already initialized mono hardware/integrator state at this cycle.
 * Includes fractional phase, area and DC history; position starts at zero.
 * Caller must provide consistent initialized states and the matching scale. */
Atari8MptResult atari8_mpt_pcm_seed(Atari8MptPcm *s,const Atari8Core *core,
    const Atari8Pcm *pcm,uint64_t cycle,bool nonlinear);
/* Queue a bounded interval after the preceding one has drained. Events are
 * strictly ordered, cycle >= current, <= end; an event at current is applied
 * before the next feed. Other writes apply AFTER their specified bus cycle.
 * Empty intervals/gaps are allowed; no final zero, fade or fractional padding.
 * All writes must target the mono POKEY bus; invalid queues leave state intact.
 * Source events are copied. Outputs/state must be distinct. No allocation. */
Atari8MptResult atari8_mpt_pcm_queue(Atari8MptPcm *s,
    const Atari8MptPcmEvent *events,size_t count,uint64_t end_cycle);
/* Render up to capacity PCM frames; EOF means this queued interval drained,
 * possibly with a valid prefix, not song EOF. Fractional state survives queue
 * boundaries. Zero capacity is a no-op. No CPU, file I/O or public codec. */
Atari8MptResult atari8_mpt_pcm_read(Atari8MptPcm *s,int16_t (*out)[2],
    size_t capacity,size_t *produced);
#endif
