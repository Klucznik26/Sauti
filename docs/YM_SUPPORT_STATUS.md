# YM decoder — accepted baseline (2026-10-27)

## Decision

Close the *basic YM playback implementation* phase. Do not conflate this
with cycle-accurate ST-Sound parity. Further YM changes require a concrete
regression, a real affected file, or verifiable reference discrepancy.

## Supported paths

- YM2, YM3, YM3b, YM5 and YM6 PSG register dumps via the portable decoder.
- Tone, noise, envelope, seek and the tested YM5/6 effects.
- YM supplied inside supported LHA archives (unpacked in memory).
- Optional YM2 Mad Max external unsigned PCM8 samples. The Linux SDL player
  activates the bank only for YM2 songs with nonzero-timer R10-bit7 triggers.
  Caller-owned PCM buffers are retained until decoder close.

Linux SDL bank convention: set `SAUTI_YM2_BANK_DIR` to a directory of
`0.raw` through `127.raw` files (unsigned 8-bit headerless PCM); individual
files are limited to 1 MiB. No sample data is distributed.

## Verification performed on Fedora

User-reported successful runs of:

- `make test-ym-extended`: main PSG regressions, malformed files, YM LHA
  archive tests and Mad Max PCM regression including voice C masking.
- `make test-ym-sanitize`: same relevant decoder tests under ASan/UBSan,
  with ASan leak detection enabled.
- `make window-pipewire`: Linux SDL/PipeWire player compiles with `-Werror`.
- Live ANCOOL1.YM playback: unpacked LHA YM2, 92 s, mono 44100 Hz.
- Live synthetic Mad Max fixture: three bank files loaded and output audible.
  A user reported hearing sound; the three events were not separately
  verified by ear.

Expected negative archive test message:
`Sauti LHA: cannot open archive: Unrecognized archive format`.

## Explicit limitations

- No claim of bit-exact or hardware-cycle-accurate rendering.
- Historical ST-Sound/Mad Max samples are not bundled; a user-supplied bank
  is required for full intended percussion in affected YM2 songs.
- The external PCM8 bank layout is Sauti-specific; native ST-Sound bank
  compatibility and historical sample identities are not established.
- Precise historical sample timing, DAC mixing and rendition compared with
  ST-Sound remain unverified.
- New SDL bank loader has compiled and run in the user's live session,
  but its invalid-bank error paths have not been independently exercised
  under sanitizers.

## Future work is conditional, not a release blocker

Only reopen YM with reproducible evidence of a genuine compatibility fault.
Keep tests as regression gates. Prioritize other decoders instead of extending
YM indefinitely.

## Sprawdzenie 2026-12-08: czy YM jest ukończony

<span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> — **w odtwarzaczu tak (w przyjętym zakresie), w bibliotece MaktabaSauti nie.**

| Sprawdzenie | Wynik |
|---|---|
| `make test-ym-extended`, `test-ym-sanitize`, `test-ym-listening-modes`, `test-ym-reference-tools` | PASS |
| tymczasowy libFuzzer na czytniku YM (4 min) | 192 tys. przebiegów, 0 awarii (cel nie jest jeszcze w repozytorium) |
| `ANCOOL1.ym` rozpakowany, przez publiczne API biblioteki | gra, 92 s |
| `ANCOOL1.YM` w archiwum LHA, przez publiczne API biblioteki | **nie otwiera się** (`E_UNSUPPORTED_FORMAT`) |

Przyczyna: rozpakowanie LHA jest w `sauti_ym_archive.c` przez `libarchive` i używa go tylko odtwarzacz okienkowy; biblioteka celowo nie zależy od `libarchive`. Wpis „YM inside LHA archives” w sekcji „Supported paths” dotyczy więc odtwarzacza.

**Do ukończenia w bibliotece:** rozpakowanie LH5 bez zewnętrznej zależności (albo decyzja o opcjonalnej `libarchive`), tagi tytuł/autor/komentarz z YM5/YM6, usunięcie oznaczenia `experimental`, cel fuzzera w repozytorium. Porównanie brzmienia z ST-Sound pozostaje niewykonane.

## YM metadata — verified (2026-12-09)

