/* Organya, Org-01/02/03.
 * Plik: 18 bajtow naglowka, 16 sciezek po 6 bajtow, potem kolumny nut
 * (pozycje, klawisze, dlugosci, glosnosci, pany). Przyklad ACCESS.org na
 * wiki jest kolumnowy. Org-10 i Org-16 nie sa w tym opisie.
 * Melodia: 256 probek ze znakiem na okres, fala posrednia i czestotliwosci
 * punktow z noty Bavi_H (pitch.htm). Pi: 4 okresy w oktawie 0 i dalej po 4.
 * Org-01 ignoruje pipi. Amplituda A = 10^(V-1), pan o podstawie 20
 * (vol-pan-pi.htm). Bajt 255 nie zmienia glosnosci ani panu. Bajty 0..254
 * sa bezwzgledne, ale nota nie podaje przeliczenia na V, wiec grajaca nuta
 * melodii konczy sie odmawia. Perkusja (sciezki 8..15) tez. Miks wielu
 * sciezek nie jest opisany. Petla: raz [0, end), potem [start, end) bez
 * konca. Nuta przecinajaca start albo koniec jest odmowa. Koniec przedzialu
 * jest wylaczny, wiec samo dotkniecie granicy jej nie przecina. Ogon pi,
 * ktory dochodzi do nastepnej grajacej nuty, tez jest odmowa.
 * loop=off zostawia tylko pierwszy pas i tylko wtedy, gdy odczyt nie jest
 * odmowa. Brak opcji oraz loop=on powtarzaja pas.
 * Opcja org.rate to Hz wyjscia. wait*rate musi dzielic sie przez 1000,
 * zeby klik trwal calkowita liczbe probek. */
#include "maktabasauti/maktabasauti_org.h"

#include <math.h>
#include <string.h>

enum { ORG_MAX_BYTES = 16u * 1024u * 1024u, ORG_TRACKS = 16 };

static const uint16_t org_class_rate[12] = {
    33408u, 35584u, 37632u, 39808u, 42112u, 44672u,
    47488u, 50048u, 52992u, 56320u, 59648u, 63232u
};

uint32_t MAKTABASAUTI_CALL maktabasauti_org_point_rate(unsigned key, unsigned freq) {
    unsigned oct, cls;
    int32_t bent;
    if (key > 95u || freq < 100u || freq > 1900u) return 0u;
    oct = key / 12u;
    cls = key % 12u;
    bent = (int32_t)org_class_rate[cls] + (int32_t)freq - 1000;
    if (bent <= 0) return 0u;
    (void)oct;
    return (uint32_t)bent;
}

unsigned MAKTABASAUTI_CALL maktabasauti_org_period(unsigned key) {
    if (key > 95u) return 0u;
    return 1024u >> (key / 12u);
}

int MAKTABASAUTI_CALL maktabasauti_org_point(unsigned key, uint32_t index, const int8_t *wave, int *sample) {
    unsigned oct, rep, step, src;
    if (!wave || !sample || key > 95u) return 0;
    oct = key / 12u;
    if (oct == 0u) { rep = 4u; step = 1u; }
    else { rep = 2u; step = 1u << (oct - 1u); }
    src = (unsigned)((index / rep) * step) & 255u;
    *sample = wave[src];
    return 1;
}

int MAKTABASAUTI_CALL maktabasauti_org_amplitude(float v, float *amplitude) {
    if (!amplitude || v != v || v < 0.0f || v > 1.0f) return 0;
    *amplitude = (float)pow(10.0, (double)v - 1.0);
    return 1;
}

int MAKTABASAUTI_CALL maktabasauti_org_pan(float p, float *left, float *right) {
    if (!left || !right || p != p || p < 0.0f || p > 1.0f) return 0;
    *left = (p <= 0.5f) ? 1.0f : (float)pow(20.0, 1.0 - 2.0 * (double)p);
    *right = (p >= 0.5f) ? 1.0f : (float)pow(20.0, 2.0 * (double)p - 1.0);
    return 1;
}

typedef struct {
    uint32_t x;
    uint8_t key, len, vol, pan;
} org_note;

