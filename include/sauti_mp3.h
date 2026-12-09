#ifndef SAUTI_MP3_H
#define SAUTI_MP3_H
#include <stddef.h>
#include <stdint.h>
/* Własny dekoder MPEG audio (warstwy I, II i III). Nie używa minimp3.
   Gorące sumy syntezy, wiersz IMDCT, nakładanie okna długiego i krótkiego,
   odwrócenie nieparzystych podpasm, iloczyn okna, złożenie okna
   polifazowego, motylek MS, intensity stereo, przeplot krótkich bloków,
   antyaliasing, czynnik 2^(q/4)
   i zejście po drzewie
   Huffmana są w NASM
   (sauti_mp3_synth.asm); odpowiednik w C jest w src/portable.
   Odtwarzacz idzie przez sauti_decoder_mp3_ops, które woła odczyt
   strumieniowy poniżej. */
float sauti_mp3_dot_asm(const float *a, const float *b, size_t n);
float sauti_mp3_stride_sum_asm(const float *p, size_t stride, size_t n);
/* Suma wiersza IMDCT: (float)Σ (double)x[k]*(double)coef[k], k od 0. n=0 albo
   pusty wskaźnik daje 0. */
float sauti_mp3_imdct_row_asm(const float *x, const float *coef, size_t n);
/* Nakładanie okna długiego bloku, 18 próbek, float: t[i] = ov[i] + y[i]*win[i],
   ov[i] = y[18+i]*win[18+i]. Pusty wskaźnik nic nie zapisuje. */
void sauti_mp3_overlap18_asm(float *ov, const float *y, const float *win, float *t);
/* Złożenie trzech okien krótkich, float. y0, y1 i y2 mają po 12 próbek
   (IMDCT już pomnożone przez okno). Dla i od 0 do 5: t[i] = ov[i],
   t[6+i] = ov[6+i] + y0[i], t[12+i] = y0[6+i] + y1[i],
   ov[i] = y1[6+i] + y2[i], ov[6+i] = y2[6+i], ov[12+i] = 0.
   Pusty wskaźnik nic nie zapisuje. */
void sauti_mp3_overlap_short_asm(float *ov, const float *y0, const float *y1,
                                 const float *y2, float *t);
/* Nieparzyste podpasmo: neguje próbki 1, 3, …, 17. Parzyste podpasmo
   i pusty wskaźnik nic nie zapisują. */
void sauti_mp3_freq_invert_asm(float *t, int sb);
/* dst[i] = a[i] * b[i], float, od i = 0. Pusty wskaźnik nic nie zapisuje.
   n = 0 też. To samo miejsce na dst i a jest dozwolone. */
void sauti_mp3_scale_asm(float *dst, const float *a, const float *b, size_t n);
/* 512 próbek okna z linii 1024. Blok i od 0 do 7, j od 0 do 31:
   u[i*64+j] = fifo[i*128+j], u[i*64+32+j] = fifo[i*128+96+j].
   Pusty wskaźnik nic nie zapisuje. */
void sauti_mp3_gather_asm(float *u, const float *fifo);
/* Motylek MS, float. L[i] = M+S, R[i] = M−S. Pusty wskaźnik skali nie mnoży.
   Inaczej oba wyniki są mnożone przez *scale. Pusty L albo R nic nie zapisuje.
   n = 0 też. */
void sauti_mp3_ms_asm(float *L, float *R, size_t n, const float *scale);
/* Intensity stereo, float. L[i] = M*a, R[i] = M*b. M to dotychczasowe L.
   Stare R nie wchodzi do iloczynu. Pusty L albo R nic nie zapisuje. n = 0 też. */
void sauti_mp3_is_asm(float *L, float *R, size_t n, float a, float b);
/* Przeplot krótkich bloków. Najpierw kopia 576 próbek, potem dla pasm
   od short_start do 12 i okien 0..2: xr[(f/6)*18 + w*6 + f%6] = kopia[pos++],
   f = bands[pasmo] + k. 0, gdy pos kończy na 576. Inaczej -1.
   Pusty wskaźnik zwraca -1 i nic nie zapisuje. */
