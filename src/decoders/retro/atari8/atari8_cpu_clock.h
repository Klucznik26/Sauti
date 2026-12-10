#ifndef ATARI8_CPU_CLOCK_H
#define ATARI8_CPU_CLOCK_H
#include <stdint.h>
/* Private headless ANTIC clock kernel. phase must be 0..113. Returns
 * elapsed master clocks for CPU bus cycles, skipping refresh slots
 * 25,29,...,57. Zero CPU cycles consume no time, including on a refresh
 * slot. No trailing refresh after the last CPU cycle. No WSYNC/IRQ/video
 * DMA; matches the shared machine's display-disabled refresh model. */
uint64_t sauti_atari8_cpu_clocks(uint32_t phase,uint32_t cycles);
#endif