typedef struct {
    uint16_t freq;
    uint8_t wave, pipi;
    uint32_t n;
    org_note *notes;
} org_track;

typedef struct {
    const maktabasauti_host_t *host;
    uint8_t ver;
    uint16_t wait;
    uint32_t loop_a, loop_b, rate, spc;
    uint64_t total, frame;
    org_track tr[ORG_TRACKS];
    const char *why;
    uint8_t once;
} org_t;

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int parse_rate(const char *s, uint32_t *out) {
    uint32_t v = 0;
    if (!s || !s[0]) return 0;
    for (; *s; s++) {
        uint32_t d;
        if (*s < '0' || *s > '9') return 0;
        d = (uint32_t)(*s - '0');
        if (v > (4294967295u - d) / 10u) return 0;
        v = v * 10u + d;
    }
    if (!v) return 0;
    *out = v;
    return 1;
}

static void org_free(org_t *o) {
    unsigned i;
    if (!o || !o->host || !o->host->free) return;
    for (i = 0; i < ORG_TRACKS; i++) {
        if (o->tr[i].notes) o->host->free(o->host->user, o->tr[i].notes);
        o->tr[i].notes = NULL;
    }
    o->host->free(o->host->user, o);
}

static maktabasauti_result_t slurp(const maktabasauti_host_t *h, maktabasauti_reader_t *rd, uint8_t **out, size_t *out_n) {
    size_t cap, got = 0;
    int64_t known;
    uint8_t *buf;
    *out = NULL;
    *out_n = 0;
    known = h->size ? h->size(h->user, rd) : -1;
    if (known == 0) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    if (known > (int64_t)ORG_MAX_BYTES) return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    cap = known > 0 ? (size_t)known : 4096u;
    buf = (uint8_t *)h->alloc(h->user, cap);
    if (!buf) return MAKTABASAUTI_E_NO_MEMORY;
    for (;;) {
        int64_t n;
        size_t room;
        if (known > 0 && got >= (size_t)known) break;
        if (got == cap) {
            size_t ncap = cap > (ORG_MAX_BYTES / 2u) ? ORG_MAX_BYTES : cap * 2u;
            uint8_t *grown;
            if (ncap == cap) { h->free(h->user, buf); return MAKTABASAUTI_E_UNSUPPORTED_FEATURE; }
            grown = (uint8_t *)h->realloc(h->user, buf, ncap);
            if (!grown) { h->free(h->user, buf); return MAKTABASAUTI_E_NO_MEMORY; }
            buf = grown;
            cap = ncap;
        }
        room = cap - got;
        n = h->read(h->user, rd, buf + got, room);
        if (n < 0) { h->free(h->user, buf); return (maktabasauti_result_t)n; }
        if (n == 0) break;
        got += (size_t)n;
    }
    if (known > 0 && got != (size_t)known) { h->free(h->user, buf); return MAKTABASAUTI_E_TRUNCATED; }
    *out = buf;
    *out_n = got;
    return MAKTABASAUTI_OK;
}

static int intent(const org_note *e) { return e->key <= 95u && e->len != 0u; }

static int drum_hit(const org_note *e) { return e->key != 255u && e->len != 0u; }

static int in_pass(const org_note *e, uint32_t end) {
    return intent(e) && e->x < end;
}

/* 1, gdy pi wyznacza dlugosc w probkach. Wtedy *err jest komunikatem albo NULL. */
static int pi_samples(const org_track *t, const org_note *e, int ver, uint32_t rate, uint64_t *samples, const char **err) {
    uint32_t pr, pts, oct, per, periods;
    uint64_t num;
    if (ver < 2 || !t->pipi) return 0;
    pr = maktabasauti_org_point_rate(e->key, t->freq);
    if (!pr) { *err = "czestotliwosc poza 100..1900"; return 1; }
    oct = e->key / 12u;
    per = 1024u >> oct;
    periods = 4u + 4u * oct;
    pts = periods * per;
    num = (uint64_t)pts * rate;
    if (num % pr) { *err = "siatka okresu"; return 1; }
    *samples = num / pr;
    *err = NULL;
    return 1;
}

