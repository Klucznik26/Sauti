#ifndef ATARI8_CPU_H
#define ATARI8_CPU_H
#include <stdbool.h>
#include <stdint.h>

enum {
    ATARI8_CPU_C = 1, ATARI8_CPU_Z = 2, ATARI8_CPU_I = 4,
    ATARI8_CPU_D = 8, ATARI8_CPU_B = 16, ATARI8_CPU_U = 32,
    ATARI8_CPU_V = 64, ATARI8_CPU_N = 128
};
typedef uint8_t (*Atari8CpuRead)(void *, uint16_t);
typedef void (*Atari8CpuWrite)(void *, uint16_t, uint8_t);
typedef struct {
    uint16_t pc;
    uint8_t a, x, y, sp, p;
    uint64_t cycles;
    Atari8CpuRead read;
    Atari8CpuWrite write;
    void *bus;
    bool stopped, jammed;
    bool irq_line, nmi_line, nmi_pending;
    bool irq_accepted, stepping;
    uint8_t irq_history; /* unmasked IRQ at the end of recent CPU bus cycles */
    uint8_t bad_opcode;
} Atari8Cpu;

/* Deterministic subroutine-player entry, not a hardware reset sequence.
 * Callbacks must be non-null and remain valid. */
void atari8_cpu_init(Atari8Cpu *c, Atari8CpuRead read, Atari8CpuWrite write,
                     void *bus, uint16_t entry);
/* IRQ is level-sensitive and the instruction's sampled request is latched.
 * Bus callbacks supply timed edges. A rising request between steps is an
 * untimed boundary request (accepted immediately when I is clear).
 * NMI latches a rising assertion edge. During BRK/IRQ entry it can select
 * the NMI vector before the status-stack write; later edges remain pending.
 * This is not a full pin-level NMI sampling/HALT model. */
void atari8_cpu_set_irq(Atari8Cpu *c, bool asserted);
void atari8_cpu_set_nmi(Atari8Cpu *c, bool asserted);
/* Execute one instruction or service one interrupt. Returns cycles, or
 * zero on JAM/stop. JAM consumes the opcode fetch, then latches stopped
 * and jammed until reinitialized. No physical locked-bus cycle simulation. */
unsigned atari8_cpu_step(Atari8Cpu *c);
#endif
