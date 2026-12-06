# TwinVQ AOT 7 — alokator hosta i pamięć robocza

Data: 2026-12-06. Gałąź robocza `feature/twinvq-memory`, baza `3ef8214`.
**Status: PASS na Fedorze: `make test-aac-twinvq` (30fd00b), `make test-aac-er-twinvq-config` (66d1163), `git diff --check main...HEAD` bez uwag.**

## Zakres

- Zachowano dotychczasowe `sauti_aac_twinvq_new` z alokatorem libc dla samodzielnych klientów.
- Dodano `sauti_aac_twinvq_new_with_allocator`: kopiuje callbacki alloc/free i kontekst user, waliduje rozmiar struktury; opcjonalny reason odróżnia brak pamięci od błędnych parametrów.
- Ścieżka MaktabaSauti przekazuje callbacki hosta. Stan, tablica cosinusów, kopie stanu i bufor roboczy są zwalniane przez ten sam alokator. Kontekst user musi żyć dłużej niż stan i jego kopie.
- Dotychczasowa pełna ścieżka ramki wykonywała 10 bezpośrednich alokacji: indeksy, kopia stanu, side info, tymczasowe widmo, pięć tablic widma i PCM. Teraz wykonuje jedną alokację TwinVqWork z tablicami double o długości block*channels. Workspace jest zwalniany po ramce, także przy odmowie. Rozmiary stanu punktów kontrolnych nie obejmują workspace.
- Algorytm rekonstrukcji widma, LTP, TNS i PCM nie jest zmieniany. Stan i PCM są publikowane dopiero po powodzeniu dekodowania. Dodano SAUTI_AAC_REASON_NO_MEMORY (na końcu istniejącego enum); silnik zwraca MAKTABASAUTI_E_NO_MEMORY bez oznaczania ramki jako uszkodzonej. Błąd odczytu pozostaje lepki zgodnie z kontraktem silnika; test przewiduje reset i ponowny odczyt.
- Nowy stan TwinVQ jest przygotowywany przed zwolnieniem poprzedniego w core_reset; setup sprawdza zarówno inicjalizację, jak i ponowną inicjalizację po próbnym dekodowaniu. Flush TwinVQ sprawdza powodzenie alokacji przed odrzuceniem danych wejściowych.
- Brak zmian w ER TwinVQ, BSAC, EP, RMT i SAP. Nie dodano nowych obsługiwanych strumieni.

## Odbiór

Na Fedorze z katalogu repozytorium:

```sh
git fetch origin
git switch feature/twinvq-memory
git pull --ff-only
make test-aac-twinvq
make test-aac-er-twinvq-config
git diff --check 3ef82141572b88af35af2eda84ddc2ea652ae0a2 HEAD
```

Zestaw TwinVQ obejmuje 7 istniejących fixture PCM, 15000 losowych jednostek, kopie stanu, atomowe odmowy i publiczny MP4/seek. Nowe testy: błędny alokator, wymuszenie błędów obu alokacji konstruktora i kopii, awaria jedynej alokacji ramki z kontrolą widma, PCM i ponownego dekodowania, licznik żywych bloków, dokładnie jedna alokacja każdej poprawnej ramki, publiczny alokator i odmowa odczytu z resetem.

Wymagany wynik: wszystkie testy PASS, ASan/UBSan i wykrywanie wycieków bez błędów. Zgodność z oryginalnym PCM musi zostać potwierdzona przez istniejące testy referencyjne; porównanie ścieżki libc z alokatorem hosta samo w sobie nie jest niezależnym wzorcem.

## Ograniczenia

Liczba 10 → 1 dotyczy bezpośrednich alokacji TwinVQ podczas ramki, nie całego silnika ani zapisu checkpointów. Nie jest to dowód spadku szczytowego zużycia RAM o 90%; jeden większy bufor istnieje przez całą ramkę. Nie mierzono wydajności i nie wykonano jeszcze pełnych testów publicznego API pod każdą możliwą awarią alokatora (w tym reconfigure i seek). Nie scalać do main przed wykonaniem regresji.

## Wynik odbioru na Fedorze (2026-12-06)

Po poprawieniu przesłaniania wskaźnika workspace przez licznik okna TNS (30fd00b) kompilacja z -Wall -Wextra -Werror oraz ASan/UBSan zakończyła się pomyślnie. Uruchomienie z ASAN_OPTIONS=detect_leaks=1: PASS TwinVQ. Wszystkie 7 fixture (136 jednostek) mieszczą się w tolerancji 0,502 kroku 16-bit; maksimum 0,5001. Testy losowe: 13679 zdekodowanych, 1321 odrzuconych, razem 15000. Testy alokatora, OOM konstruktora/kopii/ramki, ponownego dekodowania, PCM, widma, własności pamięci oraz publicznego silnika i seek przeszły. Nie zgłoszono błędów sanitizerów. Źródło: log terminala użytkownika, nie wykonanie w środowisku asystenta. Nie wykonano pełnej macierzy awarii publicznego API.

Regresja ER TwinVQ ASC na Fedorze (66d1163): 6656 konfiguracji, 414592 ucięcia bitowe, 414808 atomowych odmów łącznie, ASan/UBSan i wykrywanie wycieków bez zgłoszonych błędów. `git diff --check main...HEAD` bez komunikatów. Kryteria odbioru tego etapu spełnione; nie oznacza to ukończenia ER TwinVQ ani kompletnej macierzy OOM.
