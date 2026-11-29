#ifndef ATARI8_RMT_CYCLE_H
#define ATARI8_RMT_CYCLE_H
#include "atari8_rmt.h"

typedef struct {
    uint64_t intro_rows, loop_rows;
    uint64_t intro_ticks, loop_ticks; /* instrument ticks, not PCM frames */
} Atari8RmtCycle;

/* Analyze deterministic row scheduling without rendering sound. Tick counts
 * use the module's engine speed and account for track tempo changes. Each
 * phase is bounded by max_rows (1..1,000,000); LIMIT means not established,
 * not EOF. This does not prove that voice or PCM state repeats, or estimate
 * audio tail. On any error the caller's result remains untouched. */
Atari8RmtResult atari8_rmt_analyze_cycle(const Atari8RmtInfo *info,
    size_t start_line, uint64_t max_rows, Atari8RmtCycle *result);

#endif
