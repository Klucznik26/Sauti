/* MaktabaSauti, modul maktabasauti_dvs: STRUMIENIOWE dekodery Atari Falcon DVSM (PCM, Pack-2 delta, Pack-4 Voice) i AVR (PCM), napisane w czystym C.
 *
 * Plik NIE jest wczytywany do pamieci: dane ida przez maly bufor posredni (4 KiB) i sa dekodowane ramka po ramce, wiec wejscie moze byc nieprzewijalne, bez znanego rozmiaru i
 * dowolnie dlugie (pamiec nie zalezy od dlugosci).  Wyniki dla poprawnych plikow sa IDENTYCZNE bit w bit z dawnymi adapterami (sauti_decoder_dvsm.c / sauti_decoder_avr.c): te same wyrazenia
 * zmiennoprzecinkowe, ta sama tablica krokow, to samo nasycanie.  Zachowanie przy niepelnych danych jest strumieniowe: ramki sprzed ucietego miejsca sa wydawane, potem E_TRUNCATED (stary
 * adapter odrzucal wtedy caly plik).  Naglowek jest walidowany jak dawniej.
 *
 * Przewijanie (wejscie przewijalne ze znanym rozmiarem): PCM i AVR dokladnie z arytmetyki pozycji; delta (Pack-2/4) przez punkty kontrolne akumulatorow (ograniczona pula, krok
 * podwajany), potem odtworzenie od najblizszego punktu.  Bledy: lepki E_TRUNCATED (urwana ramka / blok), czyszczony przez seek/reset/flush.
 *
 * Ograniczenia opisane w docs/MAKTABASAUTI_API.md: DTM (Digital Tracker) jest formatem modulowym wymagajacym calego pliku (probki + wzorce): zostaje adapterem z calym buforem. */
#include "maktabasauti/maktabasauti_codec.h"
#include <math.h>
#include <string.h>

#define STAGE_BYTES 4096u
#define CP_MAX 1024u
#define S16 3.0517578125e-05f                             /* 2^-15, dokladnie jak w jadrach asemblerowych (0x38000000) */
#define S8 0.0078125f                                     /* 2^-7 (0x3c000000) */

/* ---- bufor posredni: nic nie jest tracone po E_WOULD_BLOCK (bajty zostaja w buforze) ---- */
typedef struct { uint8_t buf[STAGE_BYTES]; size_t at, have; } stage_t;
static maktabasauti_result_t st_need(const maktabasauti_host_t *h, maktabasauti_reader_t *rd, stage_t *s, size_t n) {
    if (s->have - s->at >= n) return MAKTABASAUTI_OK;
    if (s->at) { memmove(s->buf, s->buf + s->at, s->have - s->at); s->have -= s->at; s->at = 0; }
    while (s->have < n) {
        const int64_t m = h->read(h->user, rd, s->buf + s->have, STAGE_BYTES - s->have);
        if (m < 0) return (maktabasauti_result_t)m;
        if (m == 0) return MAKTABASAUTI_EOF;                                              /* mniej niz n bajtow do konca wejscia */
        s->have += (size_t)m;
    }
    return MAKTABASAUTI_OK;
}
static size_t st_avail(const stage_t *s) { return s->have - s->at; }
static void st_clear(stage_t *s) { s->at = s->have = 0; }

static uint16_t be16(const uint8_t *p) { return (uint16_t)(((unsigned)p[0] << 8) | p[1]); }
static uint32_t be32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
static int32_t sat16(int32_t v) { return v > 32767 ? 32767 : (v < -32768 ? -32768 : v); }
static int32_t wrap16(int32_t v) { return (int32_t)(int16_t)(uint16_t)(uint32_t)v; }                    /* 16-bit two's complement wrap-around (the add.w of WinRec's STEREO decoders) */
static int32_t seed16(const uint8_t *p) { return (int32_t)(int16_t)be16(p); }
static uint64_t default_mask(uint32_t ch) { return ch == 1u ? MAKTABASAUTI_LAYOUT_MONO : (ch == 2u ? MAKTABASAUTI_LAYOUT_STEREO : 0u); }

static void fill_common(maktabasauti_stream_info_t *info, uint32_t hz, uint32_t ch, uint64_t total, int seekable, int lossless, const char *codec, const char *container) {
    memset(info, 0, sizeof *info);
    info->struct_size = sizeof *info;
    info->sample_rate = hz; info->channels = ch; info->channel_mask = default_mask(ch);
    info->native_format = MAKTABASAUTI_FORMAT_F32;
    info->bits_per_sample = 0;
    info->total_frames = total ? total : MAKTABASAUTI_UNKNOWN_LENGTH;
    info->flags = (seekable ? MAKTABASAUTI_STREAM_SEEKABLE : 0u) | (lossless ? MAKTABASAUTI_STREAM_LOSSLESS : 0u);
    strncpy(info->codec_name, codec, sizeof info->codec_name - 1u);
    strncpy(info->container_name, container, sizeof info->container_name - 1u);
}

/* przesuniecie wejscia (przy otwarciu): bajty za naglowkiem; wejscie nieprzewijalne: odczyt i odrzucenie */
static maktabasauti_result_t skip_input(const maktabasauti_host_t *h, maktabasauti_reader_t *rd, uint64_t n) {
    uint8_t tmp[512];
    while (n) {
        const size_t want = n < sizeof tmp ? (size_t)n : sizeof tmp;
        const int64_t m = h->read(h->user, rd, tmp, want);
        if (m < 0) return (maktabasauti_result_t)m;
        if (m == 0) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
        n -= (uint64_t)m;
    }
    return MAKTABASAUTI_OK;
}

