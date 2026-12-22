/* Appended to a pinned, externally supplied ASAP translation unit by the
 * LZSS runner. No Sauti CPU, decompressor or expected rows are linked here.
 * Event delivery/audio are intentionally absent; RTC is released by the
 * same explicit polling-boundary contract as the native CPU experiment. */
static unsigned lzss_audit_start, lzss_audit_entry, lzss_audit_delay, lzss_audit_end;
static unsigned lzss_audit_frames, lzss_audit_ticks, lzss_audit_instructions;
static bool lzss_audit_legacy, lzss_audit_initial = true, lzss_audit_finished;

static void lzss_audit_fail(const char *message)
{
    fprintf(stderr, "FAIL: %s\n", message);
    exit(1);
}

static bool lzss_audit_boundary(Cpu6502 *cpu)
{
    if (lzss_audit_legacy && lzss_audit_initial && cpu->pc == (int)lzss_audit_entry)
        lzss_audit_initial = false;
    else if (cpu->pc == (int)lzss_audit_entry || cpu->pc == (int)lzss_audit_end) {
        if (++lzss_audit_frames > 65536u ||
            fwrite(lzss_audit_regs, 1, 9, stdout) != 9)
            lzss_audit_fail("row limit/output");
        if (cpu->pc == (int)lzss_audit_end) {
            lzss_audit_finished = true;
            return true;
        }
    }
    if (cpu->pc == (int)lzss_audit_delay) {
        ++cpu->memory[20];
        ++lzss_audit_ticks;
    }
    if (++lzss_audit_instructions >= 5000000u)
        lzss_audit_fail("instruction limit before original END_LOOP");
    return false;
}

static unsigned lzss_audit_address(const char *text)
{
    char *end;
    unsigned long value = strtoul(text, &end, 16);
    if (!*text || *end || value > 65535u)
        lzss_audit_fail("address");
    return (unsigned)value;
}

int main(int argc, char **argv)
{
    if (argc != 7 || (strcmp(argv[6], "legacy") && strcmp(argv[6], "current")))
        lzss_audit_fail("XEX START ENTRY DELAY END current|legacy required");
    lzss_audit_start = lzss_audit_address(argv[2]);
    lzss_audit_entry = lzss_audit_address(argv[3]);
    lzss_audit_delay = lzss_audit_address(argv[4]);
    lzss_audit_end = lzss_audit_address(argv[5]);
    lzss_audit_legacy = !strcmp(argv[6], "legacy");
    FILE *f = fopen(argv[1], "rb");
    if (!f || fseek(f, 0, SEEK_END)) lzss_audit_fail("open XEX");
    long length = ftell(f);
    if (length <= 0 || length > 65536 || fseek(f, 0, SEEK_SET))
        lzss_audit_fail("XEX length");
    uint8_t *bytes = malloc((size_t)length);
    ASAP *asap = calloc(1, sizeof *asap);
    if (!bytes || !asap || fread(bytes, 1, (size_t)length, f) != (size_t)length || fclose(f))
        lzss_audit_fail("read XEX");
    for (size_t at = 0; at < (size_t)length;) {
        if ((size_t)length-at < 2) lzss_audit_fail("XEX header");
        unsigned first = bytes[at] | (unsigned)bytes[at+1] << 8;
        at += 2;
        if (first == 65535u) continue;
        if ((size_t)length-at < 2) lzss_audit_fail("XEX segment");
        unsigned last = bytes[at] | (unsigned)bytes[at+1] << 8;
        at += 2;
        if (last < first || last-first+1u > (size_t)length-at)
            lzss_audit_fail("XEX bounds");
        memcpy(asap->cpu.memory+first, bytes+at, last-first+1u);
        at += last-first+1u;
    }
    free(bytes);
    asap->cpu.asap = asap;
    asap->cpu.pc = (int)lzss_audit_start;
    asap->cpu.s = 0xfd;
    asap->cpu.vdi = 4;
    asap->cpu.nz = 1; /* Same initial P=$24 as the native CPU experiment. */
    asap->nextEventCycle = 0x7fffffff;
    Cpu6502_DoFrame(&asap->cpu, 0x7fffffff);
    if (!lzss_audit_finished || fflush(stdout)) lzss_audit_fail("missing END_LOOP/output");
    fprintf(stderr, "PASS: ASAP CPU: %u register frames, %u POKEY writes, %u RTC releases, %u CPU instructions; original END_LOOP reached\n",
            lzss_audit_frames, lzss_audit_writes, lzss_audit_ticks, lzss_audit_instructions);
    free(asap);
    return 0;
}
