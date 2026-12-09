#ifndef SAUTI_MP3_H
#define SAUTI_MP3_H
#include <stddef.h>
#include <stdint.h>
/* Własny dekoder Layer III. Nie używa minimp3. Gorące sumy syntezy są w NASM
   (sauti_mp3_synth.asm); odpowiednik w C jest w src/portable.
   Odtwarzacz idzie przez sauti_decoder_mp3_ops, które woła odczyt poniżej. */
float sauti_mp3_dot_asm(const float *a, const float *b, size_t n);
float sauti_mp3_stride_sum_asm(const float *p, size_t stride, size_t n);

typedef struct SautiMp3 SautiMp3;
SautiMp3 *sauti_mp3_new(void);
void sauti_mp3_free(SautiMp3 *m);

/* Cały bufor. *pcm dostaje malloc (przeplot float), wołający zwalnia.
   *frames to próbki na kanał. 0 = jest choć jedna ramka Layer III z dopuszczonej
   wersji. -1 = brak takiej ramki, uszkodzony nagłówek albo brak pamięci.
   Free format i warstwy I/II kończą odczyt (jeśli wcześniej była dobra ramka,
   zostaje to, co już zdekodowane). */
int sauti_mp3_decode_mpeg1(const uint8_t *data, size_t n, float **pcm, size_t *frames, int *sample_rate, int *channels);
/* To samo, plus MPEG-2 i MPEG-2.5 Layer III (576 próbek na ramkę). */
int sauti_mp3_decode_layer3(const uint8_t *data, size_t n, float **pcm, size_t *frames, int *sample_rate, int *channels);

/* Odczyt z bufora w pamięci. Przewijanie w tył odtwarza stan od pierwszej ramki.
   Znacznik Xing/Info z polami LAME, Lavc albo Lavf obcina ciszę kodera.
   *frames to próbki na kanał po tym obcięciu. */
typedef struct SautiMp3Stream SautiMp3Stream;
SautiMp3Stream *sauti_mp3_open(const uint8_t *data, size_t n, int *sample_rate, int *channels, uint64_t *frames);
size_t sauti_mp3_read(SautiMp3Stream *s, float *dst, size_t frames);
int sauti_mp3_seek(SautiMp3Stream *s, uint64_t frame);
void sauti_mp3_close(SautiMp3Stream *s);
#endif