int sauti_mp3_reorder_asm(float *xr, const int16_t *bands, int switch_samples, int short_start);
/* 2^(q/4). q dzieli się przez 4 ku zeru, ujemna reszta schodzi do 0..3.
   Wynik to ldexp wartości qtab[reszta]. Pusty wskaźnik daje 0.
   Wejście normalne zaokrągla się do parzystej, gdy wynik jest podnormalny. */
float sauti_mp3_qexp_asm(const float *qtab, int q);
/* Motylek antyaliasingu, osiem par na podpasmo. Górna próbka to
   bu*cs - bd*ca, dolna bd*cs + bu*ca. nsb <= 0 albo pusty wskaźnik
   nic nie zapisuje. */
void sauti_mp3_antialias_asm(float *xr, const float *cs, const float *ca, int nsb);
/* Zejście po drzewie Huffmana, co najwyżej 19 bitów, MSB pierwszy.
   Liść to 0x8000|symbol. 0 zapisuje *sym. -1 zostawia *sym.
   Pusty wskaźnik zwraca -1 i nie rusza *bit. */
int sauti_mp3_huff_walk_asm(const uint8_t *p, size_t *bit, size_t nbits, size_t end,
                            const uint16_t *base, unsigned nn, int *sym);
/* Bity liniowe i znak dużej wartości. v == 15 i linbits > 0 dokleja linbits
   bitów (MSB pierwszy). Wynik poza 0..8206 to -1. Niezero czyta bit znaku.
   0 zapisuje *out. -1 zostawia *out. Pusty wskaźnik zwraca -1 i nie rusza *bit.
   Brak bitów liniowych nie rusza *bit. Brak samego znaku zostawia już
   pobrane bity liniowe. */
int sauti_mp3_huff_magnitude_asm(const uint8_t *p, size_t *bit, size_t nbits, size_t end,
                                 int v, int linbits, int *out);

typedef struct SautiMp3 SautiMp3;
SautiMp3 *sauti_mp3_new(void);
void sauti_mp3_free(SautiMp3 *m);

/* Cały bufor. *pcm dostaje malloc (przeplot float), wołający zwalnia.
   *frames to próbki na kanał. 0 = jest choć jedna ramka Layer III z dopuszczonej
   wersji. -1 = brak takiej ramki, uszkodzony nagłówek albo brak pamięci.
   Warstwy I/II kończą odczyt (jeśli wcześniej była dobra ramka, zostaje to,
   co już zdekodowane). Free format (bitrate_index 0) bierze długość ramki
   z następnego nagłówka; sama jedna ramka albo bitrate ponad 640 kb/s
   jest odrzucany. Zła suma CRC-16 (11172-3: dolne 16 bitów nagłówka i side
   info) nie kończy pliku: ta ramka jest ciszą długich bloków, a jej main
   data wchodzi do zbiornika. Końcowy ID3v1 (128 B od „TAG”) i poprawna
   stopka APEv2 nie wchodzą w ten odczyt; zła albo za duża stopka zostaje.
   Emphasis 1 i 3 filtruje PCM po syntezie (50/15 µs oraz J.17). 0 i 2
   zostawiają próbki. */
int sauti_mp3_decode_mpeg1(const uint8_t *data, size_t n, float **pcm, size_t *frames, int *sample_rate, int *channels);
/* To samo, plus MPEG-2 i MPEG-2.5 Layer III (576 próbek na ramkę).
   Kolejna ramka może mieć inny bitrate. Częstotliwość i liczba kanałów zostają.
   Dual channel (mode 2) ma dwa kanały i tę samą informację poboczną co stereo.
   Emphasis 1 i 3 filtruje PCM po syntezie. Stan filtra przechodzi między ramkami. */