static int crosses(const org_note *e, uint32_t edge) {
    return e->x < edge && (uint64_t)e->x + e->len > edge;
}

static const char *track_why(const org_track *t, uint32_t start, uint32_t end, uint32_t rate, uint32_t spc, int ver) {
    uint32_t i, j;
    int have_pan = 0, have_vol = 0;
    for (i = 0; i < t->n; i++) {
        const org_note *e = &t->notes[i];
        if (e->key != 255u && e->key > 95u) return "klawisz poza 0..95";
        if (e->pan > 12u && e->pan != 255u) return "pan poza 0..12";
    }
    for (i = 0; i < t->n; i++) {
        uint64_t a1;
        if (!intent(&t->notes[i])) continue;
        a1 = (uint64_t)t->notes[i].x + t->notes[i].len;
        for (j = i + 1u; j < t->n; j++) {
            if (!intent(&t->notes[j])) continue;
            if ((uint64_t)t->notes[j].x < a1) return "nakladajace sie nuty";
        }
    }
    for (i = 0; i < t->n; i++) {
        const org_note *e = &t->notes[i];
        if (e->vol != 255u) have_vol = 1;
        if (e->pan <= 12u) have_pan = 1;
        if (!in_pass(e, end)) continue;
        if (t->freq < 100u || t->freq > 1900u) return "czestotliwosc poza 100..1900";
        if (t->wave > 99u) return "fala poza 0..99";
        if ((uint64_t)e->x + e->len > end) return "nuta przecina koniec pasa";
        if (crosses(e, start)) return "nuta przecina poczatek petli";
        {
            uint64_t samples = 0;
            const char *err = NULL;
            if (pi_samples(t, e, ver, rate, &samples, &err)) {
                uint64_t remain;
                uint32_t k;
                if (err) return err;
                remain = (uint64_t)(end - e->x) * spc;
                if (samples > remain) return "nuta przecina koniec pasa";
                if (e->x < start) {
                    uint64_t until = (uint64_t)(start - e->x) * spc;
                    if (samples > until) return "nuta przecina poczatek petli";
                }
                for (k = i + 1u; k < t->n; k++) {
                    const org_note *nxt = &t->notes[k];
                    uint64_t gap;
                    if (!intent(nxt) || nxt->x >= end) continue;
                    gap = (uint64_t)(nxt->x - e->x) * spc;
                    if (samples > gap) return "ogon pi nachodzi na nastepna nute";
                    break;
                }
            }
        }
        if (!have_pan) return "pan bez wartosci bezwzglednej";
        if (!have_vol) return "glosnosc bez wartosci bezwzglednej";
    }
    return NULL;
}

static const char *song_why(const org_t *o) {
    unsigned i, live = 0;
    const char *bad = NULL;
    for (i = 8; i < ORG_TRACKS; i++) {
        uint32_t n;
        for (n = 0; n < o->tr[i].n; n++) {
            if (drum_hit(&o->tr[i].notes[n])) return "perkusja nie ma opisu odtwarzania";
        }
    }
    for (i = 0; i < 8u; i++) {
        uint32_t n;
        int played = 0;
        const char *w = track_why(&o->tr[i], o->loop_a, o->loop_b, o->rate, o->spc, o->ver);
        if (w && !bad) bad = w;
        for (n = 0; n < o->tr[i].n; n++) if (in_pass(&o->tr[i].notes[n], o->loop_b)) played = 1;
        if (played) live++;
    }
    if (bad) return bad;
    if (live > 1u) return "miks wielu sciezek nie ma opisu";
    if (live == 1u) return "skala glosnosci bajtu nie jest w opisie";
    return NULL;
}

