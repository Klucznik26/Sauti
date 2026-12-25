/* Organya (.org), Org-01, Org-02 i Org-03.
 * Zegar punktow i wzory amplitudy sa w nocie Bavi_H (OrgMaker Notes, 2011-2012).
 * Bajt 255 nie zmienia glosnosci ani panu. Bajty glosnosci 0..254 nie sa
 * przeliczone na V. Perkusja nie ma prawa odtwarzania.
 * Org-10 i Org-16 nie sa opisane. Ten opis nie jest w rejestrze odtwarzacza.
 * Gdy zadna grajaca nuta nie przecina startu ani konca, odczyt nie ma konca.
 * Opcja loop=off konczy taki odczyt po jednym pasie [0, koniec). Brak opcji
 * i loop=on zostawiaja powtorzenie. Zla wartosc loop jest bledem argumentu.
 * Ogon pi, ktory dochodzi do nastepnej grajacej nuty, jest odmowa. */
#ifndef MAKTABASAUTI_ORG_H
#define MAKTABASAUTI_ORG_H

#include "maktabasauti_codec.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Punkty na sekunde dla klawisza 0..95 i Freq 100..1900. 0, gdy para jest poza nota. */
uint32_t MAKTABASAUTI_CALL maktabasauti_org_point_rate(unsigned key, unsigned freq);

/* Dlugosc okresu posredniej fali, w punktach. 0, gdy klawisz jest poza 0..95. */
unsigned MAKTABASAUTI_CALL maktabasauti_org_period(unsigned key);

/* Probka posredniej fali. wave ma 256 bajtow ze znakiem. Zwraca 1 albo 0. */
int MAKTABASAUTI_CALL maktabasauti_org_point(unsigned key, uint32_t index, const int8_t *wave, int *sample);

/* A = 10^(V-1) dla V z [0, 1]. Zwraca 1 albo 0. */
int MAKTABASAUTI_CALL maktabasauti_org_amplitude(float v, float *amplitude);

/* Pan: P z [0, 1], 0 to lewo, 0,5 srodek, 1 prawo. Baza wykladnika to 20. */
int MAKTABASAUTI_CALL maktabasauti_org_pan(float p, float *left, float *right);

extern const maktabasauti_codec_t maktabasauti_org_desc;

#ifdef __cplusplus
}
#endif
#endif
