/* Appended only to a disposable, independently obtained ASAP C copy.
 * Observation hooks do not replace the CPU, scheduler or POKEY renderer. */
int main(int argc, char **argv)
{
    if (argc != 6 || !*argv[2] || !*argv[3]) return 2;
    char *end;
    long song = strtol(argv[2], &end, 10);
    if (*end || song < 0 || song > 255) return 2;
    long ms = strtol(argv[3], &end, 10);
#ifndef AUDIT_MAX_MS
#define AUDIT_MAX_MS 2000
#endif
    if (*end || ms < 1 || ms > AUDIT_MAX_MS) return 2;
    FILE *input = fopen(argv[1], "rb");
    if (!input) return 2;
    if (fseek(input, 0, SEEK_END)) { fclose(input); return 2; }
    long size = ftell(input);
    if (size < 1 || size > 65000 || fseek(input, 0, SEEK_SET)) {
        fclose(input); return 2;
    }
    uint8_t *data = malloc((size_t)size);
    if (!data) { fclose(input); return 2; }
    int ok = fread(data, 1, (size_t)size, input) == (size_t)size;
    if (fclose(input)) ok = 0;
    ASAP *asap = ASAP_New();
    if (!asap) { free(data); return 2; }
    ASAP_SetSampleRate(asap, 48000);
    if (!ok || !ASAP_Load(asap, argv[1], data, (int)size)) {
        free(data); ASAP_Delete(asap); return 1;
    }
    free(data);
    FILE *raw = fopen(argv[4], "wb");
    if (!raw) { ASAP_Delete(asap); return 2; }
    if (strcmp(argv[5], "-")) {
        audit_trace = fopen(argv[5], "w");
        if (!audit_trace) { fclose(raw); ASAP_Delete(asap); return 2; }
    }
    if (!ASAP_PlaySong(asap, (int)song, (int)ms)) {
        if (audit_trace) fclose(audit_trace);
        fclose(raw); ASAP_Delete(asap); return 1;
    }
    if (audit_trace)
        fprintf(audit_trace, "B\t%lld\t%u\t%u\n",
                audit_base + asap->cpu.cycle, audit_call,
                (unsigned)ASAPInfo_GetPlayerRateScanlines(ASAP_GetInfo(asap)));
    audit_phase = 1;
    uint8_t buffer[4096];
    int got;
    long bytes = 0;
    while ((got = ASAP_Generate(asap, buffer, sizeof buffer, ASAPSampleFormat_S16_L_E)) > 0) {
        if (fwrite(buffer, 1, (size_t)got, raw) != (size_t)got) { ok = 0; break; }
        bytes += got;
    }
    int channels = ASAPInfo_GetChannels(ASAP_GetInfo(asap));
    if (bytes != ms * 48 * channels * 2) ok = 0;
    if (fclose(raw)) ok = 0;
    if (audit_trace) {
        fprintf(audit_trace, "E\t%lld\t%u\t%ld\n",
                audit_base + asap->cpu.cycle, audit_call, bytes);
        if (fclose(audit_trace)) ok = 0;
    }
    ASAP_Delete(asap);
    return ok ? 0 : 1;
}
