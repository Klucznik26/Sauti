#ifndef ATARI8_PCM_H
#define ATARI8_PCM_H

#include <stdbool.h>
#include <stdint.h>

/* Independent streaming integrator. Feed one master cycle at a time,
 * including cycles spent running CPU instructions or applying writes.
 * No allocation, global state, or external dependencies. */
enum { ATARI8_PCM_OVERSAMPLE=8, ATARI8_PCM_TAPS=256 };
typedef struct {
    uint32_t clock_hz, rate, phase;
    uint32_t clock_units, cycle_units; /* rational clock and cycle length */
    uint64_t area[2];
    double previous[2], dc_state[2], alpha;
    unsigned channels;
    bool dc_block;
    /* Band-limited mode: the area runs over 1/8 of a frame and its averages
     * go through a decimating FIR. Every value is stored twice, so that the
     * newest 256 are always contiguous. */
    bool band_limited;
    uint8_t fine;               /* averages taken in this frame, 0..7 */
    uint16_t newest;            /* next place, 0..255 */
    uint32_t fine_phase;        /* like phase, within 1/8 of a frame */
    float history[2][2*ATARI8_PCM_TAPS];
} Atari8Pcm;

/* PAL/NTSC master clocks, 8000..192000 Hz, one or two channels. */
bool atari8_pcm_init(Atari8Pcm *p, uint32_t clock_hz, uint32_t rate,
                     unsigned channels, bool dc_block);
/* Explicit integer clock (e.g. VGM header). One sample at most per clock:
 * clock_hz must be >= rate. Existing PAL/NTSC API remains restrictive. */
bool atari8_pcm_init_clock(Atari8Pcm *p, uint32_t clock_hz, uint32_t rate,
                          unsigned channels, bool dc_block);
/* Initialize with the exact 1,789,772.5 Hz NTSC timing. */
bool atari8_pcm_init_ntsc_exact(Atari8Pcm *p, uint32_t rate,
                                  unsigned channels, bool dc_block);
/* Select band-limited output after init and before any feed. The default is
 * a plain average over each frame, which loses 3 dB at 0.44 of the rate and
 * folds higher harmonics back. Band-limited output is flat to 0.43 of the
 * rate and delayed by 16 frames; frames appear at the same calls. */
void atari8_pcm_set_band_limited(Atari8Pcm *p, bool enabled);
/* Supply valid digital levels 0..60, held for the entire master cycle.
 * Returns true and writes a frame when its sample boundary is reached.
 * At most one frame per cycle; frame remains unchanged otherwise.
 * With dc_block=false, output is unipolar diagnostic PCM (0..32767).
 * With dc_block=true, signed DC-blocked PCM is suitable for listening.
 * In mono the second input is ignored and second output is zero. */
bool atari8_pcm_feed(Atari8Pcm *p, const uint8_t levels[2], int16_t frame[2]);

/* Same integrator with unsigned 16-bit normalized input. Do not switch
 * input scale midstream; select a single feed function after init. */
bool atari8_pcm_feed_u16(Atari8Pcm *p, const uint16_t levels[2], int16_t frame[2]);
/* Signed normalized levels, 65535 == positive full scale. Allows external
 * DACs to cancel a positive POKEY level before final S16 clipping. The area
 * accumulator uses modulo-2^64 storage for this path. Use this feed
 * consistently from init/reset; do not interleave with unsigned feeds. */
bool atari8_pcm_feed_s32(Atari8Pcm *p, const int32_t levels[2], int16_t frame[2]);
/* Presentation gain after integration/DC filtering, before S16 rounding and
 * clipping. Caller supplies a finite nonnegative gain; hardware/filter state is
 * independent of gain. Unity is identical to feed_u16. */
bool atari8_pcm_feed_u16_gain(Atari8Pcm *p, const uint16_t levels[2],
    double gain, int16_t frame[2]);

/* The same as `cycles` calls of feed_u16_gain with one level, at most up to
 * the next frame: cycles must not exceed atari8_pcm_cycles_to_frame(). */
uint32_t atari8_pcm_cycles_to_frame(const Atari8Pcm *p);
bool atari8_pcm_feed_u16_run(Atari8Pcm *p, const uint16_t levels[2],
    uint32_t cycles, double gain, int16_t frame[2]);

/* Shared analog transfer table indexed by digital POKEY sum 0..60. */
extern const uint16_t atari8_pokey_curve[61];

/* Weighted channel DAC before integration. Positive normalized magnitude
 * preserves this PCM API's existing sign/scale; not a full board analog model.
 * Digital atari8_pokey_level() and the legacy 61-entry curve remain unchanged. */
#include "atari8_pokey.h"
uint16_t atari8_pcm_pokey_dac(const Atari8Pokey *pokey);

#endif