The `ym-metadata` branch exposes the three validated YM5/YM6 text fields through the public MaktabaSauti `get_tag` API (`title`, `artist`/`author`, `comment`, case insensitive). Missing/empty tags return `E_OUT_OF_RANGE`; the required size includes the terminating NUL. YM2/YM3/YM3b have no such tags. Valid UTF-8 is preserved; for unmarked non-UTF-8 text the existing DVSM Atari ST Latin subset is used, with unmapped high bytes replaced by `?`. This fallback is a policy, not a claim that every historical YM file uses Atari ST encoding.

No new runtime dependency or change to the assembler synthesis engine. User-reported Fedora verification, recorded 2026-12-09: `make test-ym-extended test-ym-sanitize` PASS (including 8482 accepted and 10279 rejected malformed mutations); `make test-maktabasauti-ym-tags` PASS under ASan/UBSan with leak detection enabled after test-only fix `f0c3005`. The original 144-byte leak was caused by the test not closing its two caller-owned memory IO objects after failed opens, not by the YM decoder. Metadata implementation is closed within the scope above. The experimental codec flag remains; native LH5, the permanent fuzzer and reference verification remain separate tasks.

## Permanent YM fuzzer — verified (2026-12-09)

`make fuzz-ym` uses the production NASM core; `make fuzz-ym-portable` uses the existing portable C core to permit sanitizer instrumentation inside the synthesis routines. Both exercise raw YM2/YM3/YM3b/YM5/YM6 opening, bounded PCM decoding, deterministic seek/replay, loop bounds, metadata pointer bounds, EOF at a reachable end and rejection of out-of-range seek. `fuzz/make_ym_corpus.py` generates original valid and truncated seeds, with both register layouts and embedded drums. No new runtime dependency. Default 300 seconds per target, configurable via `FUZZ_SECONDS`.

Scope: raw decoder (not the LHA wrapper or public metadata conversion); NASM instructions are not sanitizer-instrumented. User-reported Fedora verification: both targets completed without reported crashes, sanitizer errors or leaks. Short runs (31 seconds each): NASM 684410, portable C 271357. Final runs (301 seconds each): NASM 7679456 (cov 247, ft 815, corpus 193, RSS 427 MB), portable C 3990748 (cov 289, ft 1143, corpus 314, RSS 408 MB). Total: 12625971 executions across both rounds. Permanent raw-YM fuzz target subtask closed; keep targets as regression gates and extend to native LHA/LH5 once implemented. Coverage counters are not directly comparable because NASM instructions are not instrumented.

## Native LH5 — raw core candidate (2026-12-09)