static maktabasauti_result_t parse_song(org_t *o, const uint8_t *p, size_t n) {
    size_t pos;
    unsigned t;
    if (n < 6u) return MAKTABASAUTI_E_TRUNCATED;
    if (memcmp(p, "Org-0", 5) != 0 || p[5] < '1' || p[5] > '3') return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    if (n < 114u) return MAKTABASAUTI_E_TRUNCATED;
    o->ver = (uint8_t)(p[5] - '0');
    o->wait = rd16(p + 6);
    o->loop_a = rd32(p + 10);
    o->loop_b = rd32(p + 14);
    pos = 18;
    for (t = 0; t < ORG_TRACKS; t++) {
        o->tr[t].freq = rd16(p + pos);
        o->tr[t].wave = p[pos + 2];
        o->tr[t].pipi = p[pos + 3];
        o->tr[t].n = rd16(p + pos + 4);
        o->tr[t].notes = NULL;
        if (o->tr[t].pipi > 1u) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
        pos += 6u;
    }
    for (t = 0; t < ORG_TRACKS; t++) {
        uint32_t i, count = o->tr[t].n;
        org_note *notes;
        if (!count) continue;
        if (count > (n - pos) / 8u) return MAKTABASAUTI_E_TRUNCATED;
        notes = (org_note *)o->host->alloc(o->host->user, (size_t)count * sizeof(org_note));
        if (!notes) return MAKTABASAUTI_E_NO_MEMORY;
        o->tr[t].notes = notes;
        for (i = 0; i < count; i++) {
            notes[i].x = rd32(p + pos + (size_t)i * 4u);
            if (i && notes[i].x <= notes[i - 1u].x) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
        }
        pos += (size_t)count * 4u;
        for (i = 0; i < count; i++) notes[i].key = p[pos++];
        for (i = 0; i < count; i++) notes[i].len = p[pos++];
        for (i = 0; i < count; i++) notes[i].vol = p[pos++];
        for (i = 0; i < count; i++) notes[i].pan = p[pos++];
    }
    if (pos != n) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    return MAKTABASAUTI_OK;
}

static void fill_info(const org_t *o, maktabasauti_stream_info_t *info) {
    memset(info, 0, sizeof *info);
    info->struct_size = sizeof *info;
    info->sample_rate = o->rate;
    info->channels = 2u;
    info->channel_mask = MAKTABASAUTI_LAYOUT_STEREO;
    info->native_format = MAKTABASAUTI_FORMAT_F32;
    info->total_frames = o->total;
    info->flags = MAKTABASAUTI_STREAM_SEEKABLE;
    memcpy(info->codec_name, "org", 4);
    info->codec_profile[0] = 'O';
    info->codec_profile[1] = 'r';
    info->codec_profile[2] = 'g';
    info->codec_profile[3] = '-';
    info->codec_profile[4] = '0';
    info->codec_profile[5] = (char)('0' + o->ver);
    memcpy(info->container_name, "org", 4);
}

static int32_t MAKTABASAUTI_CALL org_probe(const maktabasauti_codec_t *self, const uint8_t *prefix, size_t n, const char *name_hint) {
    (void)self;
    (void)name_hint;
    if (!prefix || n < 6u) return 0;
    if (memcmp(prefix, "Org-01", 6) == 0 || memcmp(prefix, "Org-02", 6) == 0 || memcmp(prefix, "Org-03", 6) == 0) return 90;
    return 0;
}

