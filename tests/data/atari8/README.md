# Pliki testowe Atari 8-bit

## POKEY_1999.mpd

Utwór wygenerowany przez ChatGPT na zlecenie właściciela projektu, specjalnie na potrzeby Sauti. Właściciel udostępnił go do testów Sauti (2026-12-25).

| Cecha | Wartość |
|---|---|
| Rozmiar | 2256 bajtów |
| SHA-256 | `dd431fb62220a6a2454527e3f6acaa96cfb16df1a1fe240bfbea0d39c2aacb45` |
| Kodek | `mpd` |
| Dźwięk | 48000 Hz, mono, S16 |
| Długość | 20100818 ramek (418,767 s), naturalny koniec |
| Szczyt | 28802 |
| SHA-256 całego PCM S16LE | `86e41933e251929137f02c309ce4aeb3dd24f43ff4806f17c6a32afa12a51060` |

Tę samą długość i te same próbki daje oryginalny odtwarzacz 6502 uruchomiony w emulatorze; opis porównania jest w `docs/ATARI8_MPD_DERIVED_DOUBLEPLAY.md`.

Test: `make test-atari8-mpd-file`. Zmiana skrótu PCM oznacza zmianę dźwięku. Nowy wzorzec wolno zapisać dopiero po ponownym porównaniu z odtwarzaczem 6502.