Standalone `sauti_lh5_decode` and CRC16, original code from wire-format descriptions (not implementation code): [LZH block and table description](https://docs.rs/oxiarc-lzhuf/latest/oxiarc_lzhuf/encode/index.html), [LHA method documentation](https://github.com/jca02266/lha/blob/master/header.doc.md). NASM x86-64 System V performs MSB bit reading, canonical Huffman symbol decoding, overlapping LZSS matches and CRC16/ARC. C handles table definitions, canonical tree construction, block orchestration, limits, and provides a portable equivalent for non-x86 and sanitizer testing. No allocator, filesystem access or new runtime dependencies. The raw input/output limits are 16/32 MiB respectively. Output may be partial on failure and must be discarded. No LHA header parsing or CRC validation of archive members yet.

Initial scope: nonzero command-count blocks, complete canonical trees or explicit fixed-symbol tables, 8 KiB dictionary (initial space bytes), matches 3–256 bytes. Zero command count is explicitly rejected pending compatibility evidence; its historical interpretations differ ([analysis](https://entropymine.wordpress.com/2020/11/23/the-blocksize-field-in-lha-compression-format/)). Trailing raw bitstream padding is not validated yet. Test targets `make test-lh5 test-lh5-portable` exercise synthetic fixed/dynamic trees, overlapping copies, initial history, truncation, invalid fields, boundaries and CRC. User-reported Fedora results: both `make test-lh5 test-lh5-portable` PASS with ASan/UBSan and leak detection. Synthetic tests complete; initial external compatibility confirmed for ANCOOL1.YM, not yet for a broader corpus. Next: independently generated LH5 payload comparisons, archive header parser and CRC enforcement, MaktabaSauti/player integration and fuzzing. Existing player libarchive path unchanged until native replacement is verified.

Reference test added: `make test-lh5-reference LH5_ARCHIVE=/path/to/ANCOOL1.YM` compares NASM and portable raw decoder output byte for byte with independently decompressed data and the stored CRC16. The test-only header locator supports levels 0/1/2 for single-member LH5 archives; libarchive is used only as an oracle in this optional test, not linked by the new native decoder. The production header parser is still pending. User-reported Fedora result: original ST-Sound ANCOOL1.YM, LHA level 0, packed 1579 bytes, raw 64404 bytes, CRC16 41b1. Both NASM and portable C returned PASS / byte-identical against libarchive under ASan/UBSan with leak detection. This confirms one real archive, not all LH5 streams. The two built reference executables also accept multiple archive paths directly.

### Extended real-archive LH5 reference results and native level-0 framing (2026-12-09)

User-reported Fedora NASM reference run: 11/11 ST-Sound sample archives returned byte-identical and matched stored CRC16 (ANCOOL1, ND-Loader, ND-Toxygene, Scout, Union Tcb 2, VirtualEscape1, VirtualEscape2, YMKNUCK, enchant1, jess1, jess2), all level 0. Portable C reference result is confirmed for ANCOOL1 only so far. The native LH5 core was not modified.

Added `sauti_ym_lha_native` (original bounded C framing, existing NASM LH5 and CRC hot paths): one member, LHA level 0, LH5 or LH0, mandatory header sum and member CRC16, size limits 16/32 MiB, valid raw YM signature including YM3b, physical EOF or a single zero end marker. No allocator, filesystem access or new dependencies. Level 1/2/3 and other compression methods intentionally rejected for now. This reader is not yet linked into the production player or public API. New ASan/UBSan tests `make test-ym-lha-native test-ym-lha-native-portable`; updated independent reference tool also tests the native level-0 YM framing when applicable. User-reported Fedora verification: `make test-ym-lha-native test-ym-lha-native-portable` both compiled with -Werror and returned PASS under ASan/UBSan with leak detection enabled. Synthetic level-0 LH0/LH5 header checksum, member CRC, bounds, trailer and YM signature tests passed. User-reported updated reference run: 22/22 raw LH5 byte-identical (11 files x NASM/portable C); 18/18 native LHA framing plus YM signature checks (9 files x 2). Union Tcb 2.ym and YMKNUCK.YM were raw-LH5-only because their decompressed prefix did not match a supported YM signature. Their actual format remains to be identified. No change to the tested NASM decoding algorithm.

### Public MaktabaSauti integration candidate (2026-12-09)

The existing YM registry adapter now recognizes level-0 LH0/LH5 prefixes, checks the complete archive with the native reader, allocates expanded input via the host allocator, and keeps that buffer alive through PCM reading, seek, tags and decoder close. Error paths release the buffer. Raw YM remains on the existing path; no synth changes. Portable hot-path implementations were moved without algorithm changes into `src/portable/sauti_lh5_portable.c` to fit the build's NASM/portable selection and MSan source list. The public integration and refactor need compilation and regression verification: `make test-maktabasauti-ym-lha test-maktabasauti-ym-tags test-lh5 test-lh5-portable test-ym-lha-native test-ym-lha-native-portable`; optionally `make PORTABLE=1 OBJDIR=build_portable test-maktabasauti-ym-lha`. No libarchive linked by these targets. Existing player still uses its previous archive helper. Level 1/2/3 unsupported, experimental flag retained, archive fuzzing pending.

### Public API verified; native player integration candidate (2026-12-09)

User-reported Fedora results: all six targets passed: `test-maktabasauti-ym-lha`, `test-maktabasauti-ym-tags`, `test-lh5`, `test-lh5-portable`, `test-ym-lha-native`, `test-ym-lha-native-portable`. No reported ASan/UBSan/leak findings. Full public API tested on the NASM build; standalone portable LH5/framing tested separately. The complete portable public API build is still to be verified.

The player and standalone renderer now use a small allocating wrapper around the same native LHA reader, replacing the former libarchive implementation. Makefile removes direct libarchive flags and linkage from player, archive probe and render targets; only the optional independent reference test links it. No change to PSG synthesis. User-reported Fedora verification: `make test-ym-extended test-ym-sanitize test-ym-listening-modes` all ten test invocations PASS (including 8482 accepted / 10279 rejected mutations). `make build/probe_ym_archive build/render_decoder_ym window-pipewire` builds successfully without direct libarchive linkage in the command lines. Native probe of original ANCOOL1.YM reports LHA result 1, 64404 expanded bytes, YM2! signature. Audible GUI playback remains pending. User-reported end-to-end renderer comparison: original compressed ANCOOL1.YM (1611 bytes, expands to 64404) and independently unpacked ANCOOL1.ym both produce 44100 Hz mono WAV with 4057200 samples (92.00 s), identical SHA256 ea3654aa3492b65686130eb45eda1c24cbad78b39e6c2b12bfc69530ebfc4159. This proves compressed/raw renderer equivalence for this track, not independent PSG synthesis fidelity. The initial scope remains LHA level 0 / LH0 and LH5; no claim of compatibility with higher archive header levels. Broader raw YM compatibility and final acceptance remain open; the archive fuzzing gate has passed in the bounded scope below.

### Native LHA/LH5 fuzzing candidate (2026-12-09)

Added `make fuzz-ym-lha fuzz-ym-lha-portable FUZZ_SECONDS=30` (then 300 seconds per target for acceptance). Tests raw LH5, unmodified archive bytes and checksum-repaired archive mutations, deterministic output with different initial contents, output canaries, and equality of native and allocating wrapper results. Original fixed/dynamic Huffman, dictionary/match, LH0/LH5 and malformed seeds; optional `YM_LHA_SAMPLES` local directory imports eligible real archives without committing them. Fuzz limits: input 16 KiB, output 64 KiB, not the full production limits; NASM instructions are not sanitizer-instrumented. No new runtime dependency. User-reported Fedora long runs with local ST-Sound sample directory: NASM 13,196,363 executions (301 s, cov 164, ft 377, corpus 127, RSS 592 MB); portable C 3,956,363 executions (301 s, cov 186, ft 484, corpus 151, RSS 503 MB). Total 17,152,726 long-run executions, no reported crashes or sanitizer/leak findings. An earlier short-run log shows another 766,665 executions in 31 s but does not identify the target, so that count is excluded from the long-run total. Bounded LHA/LH5 fuzzing gate passed; retain both targets for regression. This is not a full-size fuzz campaign, nor proof of all LHA levels or assembly memory safety. Public API ownership is tested separately; this target does not exercise the whole public registry.

### Controlled independent PSG comparison (2026-12-09)

User-reported Fedora `make compare-ym-reference` completed all 14 synthetic YM3 fixtures against ST-Sound Ym2Wav. This target reports measurements, not a threshold-based acceptance test. Each Sauti render contains exactly 132300 samples (3 s at 44100 Hz); ST-Sound emits 134144 samples (extra output beyond the nominal length). Aligned full-overlap PCM correlations: tone_a 0.99339257, tone_abc 0.98605335, tone_step_1s 0.99402747, tone_step_2s 0.99350668, tone_step_down_1s 0.99407314, tone_step_down_2s 0.99459228; noise_a 0.32442976, tone_sweep 0.17118694; envelope_a/0e 0.79015339, envelope_09 0.78062353, envelope_0a 0.78901607, envelope_0c 0.72918344, envelope_restart 0.78852268. Envelope 10 ms RMS contour correlations range 0.95561961 to 0.98795095. Noise local best lags grow from +2 to +6 samples across 3 s, with local correlations 0.864289–0.939201. The sweep has variable local best lags, which are ambiguous for periodic signals. Gain, DAC, output filtering, phase and timing differences may contribute; this report alone does not establish a hardware-model fault or exact parity. The existing accepted basic playback scope is unchanged. Before modifying the production engine, isolate differences with existing A/B diagnostics, compare real songs and decide acceptance scope. No production PSG code changed by this test.

### Envelope A/B diagnostic (2026-12-09)

User-reported Fedora `compare-ym-envelope-ab` completed all four shapes with the experimental reference DAC, offline ST-Sound filter and candidate gain 0.5. Zero-lag correlation (old / pre-tick): 09 0.799494 / 0.797193; 0A 0.800711 / 0.800912; 0C 0.742784 / 0.743890; 0E 0.801878 / 0.802104. RMS error improved slightly in three of four shapes, with maximum absolute improvement 0.000089; contour correlations 0.969220–0.989168 for pre-tick. These changes do not justify promoting pre-tick into the production engine without hardware-model evidence. The following `compare-ym-gain-half` failed because the A/B target generates envelope WAVs only, not tone_abc. Makefile now explicitly runs `compare-ym-reference-dac` before the gain/filter/lag diagnostic targets; this correction is not yet locally verified. No change to production synthesis. Noise and varying-tone timing still need separate evaluation.

### Gain/filter diagnostic verified (2026-12-09)

User-reported Fedora `make compare-ym-gain-half` now completes successfully after the prerequisite fix. Three-channel tone: production aligned correlation 0.98605335, aligned RMS error 0.19389973; reference DAC aligned correlation 0.99315006, RMS 0.17545538; reference DAC plus offline ST-Sound-style filter and gain 0.5: zero-lag correlation 0.99887132, RMS 0.00830932, fitted additional gain 1.00034834. Envelope 0E with the same offline processing: zero-lag correlation 0.80187834, RMS 0.04050323, contour correlation 0.98459653, fitted PCM gain 1.00001042. This demonstrates that the tone discrepancy is substantially affected by the output model; the envelope sample discrepancy remains. No production gain, filter, DAC or envelope timing change adopted. Next isolate noise and sweep on the existing controlled WAVs with the offline diagnostic and local timing report; do not infer hardware correctness from a fitted emulator comparison alone.

### Noise and varying-period tone diagnostic (2026-12-09)

User-reported offline filter/gain 0.5 on the production controlled WAVs: noise_a aligned correlation 0.37863755, RMS 0.15882285; local correlations 0.919133–0.983634, local best lag +1 to +5 samples from 0 to 2.5 s. Tone_sweep aligned correlation 0.17593674, RMS 0.21104512; local correlations 0.650722–0.985832 and varying best lags. The noise lag trend suggests a small relative timing difference (~4 samples per 2.5 s, about 36 ppm), not a demonstrated cause. The production tone generator uses continuous 32-bit phase with period-dependent increment; noise uses a Q16 accumulator and clock/16. Periodic lag ambiguity and differences in clock quantization/output processing prevent a hardware-correctness conclusion. Keep production unchanged pending a specific demonstrated fault. Reference-test diagnostic now prints the first 16 expanded bytes for unsupported members, allowing classification of Union Tcb 2.ym and YMKNUCK.YM without changing the decoder. Diagnostic change requires recompilation.

### Classification of remaining ST-Sound sample archives (2026-12-09)

User-reported Fedora test_lh5_reference rebuilt with ASan/UBSan and completed both files byte-identically against libarchive: Union Tcb 2.ym (packed 47378, expanded 56666, CRC16 ef89) begins MIX1LeOnArD!; YMKNUCK.YM (packed 22506, expanded 664641, CRC16 8f74) begins YMT1LeOnArD!. The two rejected members are therefore not failures of LH5 or of the supported YM2/YM3/YM3b/YM5/YM6 PSG register-dump signatures. MIX1 uses sample-block playback/remixing, YMT1 is sample-tracker playback; YMT2 is a related tracker variant. See https://github.com/arnaud-carre/StSound and https://github.com/olivierh59500/ym-player (format classification only, no code imported). Propose treating MIX1 and YMT1/YMT2 as separate future decoder scopes, with a reusable native LHA/LH5 layer, subject to owner approval; do not mark them implemented or silently expand the current PSG scope. No production code change. Full portable public API test, broader archive-level scope decision, real-song fidelity/GUI listening and owner acceptance remain open.

## Conversion-grade YM fidelity work (2026-12-09)

Owner clarified that Sauti is intended to support format conversion, so successful playback alone is insufficient for final YM acceptance. Retain the experimental flag and investigate independently justified PSG model discrepancies, then validate real-song PCM, effects, seek/reset and portable equivalence. Do not equate exact ST-Sound samples with hardware accuracy. YM register snapshots cannot recover arbitrary intra-frame bus write timing.

### Noise model candidate (2026-12-09)

The former ST-Sound-style 17-bit recurrence used feedback stages 0 and 2, plus a separate inversion flag. A mathematical enumeration from state 1 returns to state 1 after 114681 ticks in that recurrence. Published hardware observations describe a right-shift 17-bit register with feedback parity of stages 0 and 3 and output from stage 0 (https://cpcwiki.eu/index.php/AY-3-8912, Noise Generator; corroborating model in https://github.com/hatari/hatari/blob/main/src/sound.c). Independent mathematical enumeration gives period 131071, 65536 high outputs, first 32 post-tick bits 0x00008002. The candidate branch now implements that recurrence in original NASM and portable C, removing the separate inversion bit. The existing seed, period-zero convention, Q16 clock, checkpoint layout, tone, DAC, envelope and effect code remain unchanged. The updated regression tests the full cycle, output prefix, balance, fractional phase, period zero and multiple ticks. These changes have NOT yet been built or executed on the user's machine. Run YM extended/sanitizer and portable equivalence tests; compare real renders and evaluate noise statistics rather than expecting identical sample sequence to ST-Sound. This is a hardware-informed candidate, not an independently measured physical chip capture. Q16 clock quantization at 2 MHz/44100 Hz is approximately -3.43 ppm for noise and -0.74 ppm for tone/envelope, so it does not by itself explain the observed ~36 ppm relative lag trend. Exact rational clock and varying-period counter behavior remain separate follow-up work. DAC table provenance (the production table is attributed to emu2149) and a measurement-based output model also need review under the project's own-code requirement.

User-reported Fedora at 7084f90: `test-ym-extended` (4 invocations) and `test-ym-sanitize` (3 invocations with leak detection) all PASS, including the complete noise recurrence cycle, existing PSG/effect/seek regressions, and 8482 accepted / 10279 rejected malformed mutations. `test-portable-equivalence` PASS: 660056 cases across portable kernels and NASM, zero differences. Noise candidate passes software regression; physical-chip equivalence and real-song fidelity are not yet established.

### Rational PSG clock candidate (2026-12-09)

The host scheduler now retains the remainder of the division of clock*65536 by 8*44100 and 16*44100, distributing integer Q16 increments across successive PCM samples. Total increment from time zero after N samples equals floor(N*clock*65536/denominator); no cumulative base-step truncation. Carries belong to the copied checkpoint state and are cleared on rewind without a checkpoint. Existing NASM and portable synthesis kernels, the 32-bit tone phase algorithm, DAC, envelope shape algorithm and MFP effects are unchanged. This corrects the mean PSG clock, not all phase/period quantization, envelope retrigger sub-tick precision or physical bus timing. Added an independent master-clock integer oracle to test_decoder_ym: 2,116,800 noise PCM signs over four 12-second YM6 streams, clocks 100000/1773400/2000000/16000000 Hz, fixed and changing periods including zero, variable reads, replay across 5 s checkpoints and EOF. It does not depend on ST-Sound or an external runtime. Pending compilation and execution on Fedora; run extended/sanitizer and portable API tests before accepting. No change to native LH5/LHA.

User-reported Fedora at d07fa49: all four extended and all three sanitized invocations PASS with leak detection, including 2,116,800 noise PCM signs matching the independent rational master-clock oracle at four clock rates and across variable periods/seek. This verifies the selected noise scheduling model, not physical analog output.

### Hardware tone-counter candidate (2026-12-09)

Independent recordings on an Atari STFM describe the tone generator as an elapsed integer counter, incrementing at master clock/8, clearing on expiration and changing output polarity; changing the programmed period does not scale the elapsed counter. Source for behavior (no code copied): https://clarets.org/steve/projects/2021_ym2149_sync_square.html (section YM Under the Bonnet); corroborating hardware measurement notes in https://github.com/hatari/hatari/blob/main/src/sound.c. A shorter period already below the counter expires on the next chip tick; zero behaves as one. The candidate uses an original NASM quotient/remainder implementation for three packed elapsed counters and output flags, with a portable C equivalent. Exact whole chip ticks are scheduled from a rational master-clock remainder saved in checkpoints. Production samples the tone gate before advancing the interval; the existing DAC/mixer runs with zero phase increment; legacy normalized-phase primitive remains for diagnostic/unit tests only. Noise, envelope, effects and output filtering are unchanged. Added 60,000 three-channel cases against a literal per-tick oracle, explicit period shrink boundaries, 2,116,800 decoded PCM signs across four clocks with changing periods, muted-channel state continuity and seek, and 60,000 NASM/C equivalence cases. Build prerequisite for portable YM object corrected. Candidate not yet compiled or run by owner. These tests validate the counter model and PCM sampling convention, not analog filtering, sub-frame register-write timing, alias suppression or hardware PCM. Run extended, sanitized, listening-mode and portable equivalence regressions before acceptance. Remaining conversion-grade work includes envelope timing, DAC provenance/measurements, output anti-aliasing and real tracks.

User-reported Fedora at 01a7441: all extended, sanitized and three listening-mode tests PASS, including 60,000 tone-counter oracle cases and 2,116,800 PCM signs at four clocks; portable kernel equivalence PASS 720,056 cases / zero differences. No sanitizer findings reported. This verifies the selected digital counter model and existing regression behavior, not the physical analog signal.

### Whole-tick envelope counter candidate (2026-12-09)

Yamaha's manual (https://atari-wiki.com/index.php?title=Yamaha_YM2149_Manual, sections 5–6) specifies a 32-level envelope, master/(256*EP) ramp rate and clock reset on R13 writes. Published real-STF measurements in the explanatory comments of https://github.com/hatari/hatari/blob/main/src/sound.c corroborate zero-period equivalence to one and envelope restart timing. The candidate uses the exact shared master/8 tick scheduler already used for tones. The envelope's elapsed count is now integer ticks, a shorter period expires on the next tick rather than replaying missed edges, and R13 or sync-buzzer reset clears the count and shape state. Original NASM and C implementations reuse the existing shape stepper only for actual edges. The legacy Q16 stepper remains for isolated diagnostics/tests. Production keeps its existing post-interval envelope sampling convention; the experimental pre-tick build retains its pre-interval convention. This is a discrete register-snapshot model, not a reconstruction of actual bus-write times. Removed redundant /8 Q16 scheduling fields; noise clock and all other synthesis/effect code unchanged. Added 65,536 counter cases against an independent closed-form interpretation of Yamaha's diagrams for all 16 shapes, explicit shrink/zero/reset checks, 2,116,800 decoded PCM level checks over four clock rates and repeated R13 writes with variable periods and checkpoint replay, and 65,536 additional NASM/C equivalence cases. PCM expected amplitudes are calibrated through the existing mixer deliberately, so these checks validate shape and timing, not DAC fidelity. Pending compilation and regression on Fedora. DAC provenance, analog mixing/filtering, alias suppression, effect fidelity and real-song conversion acceptance remain open. No external implementation copied or linked in this change.

User-reported Fedora at 52ff3a8: all extended, sanitized and three listening-mode tests PASS, including 65,536 envelope counter cases and 2,116,800 PCM level checks, with no reported sanitizer/leak findings. Portable kernels vs NASM PASS: 785,592 cases, zero differences. These results validate discrete envelope timing and shape against the selected model; the DAC used for the PCM checks was calibrated through the mixer and was not independently measured.

### Original nominal DAC candidate (2026-12-09)

Replaced the production 8-bit amplitude table attributed to emu2149 with a new table derived from the nominal YM logarithmic characteristic described at https://d4.princess.ne.jp/msx/psg/ (voltage/level analysis). For level L=1..31, D(L)=round(65535*2^((L-31)/4)); D(0)=0. Fixed volume zero is silent, 1..15 map to levels 2*v+1, the envelope uses levels 0..31. NASM and C use identical 16-bit integers and the correctly rounded float reciprocal of 3*65535. No external implementation required. The nominal curve halves every four levels, with <=0.5 table-unit rounding error. Added tests against an independent continuous mathematical expectation, monotonicity and half-amplitude spacing, retaining full-scale normalization. Compilation/regression pending. This change is an original mathematical approximation of one channel, not a measured DAC calibration or a circuit model of three tied outputs. The existing bipolar additive mixer, reference-DAC diagnostic and effects are otherwise unchanged. The reference-DAC experimental build still contains its separately attributed ST-Sound curve; it must not be presented as original production code. Next evaluate electrical mixing, DC behavior and anti-aliasing; don't adopt an arbitrary gain/filter merely to match ST-Sound. Real-chip measurement and export fidelity are not yet certified.

User-reported Fedora at 94dda96: all extended, sanitized and three listening-mode tests PASS, including original DAC curve tests; 785592 portable/NASM equivalence cases PASS with zero differences. No sanitizer or leak findings reported. This verifies the nominal mathematical curve and software regression, not measured analog fidelity.

### Resistive analog node candidate (2026-12-09)

The Atari ST joins its three PSG output pins into a common 1 kOhm load; circuit explanation and measurement context: https://github.com/hatari/hatari/blob/main/src/sound.c (comment describing the physical network; no implementation imported). The independent output impedance measurements summarized at https://github.com/jotego/jt49#resistor-load-modelling give approximately 900 ohms at full volume into a 1 kOhm load. Use this as a provisional calibration, not an exact measurement of every YM chip. Original model: single-channel nominal voltage ratio v=(10/19)*2^((L-31)/4) for L=1..31, zero for L=0; normalized conductance g=v/(1-v). Kirchhoff current law gives common-node voltage ratio (gA+gB+gC)/(1+gA+gB+gC). Normalize by the all-full node voltage. Conductances rounded to Q16, 64-bit integer division computes unsigned node level 0..65535. All-full output 65535; one/two full voices 44839/58755. Gate selection uses digital AND of tone/noise enables and levels; closed gate selects level zero, not negative amplitude. Original NASM and portable C implementations. Tests cover all 32768 DAC-level triplets against a double-precision circuit equation, permutation and monotonicity checks, 32768 exhaustive gate cases, and 92768 additional NASM/C equivalence cases. Pending Fedora execution. The raw node is unipolar; it is deliberately not yet wired into the production renderer. Analog coupling/DC removal, frequency response, integrated sampling/anti-aliasing, headroom and effects must be addressed before using it as export PCM. The model assumes identical channels, zero off conductance, nominal logarithmic single-channel voltage and fixed full-level impedance. It does not claim measured 3-D DAC calibration or exact Atari ST/STE analog board fidelity. No change to production sound or LH5 in this step.

User-reported Fedora at e026b72: all extended, sanitized and three listening-mode tests PASS, including 32768 analog node level combinations and 32768 gate combinations; 878360 portable/NASM equivalence cases PASS with zero differences. No sanitizer/leak findings reported. This verifies the provisional resistor model numerically; default audio path was unchanged.

### Isolated DC-coupled analog listening candidate (2026-12-09)

Added original SSE2 and portable C one-pole DC coupling: x=node/65535, y=x-baseline, baseline+=y/512. The baseline uses double precision, starts at zero, is stored in checkpoints and cleared on rewind without a checkpoint. Pole 511/512 gives an approximate 13.72 Hz coupling cutoff at 44100 Hz; chosen for evaluation, not derived from measured ST board response. Output y is combined with the existing signed PCM effects and multiplied by 0.5 for fixed headroom. New compile-time SAUTI_YM_LISTEN_ANALOG variant is isolated from default and other listening modes; no production sound change. Added 60000 bit-exact C/NASM DC filter comparisons, 529200 decoded PCM samples for positive/negative step response, decay, bounds and checkpoint replay, plus existing loop/read/seek listening tests under sanitizers. Build/test pending on Fedora. Run make test-ym-analog test-portable-equivalence build/render_decoder_ym build/render_decoder_ym_analog. The candidate still samples the PSG at PCM intervals, retains legacy effect timing and additive PCM effect routing, and is not an anti-aliasing or hardware-calibrated solution. Controlled A/B listening and spectral checks before promotion are required.
