/* Optional original AcidSAP measurement section; external guest remains
 * byte-identical. Screen/OS initialization is outside this audio harness.
 * Original comparisons, branches, WSYNC and checkirq loops execute on CPU. */
#include "../src/decoders/retro/atari8/atari8_sapb.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %u: %s\n", \
    (unsigned)__LINE__, #x); return 2; } } while (0)
static unsigned word(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }
int main(int argc, char **argv)
{
    CHECK(argc == 2 || (argc == 3 && !strcmp(argv[2], "--phase-zero")));
    unsigned phases = argc == 3 ? 1u : 114u;
    FILE *f = fopen(argv[1], "rb");
    CHECK(f && !fseek(f, 0, SEEK_END));
    long length = ftell(f);
    CHECK(length > 0 && length < 65536 && !fseek(f, 0, SEEK_SET));
    uint8_t *data = malloc((size_t)length);
    CHECK(data && fread(data, 1, (size_t)length, f) == (size_t)length && !fclose(f));
    Atari8SapbInfo info;
    CHECK(atari8_sapb_parse(data, (size_t)length, &info) == ATARI8_SAPB_OK);
    CHECK(info.type == 'D' && info.init == 0x2000);
    unsigned cases = 0;
    uint64_t cycles = 0, instructions = 0;
    for (unsigned ntsc = 0; ntsc < 2; ++ntsc) for (unsigned phase = 0; phase < phases; ++phase) {
        Atari8Machine m;
        CHECK(atari8_machine_init(&m, ntsc, false, 48000, false, NULL, NULL));
        size_t pos = info.binary_offset;
        while (pos < (size_t)length) {
            CHECK((size_t)length - pos >= 4);
            unsigned first = word(data + pos), last = word(data + pos + 2);
            pos += 4;
            if (first == 65535) { pos -= 2; continue; }
            CHECK(last >= first && (size_t)length - pos >= last + 1u - first);
            CHECK(atari8_machine_load(&m, (uint16_t)first, data + pos, last + 1u - first));
            pos += last + 1u - first;
        }
        static const uint8_t first_write[] = {0xa9, 3, 0x8d, 15, 0xd2};
        static const uint8_t checkirq[] = {0xa0, 0x20, 0xa2, 0, 0x2c, 14, 0xd2};
        static const uint8_t passed[] = {0x4c, 0x0d, 0x43};
        CHECK(!memcmp(m.ram + 0x200d, first_write, sizeof first_write));
        CHECK(!memcmp(m.ram + 0x21b2, checkirq, sizeof checkirq));
        CHECK(!memcmp(m.ram + 0x216c, passed, sizeof passed));
        CHECK(m.ram[0x430d] == 0x20 && m.ram[0x4322] == 0x20);
        m.core.pokey[0].experimental_stimer = true;
        m.sap_host_scheduled = true;
        m.sap_continuous = true;
        m.count_only = true;
        m.cpu.pc = 0x200d;
        m.cpu.p |= ATARI8_CPU_I;
        CHECK(atari8_machine_idle(&m, phase) == ATARI8_MACHINE_OK);
        static const uint16_t assertions[] = {0x2031, 0x206a, 0x20b8, 0x212a, 0x2138, 0x215f, 0x216a};
        unsigned seen = 0;
        uint64_t steps = 0;
        while (m.cpu.pc != 0x430d) {
            if (m.cpu.pc == 0x4322 || m.cpu.pc == 0x4349) {
                fprintf(stderr, "FAIL original AcidSAP async assertion: ntsc=%u phase=%u A=%u X=%u seen=%u cycle=%" PRIu64 " lastPC=%04x\n",
                        ntsc, phase, m.cpu.a, m.cpu.x, seen, m.master_cycles,
                        m.trace[(m.trace_next + ATARI8_TRACE_SIZE - 1u) % ATARI8_TRACE_SIZE].pc);
                free(data);
                return 1;
            }
            CHECK(m.master_cycles < 2000000 && steps < 1000000);
            if (seen < 7u && m.cpu.pc == assertions[seen]) ++seen;
            CHECK(atari8_machine_step(&m) == ATARI8_MACHINE_OK);
            ++steps;
        }
        CHECK(seen == 7u);
        ++cases;
        cycles += m.master_cycles;
        instructions += steps;
    }
    free(data);
    printf("PASS: original AcidSAP idle-high async receive: %u PAL/NTSC entry phases, %u original checks, %" PRIu64 " CPU instructions, %" PRIu64 " clocks; no guest patch or phase alignment\n",
           cases, cases * 7u, instructions, cycles);
    return 0;
}
