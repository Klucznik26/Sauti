# RMT v1: Ayo Electronic Odyssey — bajt `$7f`

2026-12-23. Zewnętrzny plik użytkownika `Ayo_Electronic_Odyssey.rmt`,
6943 bajty, SHA-256
`de0bb81ddb52bc39d894de4bde206ae4682750e1b1e85dc94c0db815e7971a90`.
Muzyka nie jest dołączona do repozytorium.

ASAP podaje `TIME 04:11.901 LOOP`. Wcześniejsza próba urywała się przy
logicznym ticku 3840, około 77,014 s, sequence=20, row=32. Parser odrzucał
bajt `$7f` (nuta 63, bity 7–6 równe 1). Poprzedzające 3840 wierszy rejestrów
zgadzało się z ASAP.

Player RMT4, z którego ASAP korzysta dla tego pliku, ma
`FEAT_CONSTANTSPEED` równe 0. Przy nucie 63 sprawdza bit 7 całego bajtu.
Opis formatu na gałęzi dev z 2026-10-29 nazywa `$7f` brakiem zdarzenia.
Player RMT4 i skaner długości ASAP traktują ten bajt jako prędkość;
Sauti zostaje przy playerze. Bit 7 czysty, czyli `$3f` i `$7f`, zapisuje następny bajt jako prędkość
i czyta dalej ten sam wiersz. `$ff` kończy tor. Inny bajt z bitem 7
ustawionym, czyli `$bf`, jest skokiem. Samotny `$7f` nadal jest obcięty
i nie zmienia stanu. Tor `$2b` na linii 20 zaczyna się od `$7f $05`.

Cykl sterowania, liczony logicznymi tickami, ma 5187 klatek wstępu
i pętlę 12560 klatek. Pętla trwa 251,902 s, czyli podane przez ASAP
`04:11.901`. Razem z wstępem unikalny odcinek ma 17747 klatek, 355,931 s.
Klatka 12560 nie jest kopią klatki 0: powtórzenie zaczyna się po wstępie.

18000 logicznych wierszy, czyli wstęp, jedna pętla i 253 klatki drugiego
obiegu, zgadza się z `asapscan -d` we wszystkich dziewięciu rejestrach
POKEY. Od klatki 5187 wiersz `i` jest równy wierszowi `i+12560` i u Sauti,
i u ASAP. LOOP nie oznacza naturalnego EOF.

Niezależne PCM tego samego odcinka, 17328000 próbek mono przy 48 kHz,
nie schodzi się z WAV ASAP. Przy opóźnieniu zero SNR wynosi −2,3 dB.
Po 1 s najlepsze przesunięcie to 13 próbek i korelacja 0,85. Po 100 s
korelacja w oknie ±200 próbek spada do 0,46. Ślad rejestrów pozostaje
zgodny; to nie jest odbiór próbek.

Publiczny SDK z ASan/UBSan przeczytał 361005 ms: 2888040 ramek mono
przy 8 kHz, czyli ten sam odcinek co 18000 klatek logicznych. Wejście
domyślne, auto i jawna linia 0 dają to samo PCM; seek, reset i EOF
przechodzą. To zgodność trzech wejść Sauti, nie porównanie próbek z ASAP.

```sh
python3 tests/test_atari8_rmt_odyssey.py \
  /home/marek/Pulpit/MUZYKA/AyoMusic/Ayo_Electronic_Odyssey.rmt \
  build/rmt-v1-reported-cases/registers
```

Program dump buduje się z `tests/dump_atari8_rmt_registers.c` i źródeł
playera RMT, voice, cycle, core, POKEY oraz PCM. Test wymaga dokładnego
hasha SHA-256 wzorca, kodu wyjścia 0 i 18000 wierszy. Zaliczony przebieg
mówi, że odtwarzanie przechodzi wstęp i złącze pętli. Nie jest porównaniem
niezależnego PCM.