static maktabasauti_result_t MAKTABASAUTI_CALL org_open(const maktabasauti_codec_t *self, const maktabasauti_host_t *h, maktabasauti_reader_t *rd,
                                                       maktabasauti_stream_info_t *info, void **state) {
    uint8_t *buf = NULL;
    size_t n = 0;
    org_t *o;
    maktabasauti_result_t r;
    const char *opt, *loop;
    uint32_t rate = 0;
    uint64_t prod, spc;
    int once = 0;
    (void)self;
    *state = NULL;
    if (!h || !h->alloc || !h->free || !h->read || !info) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    opt = h->option ? h->option(h->user, "org.rate") : NULL;
    if (!parse_rate(opt, &rate)) return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    loop = h->option ? h->option(h->user, "loop") : NULL;
    if (loop) {
        if (strcmp(loop, "off") == 0) once = 1;
        else if (strcmp(loop, "on") != 0) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    }
    r = slurp(h, rd, &buf, &n);
    if (r != MAKTABASAUTI_OK) return r;
    o = (org_t *)h->alloc(h->user, sizeof *o);
    if (!o) { h->free(h->user, buf); return MAKTABASAUTI_E_NO_MEMORY; }
    memset(o, 0, sizeof *o);
    o->host = h;
    r = parse_song(o, buf, n);
    h->free(h->user, buf);
    if (r != MAKTABASAUTI_OK) { org_free(o); return r; }
    if (o->wait < 1u || o->wait > 2000u) { org_free(o); return MAKTABASAUTI_E_UNSUPPORTED_FEATURE; }
    if (o->loop_b == 0u || o->loop_a >= o->loop_b) { org_free(o); return MAKTABASAUTI_E_UNSUPPORTED_FEATURE; }
    prod = (uint64_t)o->wait * rate;
    if (prod % 1000ull) { org_free(o); return MAKTABASAUTI_E_UNSUPPORTED_FEATURE; }
    spc = prod / 1000ull;
    if (spc == 0u || spc > 4294967295ull || o->loop_b > UINT64_MAX / spc) {
        org_free(o);
        return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    }
    o->rate = rate;
    o->spc = (uint32_t)spc;
    o->why = song_why(o);
    o->total = MAKTABASAUTI_UNKNOWN_LENGTH;
    o->once = 0;
    if (once && !o->why) {
        uint64_t span = (uint64_t)o->loop_b * o->spc;
        if (span == MAKTABASAUTI_UNKNOWN_LENGTH) {
            org_free(o);
            return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
        }
        o->total = span;
        o->once = 1;
    }
    fill_info(o, info);
    *state = o;
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t MAKTABASAUTI_CALL org_read(void *state, void *dst, size_t dst_frames, size_t *frames) {
    org_t *o = (org_t *)state;
    float *out;
    size_t i, n;
    if (!o || !frames) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    *frames = 0;
    if (o->why) return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    if (o->once && o->frame >= o->total) return MAKTABASAUTI_EOF;
    if (!dst || !dst_frames) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    out = (float *)dst;
    n = dst_frames;
    if (o->once && (uint64_t)n > o->total - o->frame) n = (size_t)(o->total - o->frame);
    for (i = 0; i < n; i++) { out[2u * i] = 0.0f; out[2u * i + 1u] = 0.0f; }
    if (!o->once && (uint64_t)n > UINT64_MAX - o->frame) o->frame = UINT64_MAX;
    else o->frame += (uint64_t)n;
    *frames = n;
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t MAKTABASAUTI_CALL org_seek(void *state, uint64_t frame, uint32_t flags, uint64_t *actual) {
    org_t *o = (org_t *)state;
    (void)flags;
    if (!o || !actual) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if (o->once && frame > o->total) return MAKTABASAUTI_E_OUT_OF_RANGE;
    o->frame = frame;
    *actual = frame;
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t MAKTABASAUTI_CALL org_reset(void *state) {
    org_t *o = (org_t *)state;
    if (!o) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    o->frame = 0;
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t MAKTABASAUTI_CALL org_flush(void *state) {
    if (!state) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    return MAKTABASAUTI_OK;
}

static const char *MAKTABASAUTI_CALL org_last_error(const void *state) {
    const org_t *o = (const org_t *)state;
    return o ? o->why : NULL;
}

static maktabasauti_result_t MAKTABASAUTI_CALL org_get_info(const void *state, maktabasauti_stream_info_t *info) {
    if (!state || !info) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    fill_info((const org_t *)state, info);
    return MAKTABASAUTI_OK;
}

static void MAKTABASAUTI_CALL org_close(void *state) { org_free((org_t *)state); }

const maktabasauti_codec_t maktabasauti_org_desc = {
    sizeof(maktabasauti_codec_t), MAKTABASAUTI_ABI_VERSION, "org",
    "Organya Org-01/02/03 (parser; bez skali glosnosci i bez perkusji)",
    "maktabasauti_org",
    MAKTABASAUTI_CODEC_FLAG_STREAMING | MAKTABASAUTI_CODEC_FLAG_HAS_SEEK,
    0u, NULL,
    org_probe, org_open, org_read, org_seek, org_reset, org_flush,
    NULL, org_last_error, org_get_info, org_close,
    { NULL }, { NULL }
};
