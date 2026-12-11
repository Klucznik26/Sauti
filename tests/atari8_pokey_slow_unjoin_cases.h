#ifndef TEST_ATARI8_POKEY_SLOW_UNJOIN_CASES_H
#define TEST_ATARI8_POKEY_SLOW_UNJOIN_CASES_H
/* Register-only counterexamples minimized from repeated AUDCTL writes.
 * These are waveform/filter regressions, not an IRQ acceptance matrix.
 * The optional wide diagnostic retains neighboring unresolved phases. */
static const unsigned slow_unjoin_cases[][4]={
    /* slow divider, distortion, low AUDF, phase after warmup */
    {0,0,0,31},{0,2,0,3},{0,2,0,31},{0,2,0,87},{0,2,1,59},
    {0,4,1,3},{0,6,0,3},{1,0,0,108},{1,0,1,108},
    {1,2,1,108},{1,4,0,108},{1,4,1,108},{1,6,1,108}
};
#endif