/* =============================================================== AVR =============================================================== */
typedef struct {
    const maktabasauti_host_t *host; maktabasauti_reader_t *rd; stage_t st;
    uint32_t channels, bits, is_signed; uint64_t total, pos; int64_t data_off; int seekable;
    maktabasauti_result_t pend;
} avr_t;
enum { AVR_HEADER = 128 };

static int32_t MAKTABASAUTI_CALL avr_probe(const maktabasauti_codec_t *self, const uint8_t *p, size_t n, const char *hint) {
    (void)self; (void)hint;
    return (p && n >= 4u && memcmp(p, "2BIT", 4) == 0) ? 50 : 0;
}
static maktabasauti_result_t MAKTABASAUTI_CALL avr_open(const maktabasauti_codec_t *self, const maktabasauti_host_t *h, maktabasauti_reader_t *rd, maktabasauti_stream_info_t *info, void **state) {
    uint8_t hd[AVR_HEADER]; int64_t n; uint32_t channels, bits, is_signed, rate, units, flags; unsigned c, sg; avr_t *a; maktabasauti_result_t r;
    (void)self; *state = NULL;
    n = h->peek(h->user, rd, hd, sizeof hd);
    if (n < 0) return (maktabasauti_result_t)n;
    if (n < (int64_t)sizeof hd || memcmp(hd, "2BIT", 4) != 0) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    c = be16(hd + 12);
    if (c == 0) channels = 1; else if (c == 0xffffu) channels = 2; else return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    bits = be16(hd + 14);
    if (bits != 8u && bits != 16u) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    sg = be16(hd + 16);
    if (sg == 0) is_signed = 0; else if (sg == 0xffffu) is_signed = 1; else return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    if (hd[40] != 0 || hd[41] != 0) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;                 /* zarezerwowana kompresja musi byc 0 */
    rate = be32(hd + 22) & 0x00ffffffu;
    units = be32(hd + 26);
    if (!rate || !units || units % channels) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;       /* pelne ramki */
    r = skip_input(h, rd, AVR_HEADER);
    if (r != MAKTABASAUTI_OK) return r;
    a = (avr_t *)h->alloc(h->user, sizeof *a);
    if (!a) return MAKTABASAUTI_E_NO_MEMORY;
    memset(a, 0, sizeof *a);
    a->host = h; a->rd = rd; a->channels = channels; a->bits = bits; a->is_signed = is_signed; a->total = units / channels; a->data_off = AVR_HEADER;
    /* Program 525 (Five to Five) po redukcji do mono zostawia w naglowku liczbe probek ZRODLA (2x za duzo), a wiec naglowek obiecuje wiecej danych niz jest w pliku.  Przy znanym rozmiarze
     * wejscia dlugosc przycinamy do faktycznych danych (jak FFmpeg); bez znanego rozmiaru zostaje E_TRUNCATED na urwanym koncu. */
    if (h->size) {
        const int64_t sz = h->size(h->user, rd);
        if (sz >= (int64_t)AVR_HEADER) {
            const uint64_t have = ((uint64_t)sz - AVR_HEADER) / ((uint64_t)channels * (bits / 8u));
            if (have < a->total) a->total = have;
        }
    }
    flags = h->input_flags ? h->input_flags(h->user, rd) : 0u;
    a->seekable = (flags & MAKTABASAUTI_INPUT_SEEKABLE) != 0;
    fill_common(info, rate, channels, a->total, a->seekable, 1, "pcm", "avr");
    *state = a;
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL avr_read(void *state, void *dst, size_t n, size_t *frames) {
    avr_t *a = (avr_t *)state; float *o = (float *)dst; const size_t fb = (size_t)a->channels * (a->bits / 8u); size_t done = 0; maktabasauti_result_t r = MAKTABASAUTI_OK;
    *frames = 0;
    if (a->pend != MAKTABASAUTI_OK) return a->pend;
    while (done < n) {
        size_t k, i, avail_f, want = n - done;
        if (a->pos >= a->total) { r = MAKTABASAUTI_EOF; break; }
        if ((uint64_t)want > a->total - a->pos) want = (size_t)(a->total - a->pos);
        if (want > STAGE_BYTES / fb) want = STAGE_BYTES / fb;
        r = st_need(a->host, a->rd, &a->st, fb);
        if (r == MAKTABASAUTI_EOF) { r = MAKTABASAUTI_E_TRUNCATED; break; }                      /* dane urwane przed zadeklarowana dlugoscia */
        if (r != MAKTABASAUTI_OK) break;
        avail_f = st_avail(&a->st) / fb;
        if (want > avail_f) want = avail_f;
        for (k = 0; k < want; k++) {
            const uint8_t *p = a->st.buf + a->st.at + k * fb;
            for (i = 0; i < a->channels; i++) {
                if (a->bits == 8u) { const int32_t v = a->is_signed ? (int32_t)(int8_t)p[i] : (int32_t)p[i] - 128; o[(done + k) * a->channels + i] = (float)v * S8; }
                else { const uint16_t w = be16(p + 2u * i); const int32_t v = a->is_signed ? (int32_t)(int16_t)w : (int32_t)w - 32768; o[(done + k) * a->channels + i] = (float)v * S16; }
            }
        }
        a->st.at += want * fb; a->pos += want; done += want; r = MAKTABASAUTI_OK;
    }
    *frames = done;
    if (done) { if (r == MAKTABASAUTI_E_TRUNCATED) a->pend = r; return MAKTABASAUTI_OK; }       /* blad po wydanych ramkach: najpierw ramki, blad przy nastepnym wywolaniu */
    if (r == MAKTABASAUTI_E_TRUNCATED) a->pend = r;
    return r;
}
static maktabasauti_result_t avr_goto(avr_t *a, uint64_t frame) {
    const uint64_t off = (uint64_t)a->data_off + frame * a->channels * (a->bits / 8u);
    if (a->host->seek(a->host->user, a->rd, (int64_t)off, 0) < 0) return MAKTABASAUTI_E_NOT_SEEKABLE;
    st_clear(&a->st); a->pos = frame; a->pend = MAKTABASAUTI_OK;
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL avr_seek(void *state, uint64_t frame, uint32_t flags, uint64_t *actual) {
    avr_t *a = (avr_t *)state; maktabasauti_result_t r; (void)flags;
    if (!a->seekable) return MAKTABASAUTI_E_NOT_SEEKABLE;
    if (frame > a->total) return MAKTABASAUTI_E_OUT_OF_RANGE;
    r = avr_goto(a, frame);
    if (r == MAKTABASAUTI_OK) *actual = frame;
    return r;
}
static maktabasauti_result_t MAKTABASAUTI_CALL avr_reset(void *state) { avr_t *a = (avr_t *)state; return a->seekable ? avr_goto(a, 0) : MAKTABASAUTI_E_NOT_SEEKABLE; }
static maktabasauti_result_t MAKTABASAUTI_CALL avr_flush(void *state) { ((avr_t *)state)->pend = MAKTABASAUTI_OK; return MAKTABASAUTI_OK; }
static void MAKTABASAUTI_CALL avr_close(void *state) { avr_t *a = (avr_t *)state; if (a) a->host->free(a->host->user, a); }

/* =============================================================== DVSM ============================================================== */
#define DVSM_TAG_MAX 255u
enum { DVSM_TAG_TITL = 0, DVSM_TAG_AUTH, DVSM_TAG_INFO, DVSM_TAGS };
typedef struct { uint64_t frame; int32_t acc[2]; uint8_t idx[2]; } cp_t;
typedef struct {
    const maktabasauti_host_t *host; maktabasauti_reader_t *rd; stage_t st;
    uint32_t channels, bits, pack, bpf;                   /* bpf: bajty danych delty na ramke stereo (2 = Pack-2, 1 = Pack-4) */
    uint64_t block, fpb;                                  /* rozmiar bloku stereo w bajtach i liczba ramek pelnego bloku */
    int64_t data_off; int seekable, total_known, tail; uint64_t total;
    uint64_t pos; int32_t acc[2]; uint8_t idx[2];         /* nastepna ramka do wydania i akumulatory PO ramce pos-1 (Pack-5: predyktor i indeks kroku IMA ADPCM) */
    int16_t steps[256];
    uint8_t tag[DVSM_TAGS][DVSM_TAG_MAX]; uint16_t tag_len[DVSM_TAGS];      /* surowe bajty ciasteczek tekstowych (zestaw znakow Atari ST) */
    cp_t *cps; size_t ncp; uint64_t stride;
    maktabasauti_result_t pend;
} dvsm_t;

/* Tablica Pack-2 (DVSM.TAB, "the table used by WinRec" wg odtwarzacza Wax D2D Pro, ktory czyta pliki WinRec): indeks = bajt ze znakiem + 128, wartosci floor(1,084618362^x) dla x > 0, 0 dla x = 0 i
 * odbicie ze znakiem minus dla x < 0 (-floor(1,084618362^-x)); wartosc nasycona do +-32767 (takze dla bajtu 0x80: -32767, nie -32768).  Poprzednia wersja zaokraglala (floor(... + 0,5)) i dawala -32768:
 * 137 z 255 pozycji roznilo sie od tablicy WinRec o jedna jednostke (docs/falcon-dvsm-conversion.md, README atari). */
static int16_t step_value(unsigned i) {
    double v;
    if (i == 0) return 0;
    if (i == 128) return -32767;
    if (i < 128) { v = floor(pow(1.084618362, (double)i)); if (v > 32767.0) v = 32767.0; return (int16_t)v; }
    v = floor(pow(1.084618362, (double)(256 - i))); if (v > 32767.0) v = 32767.0;
    return (int16_t)-v;
}

/* Pack-5 = IMA ADPCM, stereo 16-bit, bez blokow: jeden bajt na ramke (starszy polbajt = lewy, mlodszy = prawy), predyktor i indeks kroku zaczynaja od 0 na poczatku pliku i trwaja do konca.  Tablica 89 krokow
 * i tablica poprawek indeksu {-1,-1,-1,-1,2,4,6,8} sa standardowe (IMA); ich uzycie, kolejnosc polbajtow i nasycenie predyktora do 16 bitow odczytane z procedury dekodujacej WinRec Pro 2.11H i
 * potwierdzone jej uruchomieniem (emulacja M68K) na losowych danych: wynik bit w bit (docs/falcon-dvsm-pack5.md).  Krok liczony jak tam: step>>3 + (bit 4: step) + (bit 2: step>>1) + (bit 1: step>>2). */
static const int16_t ima_step[89] = { 7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408,
    449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635,
    13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767 };
static int32_t ima_nibble(int32_t pred, uint8_t *idx, unsigned nib) {
    static const int8_t adj[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };
    const int32_t step = ima_step[*idx]; int32_t d = step >> 3; int ix;
    if (nib & 4u) d += step;
    if (nib & 2u) d += step >> 1;
    if (nib & 1u) d += step >> 2;
    pred = (nib & 8u) ? pred - d : pred + d;
    pred = pred > 32767 ? 32767 : pred < -32768 ? -32768 : pred;
    ix = (int)*idx + adj[nib & 7u]; *idx = (uint8_t)(ix < 0 ? 0 : ix > 88 ? 88 : ix);
    return pred;
}

/* Naglowek DVSM za pierwszymi 16 bajtami: ciasteczka [4 B id][2 B dlugosc = 6 + dane][dane].  'PACK' (512 B = 256 slow big-endian, indeks = bajt ze znakiem + 128) zastepuje tablice Pack-2 (jak w odtwarzaczu Wax);
 * TITL, AUTH i INFO (tekst) sa zapamietywane dla get_tag; pozostale (CLCK, PEAK, DSPE, PARA, KARA, LPKC) nie wplywaja na dekodowanie i sa pomijane.  *pack_bad = 1: ciasteczko PACK o nieznanej
 * dlugosci (dokumentacja WinReca Pro wymienia takze "128 albo 8": ukladu nie znamy, nie zgadujemy: odmowa). */
static maktabasauti_result_t read_exact(const maktabasauti_host_t *h, maktabasauti_reader_t *rd, uint8_t *dst, size_t n) {
    while (n) {
        const int64_t m = h->read(h->user, rd, dst, n);
        if (m < 0) return (maktabasauti_result_t)m;
        if (m == 0) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
        dst += m; n -= (size_t)m;
    }
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t scan_header(const maktabasauti_host_t *h, maktabasauti_reader_t *rd, uint64_t offset, uint8_t *pack_tab, int *has_pack, int *pack_bad, dvsm_t *d) {
    uint8_t b[16]; uint64_t at = 16; maktabasauti_result_t r;
    *has_pack = 0; *pack_bad = 0;
    r = read_exact(h, rd, b, 16); if (r != MAKTABASAUTI_OK) return r;
    while (at + 6u <= offset) {
        uint32_t len; uint64_t data;
        r = read_exact(h, rd, b, 6); if (r != MAKTABASAUTI_OK) return r;
        len = be16(b + 4); at += 6u;
        if (len < 6u || at + (len - 6u) > offset) break;                                          /* uszkodzony lancuch ciasteczek: reszte naglowka pomijamy */
        data = len - 6u;
        if (!memcmp(b, "PACK", 4)) {
            if (data == 512u) { r = read_exact(h, rd, pack_tab, 512u); if (r != MAKTABASAUTI_OK) return r; *has_pack = 1; at += data; continue; }
            *pack_bad = 1;
        } else {
            const int t = !memcmp(b, "TITL", 4) ? DVSM_TAG_TITL : !memcmp(b, "AUTH", 4) ? DVSM_TAG_AUTH : !memcmp(b, "INFO", 4) ? DVSM_TAG_INFO : -1;
            if (t >= 0 && d->tag_len[t] == 0u && data > 0u) {                                      /* pierwsze wystapienie; dluzszy tekst obcinany */
                const size_t keep = data < DVSM_TAG_MAX ? (size_t)data : DVSM_TAG_MAX;
                r = read_exact(h, rd, d->tag[t], keep); if (r != MAKTABASAUTI_OK) return r;
                d->tag_len[t] = (uint16_t)keep;
                r = skip_input(h, rd, data - keep); if (r != MAKTABASAUTI_OK) return r;
                at += data;
                continue;
            }
        }
        r = skip_input(h, rd, data); if (r != MAKTABASAUTI_OK) return r;
        at += data;
    }
    return skip_input(h, rd, offset - at);
}

static int32_t MAKTABASAUTI_CALL dvsm_probe(const maktabasauti_codec_t *self, const uint8_t *p, size_t n, const char *hint) {
    (void)self; (void)hint;
    return (p && n >= 6u && memcmp(p, "DVSM\0\0", 6) == 0) ? 50 : 0;
}

/* bajt, od ktorego trzeba czytac, zeby zdekodowac ramke `f` (stan akumulatorow sprzed niej jest osobno) */
static uint64_t dvsm_locate(const dvsm_t *d, uint64_t f) {
    if (d->pack == 0u) return (uint64_t)d->data_off + f * d->channels * (d->bits / 8u);
    if (d->pack == 5u) return (uint64_t)d->data_off + f;
    if (d->channels == 1u && d->fpb == 0u) return f == 0 ? (uint64_t)d->data_off : (uint64_t)d->data_off + 2u + (d->pack == 2u ? f - 1u : (f - 1u) / 2u);
    if (d->channels == 1u) { const uint64_t blk = f / d->fpb, j = f % d->fpb; return (uint64_t)d->data_off + blk * d->block + (j == 0 ? 0u : 2u + (d->pack == 2u ? j - 1u : (j - 1u) / 2u)); }
    { const uint64_t blk = f / d->fpb, j = f % d->fpb; return (uint64_t)d->data_off + blk * d->block + (j == 0 ? 0u : 4u + (j - 1u) * d->bpf); }
}

static void cp_note(dvsm_t *d) {                          /* punkt kontrolny co `stride` ramek; przy pelnej puli co drugi wypada, a krok sie podwaja */
    size_t i;
    if (!d->cps || d->pos == 0 || d->pos % d->stride != 0) return;
    if (d->ncp && d->cps[d->ncp - 1u].frame >= d->pos) return;                                // juz zapisany (po przewinieciu)
    if (d->ncp == CP_MAX) {
        for (i = 0; i < CP_MAX / 2u; i++) d->cps[i] = d->cps[2u * i];
        d->ncp = CP_MAX / 2u; d->stride *= 2u;
        if (d->pos % d->stride != 0) return;
    }
    d->cps[d->ncp].frame = d->pos; d->cps[d->ncp].acc[0] = d->acc[0]; d->cps[d->ncp].acc[1] = d->acc[1]; d->cps[d->ncp].idx[0] = d->idx[0]; d->cps[d->ncp].idx[1] = d->idx[1]; d->ncp++;
}

/* jedna ramka; OK / EOF (czyste, na granicy) / E_TRUNCATED (urwana ramka) / blad wejscia (E_WOULD_BLOCK: nic nie zuzyte, ponowienie) */
static maktabasauti_result_t dvsm_frame(dvsm_t *d, float *out) {
    stage_t *s = &d->st; maktabasauti_result_t r; const uint8_t *p;
    cp_note(d);
    if (d->pack == 0u) {
        const size_t fb = (size_t)d->channels * (d->bits / 8u); uint32_t i;
        r = st_need(d->host, d->rd, s, fb);
        if (r == MAKTABASAUTI_EOF) return st_avail(s) ? MAKTABASAUTI_E_TRUNCATED : MAKTABASAUTI_EOF;
        if (r != MAKTABASAUTI_OK) return r;
        p = s->buf + s->at;
        for (i = 0; i < d->channels; i++) out[i] = d->bits == 16u ? (float)seed16(p + 2u * i) * S16 : (float)(int32_t)(int8_t)p[i] * S8;
        s->at += fb;
    } else if (d->pack == 5u) {                                                                  /* IMA ADPCM: bajt = lewy (starszy polbajt) i prawy (mlodszy), stan ciagly */
        r = st_need(d->host, d->rd, s, 1u);
        if (r == MAKTABASAUTI_EOF) return MAKTABASAUTI_EOF;
        if (r != MAKTABASAUTI_OK) return r;
        p = s->buf + s->at;
        d->acc[0] = ima_nibble(d->acc[0], &d->idx[0], (unsigned)(p[0] >> 4));
        d->acc[1] = ima_nibble(d->acc[1], &d->idx[1], (unsigned)(p[0] & 15u));
        s->at++;
        out[0] = (float)d->acc[0] * S16; out[1] = (float)d->acc[1] * S16;
    } else if (d->channels == 1u) {
        const uint64_t jm = d->fpb ? d->pos % d->fpb : d->pos;              /* mono: z blokiem (pole bloku >= 3) kazdy blok zaczyna sie nowym ziarnem, jak w odtwarzaczu WinRec */
        if (jm == 0) {
            r = st_need(d->host, d->rd, s, 2u);
            if (r == MAKTABASAUTI_EOF) return st_avail(s) ? MAKTABASAUTI_E_TRUNCATED : MAKTABASAUTI_EOF;
            if (r != MAKTABASAUTI_OK) return r;
            d->acc[0] = seed16(s->buf + s->at); s->at += 2u;
        } else {
            r = st_need(d->host, d->rd, s, 1u);
            if (r == MAKTABASAUTI_EOF) return MAKTABASAUTI_EOF;
            if (r != MAKTABASAUTI_OK) return r;
            if (d->pack == 2u) { d->acc[0] = sat16(d->acc[0] + d->steps[s->buf[s->at]]); s->at++; }
            else {                                                                           /* Pack-4: dwa kody 4-bitowe w bajcie, starszy pierwszy */
                const uint8_t b = s->buf[s->at]; const unsigned odd = (unsigned)((jm - 1u) & 1u);
                d->acc[0] = sat16(d->acc[0] + d->steps[odd ? (b & 15u) : (unsigned)(b >> 4)]);
                if (odd) s->at++;
            }
        }
        out[0] = (float)d->acc[0] * S16;
    } else {
        const uint64_t j = d->pos % d->fpb;
        if (j == 0) {
            r = st_need(d->host, d->rd, s, 4u);
            if (r == MAKTABASAUTI_EOF) return st_avail(s) ? MAKTABASAUTI_E_TRUNCATED : MAKTABASAUTI_EOF;
            if (r != MAKTABASAUTI_OK) return r;
            d->acc[0] = seed16(s->buf + s->at); d->acc[1] = seed16(s->buf + s->at + 2u); s->at += 4u;
        } else {
            r = st_need(d->host, d->rd, s, d->bpf);
            if (r == MAKTABASAUTI_EOF) return st_avail(s) ? MAKTABASAUTI_E_TRUNCATED : MAKTABASAUTI_EOF;
            if (r != MAKTABASAUTI_OK) return r;
            p = s->buf + s->at;
            /* stereo: WRAP-AROUND like the decoders of WinRec Pro 2.11H (its encoders code a full-scale jump as a small delta through the wrap); mono (old files, WinRec before 1.38): saturation, as the real files need */
            if (d->pack == 2u) { d->acc[0] = wrap16(d->acc[0] + d->steps[p[0]]); d->acc[1] = wrap16(d->acc[1] + d->steps[p[1]]); }
            else { d->acc[0] = wrap16(d->acc[0] + d->steps[p[0] >> 4]); d->acc[1] = wrap16(d->acc[1] + d->steps[p[0] & 15u]); }
            s->at += d->bpf;
        }
        out[0] = (float)d->acc[0] * S16; out[1] = (float)d->acc[1] * S16;
    }
    d->pos++;
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t MAKTABASAUTI_CALL dvsm_open(const maktabasauti_codec_t *self, const maktabasauti_host_t *h, maktabasauti_reader_t *rd, maktabasauti_stream_info_t *info, void **state) {
    static const uint32_t rates[] = { 8195, 9834, 12292, 16390, 19668, 24585, 32780, 49170 };
    uint8_t hd[16]; int64_t n, size; uint32_t hz, pack, mode, channels, bits, flags; uint64_t offset, block, bytes = 0, total = 0, tail = 0; dvsm_t *d; maktabasauti_result_t r; unsigned i;
    (void)self; *state = NULL;
    n = h->peek(h->user, rd, hd, sizeof hd);
    if (n < 0) return (maktabasauti_result_t)n;
    if (n < (int64_t)sizeof hd || memcmp(hd, "DVSM\0\0", 6) != 0) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    offset = be16(hd + 6); hz = be16(hd + 8); pack = hd[10]; mode = hd[11]; block = be32(hd + 12);
    channels = (mode & 2u) ? 1u : 2u; bits = (mode & 1u) ? 16u : 8u;
    if (mode > 3u || offset < 16u) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    if (pack != 0 && pack != 2u && pack != 4u && pack != 5u) return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;       /* inne metody pakowania: nieznane */
    if (pack == 5u && (channels != 2u || bits != 16u)) return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;         /* ADPCM WinReca to tylko 16-bitowe stereo: procedura dekodujaca nie ma wariantu mono ani 8-bitowego */
    if ((pack == 2u || pack == 4u) && bits != 16u) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    if (hz < 8u) hz = rates[hz];
    if (hz < 256u || hz > 384000u) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    if ((pack == 2u || pack == 4u) && channels == 2u && (block < 4u || (pack == 2u && (block & 1u)))) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    size = h->size(h->user, rd);
    if (size >= 0) {                                                                          /* znany rozmiar: dlugosc z arytmetyki, ta sama walidacja co w starym adapterze */
        const uint64_t fb = (uint64_t)channels * (bits / 8u);
        if ((uint64_t)size < offset) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
        bytes = (uint64_t)size - offset;
        if (bytes == 0) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
        if (pack == 0) { total = bytes / fb; tail = bytes % fb; }
        else if (pack == 5u) total = bytes;                                                       /* jeden bajt na ramke stereo, bez blokow */
        else if (bytes < 2u) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
        else if (channels == 1u && block < 3u) total = pack == 2u ? bytes - 1u : 1u + 2u * (bytes - 2u);
        else if (channels == 1u) {                                                                /* mono z blokami: ziarno (2 B) i delty co `block` bajtow */
            const uint64_t per = pack == 2u ? 1u : 2u, f_full = 1u + (block - 2u) * per, full = bytes / block, rem = bytes % block;
            total = full * f_full;
            if (rem >= 2u) total += 1u + (rem - 2u) * per; else tail = rem;
        }
        else {
            const uint64_t bpf = pack == 2u ? 2u : 1u, f_full = 1u + (block - 4u) / bpf, full = bytes / block, rem = bytes % block;
            total = full * f_full;
            if (rem >= 4u) { total += 1u + (rem - 4u) / bpf; tail = (rem - 4u) % bpf; } else tail = rem;
        }
        if (total == 0) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    }
    flags = (size >= 0 && h->input_flags && (h->input_flags(h->user, rd) & MAKTABASAUTI_INPUT_SEEKABLE)) ? 1u : 0u;      /* przewijanie wymaga znanego rozmiaru (zakres, dlugosc) */
    d = (dvsm_t *)h->alloc(h->user, sizeof *d);
    if (!d) return MAKTABASAUTI_E_NO_MEMORY;
    memset(d, 0, sizeof *d);
    d->host = h; d->rd = rd; d->channels = channels; d->bits = bits; d->pack = pack; d->block = block; d->data_off = (int64_t)offset; d->bpf = pack == 2u ? 2u : 1u;
    d->fpb = pack == 5u ? 0u : (pack != 0 && channels == 2u) ? 1u + (block - 4u) / d->bpf : (pack != 0 && channels == 1u && block >= 3u) ? 1u + (block - 2u) * (pack == 2u ? 1u : 2u) : 0u;
    d->total_known = size >= 0; d->total = total; d->tail = tail != 0; d->seekable = (int)flags; d->stride = 4096u;
    if (pack == 4u) { /* Pack-4 (Voice) table indexed by the 4-bit code, as the decoder of WinRec Pro 2.11H builds it: codes 0..7 = 0, 64, 256, 512, 1024, 2048, 4096, 8192 and codes 8..15 = -table[16 - code] = 0 (code 8: the entry past the table is 0), -8192 ... -64 (docs/falcon-dvsm-pack5.md, 'Voice') */ static const int16_t voice[16] = { 0, 64, 256, 512, 1024, 2048, 4096, 8192, 0, -8192, -4096, -2048, -1024, -512, -256, -64 }; memcpy(d->steps, voice, sizeof voice); }
    if (pack == 2u) for (i = 0; i < 256u; i++) d->steps[i] = step_value(i);
    if (pack == 2u && channels == 2u) d->steps[128] = 0;                                      /* WinRec Pro's stereo decoder reads the entry past its 128-word table for byte 0x80: zero (mono: DVSM.TAB of the old program, -32767) */
    if (pack != 0 && d->seekable) {
        d->cps = (cp_t *)h->alloc(h->user, CP_MAX * sizeof *d->cps);
        if (!d->cps) { h->free(h->user, d); return MAKTABASAUTI_E_NO_MEMORY; }
    }
    {   /* przejscie za naglowek razem z ciasteczkami (nieprzewijalne: odczyt; przewijalne: tez, bufor czytnika); PACK zastepuje tablice */
        uint8_t ptab[512]; int has_pack = 0, pack_bad = 0;
        r = scan_header(h, rd, offset, ptab, &has_pack, &pack_bad, d);
        if (r == MAKTABASAUTI_OK && (pack_bad || (has_pack && pack != 2u))) r = MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
        if (r != MAKTABASAUTI_OK) { if (d->cps) h->free(h->user, d->cps); h->free(h->user, d); return r; }
        if (has_pack) for (i = 0; i < 256u; i++) d->steps[i] = (int16_t)be16(ptab + 2u * ((i + 128u) & 255u));
    }
    fill_common(info, hz, channels, d->total_known ? total : 0u, d->seekable, 0, "dvs", "dvs");
    *state = d;
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t MAKTABASAUTI_CALL dvsm_read(void *state, void *dst, size_t n, size_t *frames) {
    dvsm_t *d = (dvsm_t *)state; float *o = (float *)dst; size_t done = 0; maktabasauti_result_t r = MAKTABASAUTI_OK;
    *frames = 0;
    if (d->pend != MAKTABASAUTI_OK) return d->pend;
    while (done < n) {
        if (d->total_known && d->pos >= d->total) { r = d->tail ? MAKTABASAUTI_E_TRUNCATED : MAKTABASAUTI_EOF; break; }
        r = dvsm_frame(d, o + done * d->channels);
        if (r != MAKTABASAUTI_OK) break;
        done++;
    }
    *frames = done;
    if (r == MAKTABASAUTI_E_TRUNCATED) d->pend = r;
    if (done) return MAKTABASAUTI_OK;
    return r == MAKTABASAUTI_OK ? MAKTABASAUTI_EOF : r;
}

static maktabasauti_result_t dvsm_goto(dvsm_t *d, uint64_t frame) {
    uint64_t from = 0; int32_t acc0 = 0, acc1 = 0; uint8_t ix0 = 0, ix1 = 0; size_t i; float tmp[2];
    if (d->pack != 0 && frame != 0) {
        for (i = d->ncp; i > 0; i--) if (d->cps[i - 1u].frame <= frame) { from = d->cps[i - 1u].frame; acc0 = d->cps[i - 1u].acc[0]; acc1 = d->cps[i - 1u].acc[1]; ix0 = d->cps[i - 1u].idx[0]; ix1 = d->cps[i - 1u].idx[1]; break; }
    } else from = frame;
    if (d->host->seek(d->host->user, d->rd, (int64_t)dvsm_locate(d, from), 0) < 0) return MAKTABASAUTI_E_NOT_SEEKABLE;
    st_clear(&d->st); d->pos = from; d->acc[0] = acc0; d->acc[1] = acc1; d->idx[0] = ix0; d->idx[1] = ix1; d->pend = MAKTABASAUTI_OK;
    while (d->pos < frame) {                                                                  /* odtworzenie od punktu kontrolnego (ramki odrzucane); ponawianie przy E_WOULD_BLOCK nie dotyczy wejsc przewijalnych */
        const maktabasauti_result_t r = dvsm_frame(d, tmp);
        if (r != MAKTABASAUTI_OK) return r == MAKTABASAUTI_EOF ? MAKTABASAUTI_E_TRUNCATED : r;
    }
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL dvsm_seek(void *state, uint64_t frame, uint32_t flags, uint64_t *actual) {
    dvsm_t *d = (dvsm_t *)state; maktabasauti_result_t r; (void)flags;
    if (!d->seekable) return MAKTABASAUTI_E_NOT_SEEKABLE;
    if (frame > d->total) return MAKTABASAUTI_E_OUT_OF_RANGE;
    r = dvsm_goto(d, frame);
    if (r == MAKTABASAUTI_OK) *actual = frame;
    return r;
}
static maktabasauti_result_t MAKTABASAUTI_CALL dvsm_reset(void *state) { dvsm_t *d = (dvsm_t *)state; return d->seekable ? dvsm_goto(d, 0) : MAKTABASAUTI_E_NOT_SEEKABLE; }
static maktabasauti_result_t MAKTABASAUTI_CALL dvsm_flush(void *state) { ((dvsm_t *)state)->pend = MAKTABASAUTI_OK; return MAKTABASAUTI_OK; }
static void MAKTABASAUTI_CALL dvsm_close(void *state) {
    dvsm_t *d = (dvsm_t *)state;
    if (!d) return;
    if (d->cps) d->host->free(d->host->user, d->cps);
    d->host->free(d->host->user, d);
}
/* Zestaw znakow Atari ST, pozycje 0x80..0xA5 (litery lacinskie) w Unicode; wyzsze pozycje (ramki, symbole) zastepuje '?'. */
static const uint16_t atari_latin[38] = { 0x00C7, 0x00FC, 0x00E9, 0x00E2, 0x00E4, 0x00E0, 0x00E5, 0x00E7, 0x00EA, 0x00EB, 0x00E8, 0x00EF, 0x00EE, 0x00EC, 0x00C4, 0x00C5, 0x00C9, 0x00E6, 0x00C6,
    0x00F4, 0x00F6, 0x00F2, 0x00FB, 0x00F9, 0x00FF, 0x00D6, 0x00DC, 0x00A2, 0x00A3, 0x00A5, 0x00DF, 0x0192, 0x00E1, 0x00ED, 0x00F3, 0x00FA, 0x00F1, 0x00D1 };
static int tag_name(const char *key, const char *want) {
    for (; *want; key++, want++) { const unsigned c = (unsigned char)*key; if ((c >= 'A' && c <= 'Z' ? c + 32u : c) != (unsigned)*want) return 0; }
    return *key == '\0';
}
static maktabasauti_result_t MAKTABASAUTI_CALL dvsm_get_tag(const void *state, const char *key, char *buf, size_t cap, size_t *needed) {
    const dvsm_t *d = (const dvsm_t *)state;
    char out[2u * DVSM_TAG_MAX + 1u];
    size_t i, len, n = 0;
    int t;
    if (needed) *needed = 0;
    if (!d || !key || !key[0] || (cap && !buf)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if (tag_name(key, "title")) t = d->tag_len[DVSM_TAG_TITL] ? DVSM_TAG_TITL : DVSM_TAG_INFO;      /* INFO wg dokumentacji WinReca: "np. pelny tytul" */
    else if (tag_name(key, "artist") || tag_name(key, "author")) t = DVSM_TAG_AUTH;
    else if (tag_name(key, "comment") || tag_name(key, "info")) t = DVSM_TAG_INFO;
    else return MAKTABASAUTI_E_OUT_OF_RANGE;
    for (len = 0; len < d->tag_len[t] && d->tag[t][len]; len++) {}                                 /* tekst konczy NUL albo koniec ciasteczka */
    while (len && d->tag[t][len - 1u] == ' ') len--;
    if (!len) return MAKTABASAUTI_E_OUT_OF_RANGE;
    for (i = 0; i < len; i++) {
        const unsigned c = d->tag[t][i];
        if (c >= 0x80u && c < 0x80u + 38u) { const unsigned u = atari_latin[c - 0x80u]; out[n++] = (char)(0xC0u | (u >> 6)); out[n++] = (char)(0x80u | (u & 63u)); }
        else out[n++] = (c >= 0x20u && c < 0x7Fu) ? (char)c : (c == '\r' || c == '\n' || c == '\t') ? ' ' : '?';
    }
    out[n] = '\0';
    if (needed) *needed = n + 1u;
    if (cap < n + 1u) return MAKTABASAUTI_E_BUFFER_TOO_SMALL;
    memcpy(buf, out, n + 1u);
    return MAKTABASAUTI_OK;
}

static const char *MAKTABASAUTI_CALL dvs_last_error(const void *state) { (void)state; return NULL; }

const maktabasauti_codec_t maktabasauti_dvs_avr_desc = {
    sizeof(maktabasauti_codec_t), MAKTABASAUTI_ABI_VERSION, "atari-avr-pcm", "Atari AVR PCM (streaming)", "maktabasauti_dvs",
    MAKTABASAUTI_CODEC_FLAG_STREAMING | MAKTABASAUTI_CODEC_FLAG_HAS_SEEK, 0u, NULL,
    avr_probe, avr_open, avr_read, avr_seek, avr_reset, avr_flush, NULL, dvs_last_error, NULL, avr_close, { NULL }, { NULL }
};
const maktabasauti_codec_t maktabasauti_dvs_dvsm_desc = {
    sizeof(maktabasauti_codec_t), MAKTABASAUTI_ABI_VERSION, "atari-falcon-dvsm-pcm", "Atari Falcon DVSM (PCM, Pack-2, Pack-4, Pack-5 ADPCM; streaming)", "maktabasauti_dvs",
    MAKTABASAUTI_CODEC_FLAG_STREAMING | MAKTABASAUTI_CODEC_FLAG_HAS_SEEK | MAKTABASAUTI_CODEC_FLAG_HAS_TAGS, 0u, NULL,
    dvsm_probe, dvsm_open, dvsm_read, dvsm_seek, dvsm_reset, dvsm_flush, dvsm_get_tag, dvs_last_error, NULL, dvsm_close, { NULL }, { NULL }
};
const maktabasauti_codec_t *maktabasauti_dvs_avr_codec(void) { return &maktabasauti_dvs_avr_desc; }
const maktabasauti_codec_t *maktabasauti_dvs_dvsm_codec(void) { return &maktabasauti_dvs_dvsm_desc; }
