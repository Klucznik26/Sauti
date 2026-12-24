# Atari 8-bit: przeliczanie na próbki PCM

Dotyczy wszystkich odtwarzaczy POKEY: RMT, SAP, SAP-R, LZSS, VGM, MPT, MD1 i CMC.

## Co się zmieniło (24.12.2026)

Dawniej próbka była zwykłą średnią poziomu z czasu jej trwania. Ściszało to
wysokie tony (3 dB przy 0,44 częstotliwości próbkowania) i odbijało składowe
spoza pasma z powrotem do słyszalnego zakresu.

Teraz średnie liczone są na siatce 8 razy gęstszej i przechodzą przez filtr
256-punktowy (sinc z oknem Kaisera). Filtr liczy asembler (`sauti_pcm_fir`,
SSE2); wersja przenośna w C daje te same bity. Współczynniki tworzy
`scripts/generate_atari8_pcm_fir.py`. Pomysł przeliczania z filtrem pasmowym
jest ogólnie znany i stosuje go też ASAP; kod i współczynniki są własne.

Włącza to `atari8_pcm_set_band_limited`. Zwykła średnia zostaje dla
diagnostyki i dla testów, których wzorce PCM na niej powstały (MD2).
Wyjście jest opóźnione o 16 próbek, liczba i chwile ramek bez zmian.

Do 24.12.2026 pliki SAP typu D i S otwierały się inną ścieżką i filtra nie
włączały (758 z 6337 plików ASMA). Ton poza słyszalnym pasmem odbijał się
wtedy jako pisk, na przykład w `Amorada.sap` 12430 Hz przy 44,1 kHz. Teraz
filtr mają wszystkie typy; pilnuje tego `test_ultrasonic`
w `tests/test_atari8_sapb.c`: ton 32 kHz (`AUDF` 0) ma dać ciszę w typach
B, D i S przy 44,1 i 48 kHz, a ton słyszalny ma być słyszany.

## Pomiar

`tests/test_atari8_pcm_band.c`, 8–192 kHz: nierówność do 0,43 częstotliwości
próbkowania poniżej 0,1 dB, składowe spoza pasma tłumione o ponad 80 dB.

Czysty ton prostokątny z rejestru (1508 Hz), odchyłka harmonicznych od teorii:

| Częstotliwość | ASAP 44,1 kHz | Sauti 44,1 kHz | ASAP 48 kHz | Sauti 48 kHz |
|---|---|---|---|---|
| 7540 Hz | +0,40 dB | −0,01 dB | +0,24 dB | 0,00 dB |
| 13572 Hz | +1,40 dB | −0,02 dB | +1,00 dB | −0,02 dB |
| 19604 Hz | +2,74 dB | −0,13 dB | +2,60 dB | −0,04 dB |

Wysokość dźwięku ASAP odbiega o około 0,005% przy 44,1 kHz i 0,002% przy
48 kHz. Pozostała różnica widma względem ASAP w wysokich tonach pochodzi więc
z ASAP i nie należy jej naśladować.

Porównanie przebiegów próbka po próbce nie jest miarą zgodności: faza każdego
kanału zależy od chwili pierwszego zapisu i także na prawdziwym Atari jest
przypadkowa. Dla pojedynczych głosów kształt fali zgadza się w 0,99–1,00.

## Szybkość

Większość taktów POKEY nic nie zmienia w dźwięku: liczniki tylko maleją, a
generatory szumu się przesuwają. Takie takty wykonuje jednym ciągiem jądro
`sauti_pokey_quiet` (asembler, z przenośnym bliźniakiem w C), a poziom trafia
do przeliczania od razu na cały odcinek. Każdy takt, w którym coś się dzieje
(koniec odliczania, filtr, zapis `STIMER`, odbiornik, zmiana `AUDCTL`), liczy
nadal pełny model. Korzystają z tego CMC, RMT, SAP-R, LZSS, MPT i VGM. SAP
z kodem 6502 i MD1 nadal idą takt po takcie, ale z tym samym jądrem.

Dwa zmierzone moduły CMC, minuta dźwięku przy 48 kHz: 5,47 s → 0,72 s oraz
5,19 s → 1,40 s, wynik bajt w bajt ten sam.

Testy: `tests/test_atari8_pokey_quiet.c` porównuje cały stan układu z pełnym
modelem i sprawdza, że każdy znacznik oczekującego zdarzenia blokuje skrót;
`tests/test_atari8_core_pcm.c` porównuje próbki, chwile ramek i stan
z renderowaniem takt po takcie. Oba są w `tests/run_atari8_pokey_dac_tests.sh`.