int sauti_mp3_decode_layer3(const uint8_t *data, size_t n, float **pcm, size_t *frames, int *sample_rate, int *channels);
/* Layer II, 1152 próbek na ramkę. MPEG-1: 32 / 44,1 / 48 kHz. MPEG-2: 22,05 /
   24 / 16 kHz. MPEG-2.5: 11,025 / 12 / 8 kHz, ta sama tablica alokacji co
   MPEG-2. Ten odczyt jest jednorazowy i odrzuca inne warstwy. Strumień
   sauti_mp3_open czyta też Layer II. CRC-16 (11172-3) obejmuje bajty 3–4
   nagłówka, alokację i scfsi. Zła suma daje ciszę tej ramki i nie kończy
   pliku. Dual channel ma składnię stereo: dwa kanały, osobna alokacja na całe
   sblimit. Free format bierze długość z następnego nagłówka (slot 1 bajt).
   W MPEG-1 idzie tablicą B.2a przy 48 kHz i B.2b przy 44,1 oraz 32 kHz,
   a sufit to 384 kb/s. W MPEG-2 i MPEG-2.5 sufit to 160 kb/s.
   Sama jedna ramka jest odrzucana. Warstwa I jest odrzucana. Końcowy ID3v1
   i poprawna stopka APEv2 nie wchodzą w ten odczyt. Emphasis 1 i 3 filtruje
   PCM po syntezie. MPEG-1 stereo może nieść w ancillary rozszerzenie
   13818-3: konfiguracje 3/2, 3/1, 3/0, 2/2 i 2/1, procedury 0, 1 i 3.
   *channels jest wtedy liczbą kanałów prezentacji (do 5), w kolejności
   L, R, potem C, potem S albo LS, RS. Zła suma CRC rozszerzenia zostawia
   zgodne stereo. Odtwarzacz SDL odrzuca więcej niż dwa kanały.
   *pcm i *frames jak wyżej. */
int sauti_mp3_decode_layer2(const uint8_t *data, size_t n, float **pcm, size_t *frames, int *sample_rate, int *channels);
/* Layer I, 384 próbki na ramkę. MPEG-1: 32 / 44,1 / 48 kHz. MPEG-2: 22,05 /
   24 / 16 kHz. MPEG-2.5: 11,025 / 12 / 8 kHz, ta sama alokacja 4-bitowa i
   tabela bitrate co MPEG-2. Ten odczyt jest jednorazowy i odrzuca inne
   warstwy. Strumień sauti_mp3_open czyta też Layer I. Alokacja: 0 bez
   próbek, 1..14 to 2..15 bitów, 15 zabronione. CRC-16 obejmuje bajty 3–4
   nagłówka i pierwsze 128 (mono) albo 256 bitów audio_data. Zła suma daje
   ciszę tej ramki. Free format (bitrate_index 0) bierze długość z następnego
   nagłówka tej samej wersji i częstotliwości. Slot ma 4 bajty, padding dodaje
   jeden slot. Szukanie kończy się na ramce najwyższego bitrate tabeli
   (MPEG-1 448 kb/s, MPEG-2 i 2.5 256 kb/s). Sama jedna ramka jest odrzucana.
   Końcowy ID3v1 i poprawna stopka APEv2 nie wchodzą w ten odczyt.
   Emphasis 1 i 3 filtruje PCM po syntezie. *pcm i *frames jak wyżej. */
int sauti_mp3_decode_layer1(const uint8_t *data, size_t n, float **pcm, size_t *frames, int *sample_rate, int *channels);

/* Odczyt z bufora w pamięci: pierwsza potwierdzona warstwa I, II albo III.
   Przewijanie w tył odtwarza stan od pierwszej ramki, także pamięć deemfazy.
   Znacznik Xing/Info (LAME, Lavc, Lavf) obcina ciszę kodera tylko w Layer III.
   Przy CRC LAME
   kładzie ten znacznik dwa bajty wcześniej. *frames to próbki na kanał po
   obcięciu. Zła CRC ramki daje ciszę i nie zmienia tej długości. Free format
   jest w Layer III, Layer I oraz w Layer II. W Layer I slot ma 4 bajty,
   w Layer II jeden bajt. MPEG-1 Layer II free format idzie tablicą B.2a
   przy 48 kHz i B.2b przy 44,1 oraz 32 kHz. W Layer II *channels może być
   liczbą prezentacji rozszerzenia wielokanałowego (3..5); przewinięcie
   w tył zeruje też filtry tych kanałów. Indeks ramek pomija końcowy
   ID3v1 i poprawną stopkę APEv2. */
typedef struct SautiMp3Stream SautiMp3Stream;
SautiMp3Stream *sauti_mp3_open(const uint8_t *data, size_t n, int *sample_rate, int *channels, uint64_t *frames);
size_t sauti_mp3_read(SautiMp3Stream *s, float *dst, size_t frames);
int sauti_mp3_seek(SautiMp3Stream *s, uint64_t frame);
void sauti_mp3_close(SautiMp3Stream *s);
#endif
