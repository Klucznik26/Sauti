#ifndef SAUTI_MP3_H
#define SAUTI_MP3_H
#include <stddef.h>
#include <stdint.h>
/* Własny dekoder MPEG-1 Layer III. Nie używa minimp3 i nie jest jeszcze
   podpięty pod sauti_decoder_mp3_ops. Gorące sumy syntezy są w NASM
   (sauti_mp3_synth.asm); odpowiednik w C jest w src/portable. */
float sauti_mp3_dot_asm(const float *a, const float *b, size_t n);
float sauti_mp3_stride_sum_asm(const float *p, size_t stride, size_t n);

typedef struct SautiMp3 SautiMp3;
SautiMp3 *sauti_mp3_new(void);
void sauti_mp3_free(SautiMp3 *m);

/* Cały bufor. *pcm dostaje malloc (przeplot float), wołający zwalnia.
   *frames to próbki na kanał. 0 = jest choć jedna ramka MPEG-1 Layer III.
   -1 = brak takiej ramki, uszkodzony nagłówek albo brak pamięci.
   MPEG-2, MPEG-2.5, free format i warstwy I/II kończą odczyt (jeśli wcześniej
   była dobra ramka, zostaje to, co już zdekodowane). */
int sauti_mp3_decode_mpeg1(const uint8_t *data, size_t n, float **pcm, size_t *frames, int *sample_rate, int *channels);
#endif
