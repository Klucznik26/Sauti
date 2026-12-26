# Atari8 research core


2026-12-22: VGM POKEY now skips unused `67 66 type length payload` data
blocks with bounded envelope validation. Payload bytes are never commands,
no bank is allocated, and DAC/data-bank consumers and other chips remain
unsupported. Earlier dated sections retain their historical scope.
See [the data block acceptance report](../../../../docs/ATARI8_VGM_DATA_BLOCKS.md).

Experimental independent POKEY model: four pure-tone channels, volume-only,
28/114 master-clock divisors, fast clocks on channels 1/3, and steady-state
16-bit linked periods on channels 2/4. Linked low timers continue to
clock their waveforms and IRQ/filter paths: the first period is based on
the low byte, later pulses are 256 ticks apart until the pair reloads.
The fast high timer fires three modeled cycles after the final low pulse;
slow linked pulses are approximated as simultaneous on the final tick.
Slow periods are N+1 selected ticks, fast periods
are N+4 (8-bit) or N+7 (16-bit) master cycles. Counter capacity includes
65536 slow ticks and 65542 fast cycles. STIMER, initialization and AUDCTL
mode transitions and exact timer pipeline/IRQ phase are simplified;
analog output and CPU emulation are not implemented.
IRQEN/IRQST now model latched timer 1/2/4 interrupts, active-low status,
selective acknowledgment by disabling sources, and a level IRQ signal.
Timer 3 does not generate an IRQ. Timer 1 also generates IRQs when
linked to timer 2. Other IRQ sources
(serial, keyboard and break) are not implemented and enabling them is
rejected. IRQ assertions occur at modeled timer events, not yet at exact
hardware propagation times. Tests cover masking, simultaneous pending
sources, repeated reads, re-enabling, fast and linked high timers.
High-pass XOR latches on channels 1/2 are clocked by timers 3/4.
The roughly 1.5-cycle hardware propagation is rounded to two cycles;
simultaneous events use the updated lower-channel waveform. Linked
timer 3 also clocks filter 1. STIMER sets raw output
flip-flops to one, and channels 1/2 have inverted unfiltered polarity.
Volume-only overrides the filter. Tests cover both filters, polarity,
volume override, and the simplified propagation delay.
All AUDC waveform selections now have a digital model. Three polynomial
generators run at master-clock speed with per-channel sample delays; the
9/17-bit modes share state when switched. SKCTL ($D20F) bits 0/1 control
the modeled initialization state: the noise chains settle, slow clocks
stop, and fast timers keep advancing. RANDOM ($D20A read) exposes eight
bits from the shared long generator. The initial slow-clock
pulses after release are approximated at 19/78 cycles, without the
hardware timer/IRQ pipeline. Reset starts in active playback mode (3).
SKCTL bits 3–7 are rejected; keyboard, serial and potentiometer hardware
are not implemented. Tests cover initialization, slow/fast timer
behavior, RANDOM settling, and the documented 9-bit scanline sequence.
The sound subsystem now contains one or two POKEYs with a common
master-cycle advance and independent register, filter and timer state.
In stereo, address bit A4 selects the primary ($D200) or secondary
($D210) chip in the $D2xx page; mono mirrors all 16 registers throughout
the page. The primary chip supplies left audio and CPU IRQ; the secondary
supplies right audio and its IRQ is not routed to the CPU in the standard
stereo modification. No analog mixing or nonstandard stereo wiring is implemented. Chip limitations above apply to both instances.
The internal interface is not registered as a decoder. Tests validate
the stated subset, not hardware equivalence.

Implementation policy: original code based on hardware and format
documentation; ASAP and Altirra are external behavioral references only.
Do not incorporate third-party player routines, tables or ROM images
without a separate provenance and license review. External test music
and tools remain outside the repository until redistribution rights are
confirmed. Intended distribution remains closed-source freeware.

Technical reference: Altirra Hardware Reference Manual, POKEY chapter
(https://virtualdub.org/altirra.html). Compare subsequent milestones against
independent synthetic traces and hardware/emulator tests.

Standalone test (from repository root):

    mkdir -p build
    cc -std=c99 -Wall -Wextra -Werror -pedantic -O2 \
      src/decoders/retro/atari8/atari8_pokey.c tests/test_atari8_pokey.c \
      -o build/test_atari8_pokey
    ./build/test_atari8_pokey

Stereo subsystem test:

    cc -std=c99 -Wall -Wextra -Werror -pedantic -O2 \
      src/decoders/retro/atari8/atari8_pokey.c \
      src/decoders/retro/atari8/atari8_core.c tests/test_atari8_core.c \
      -o build/test_atari8_core
    ./build/test_atari8_core

Streaming PCM: atari8_pcm_feed integrates each master-cycle digital
level over the exact rational sample boundary. The rate range is
8–192 kHz, with 16-bit mono or interleaved stereo frames. A diagnostic
unipolar output is available; the listening mode includes an independent
first-order DC blocker per channel. Feed the level before advancing the
master cycle. This is a boxcar integrator, not a full anti-aliasing
resampler or a measured analog POKEY model. Tests check frame counts,
fractional cycle boundaries, stereo isolation, DC settling and generated
tones. No external source or music data is used.

    cc -std=c99 -Wall -Wextra -Werror -pedantic -O2 \
      src/decoders/retro/atari8/atari8_pokey.c \
      src/decoders/retro/atari8/atari8_core.c \
      src/decoders/retro/atari8/atari8_pcm.c tests/test_atari8_pcm.c \
      -o build/test_atari8_pcm
    ./build/test_atari8_pcm

Build the original synthetic listening demo:

    cc -std=c99 -Wall -Wextra -Werror -pedantic -O2 \
      src/decoders/retro/atari8/atari8_pokey.c \
      src/decoders/retro/atari8/atari8_core.c \
      src/decoders/retro/atari8/atari8_pcm.c tests/demo_atari8_wav.c \
      -o build/demo_atari8_wav
    ./build/demo_atari8_wav build/atari8-demo.wav

No production build or decoder registry changes in this milestone.

SAP-R experimental reader: CRLF header ending in an empty line, 9 bytes
per mono interval or 18 bytes (left then right register group) per stereo
interval. Default FASTPLAY 312 PAL / 262 NTSC, each scanline 114 cycles.
The empty-line boundary is confirmed against the public saprtools
saprplay/test.sapr file (not included or copied). Stereo group order is
a working assumption pending an external stereo fixture. Source:
https://asap.sourceforge.net/sap-format.html .
TIME is informational; payload length determines EOF, no repeat or seek.
Only one song, no executable SAP types, no arbitrary tag extensions.
Unmodeled POKEY modes are reported as unsupported, not silently rendered.
The converter is a diagnostic tool, not a registered production decoder.
No external decoder or player code is included.

NMOS 6502 milestone 1: independent CPU state, callback bus, data transfer
instructions (all official LDA/LDX/LDY/STA/STX/STY modes), transfers,
index increment/decrement, flags, conditional branches, JMP/JSR/RTS,
PHA/PHP/PLA/PLP and NOP. Each bus access counts a cycle, including
documented dummy reads for the implemented subset. Unsupported opcodes
stop explicitly. Deterministic entry is not a hardware RESET. Arithmetic and logic (ADC/SBC, ORA/AND/EOR, CMP/CPX/CPY, BIT) now include
all official addressing modes. NMOS BCD adjustment and flag behavior are
implemented; binary ADC/SBC tests exhaust 262144 input combinations and
valid BCD tests exhaust 40000 combinations, with selected NMOS flag and
invalid-digit cases. Full invalid-BCD external validation is pending.
All 151 official opcodes are now implemented, including ASL/LSR/ROL/ROR,
INC/DEC, BRK and RTI. NMOS memory RMW emits old and new bus writes.
See the later CPU updates below for IRQ polling, NMI vector selection,
undocumented opcodes and Atari bus integration. Full pin-level NMI timing
and hardware RESET remain pending.
No copied CPU code.
Reference: https://www.dusted.dk/pages/c64/C64-programming/files/6502%20Instruction%20Set.html
Tests use original synthetic instructions and bus traces. An external
functional runner accepts the unmodified 64 KiB Klaus Dormann NMOS
6502_functional_test.bin from the separate test checkout (entry $0400,
success trap $3469 for the distributed binary). External test data is
not bundled. See https://github.com/Klaus2m5/6502_65C02_functional_tests .

External validation reported by the local tester for commit 5656498:
PASS: Klaus Dormann 6502 functional test, 30646177 instructions, 96241367 cycles.
This confirms functional coverage, not exact interrupt timing.

Undocumented NMOS milestone: 84 additional opcode encodings (235/256
implemented), including SLO/RLA/SRE/RRA/DCP/ISC (42), LAX/SAX (10),
alternate NOPs (27), ANC/ALR/AXS and alternate SBC (5). All addressing
forms are covered by synthetic tests, including RMW bus writes and
indexed dummy reads. Decimal compound operations reuse ADC/SBC.
Remaining: 12 JAM encodings (currently explicit unsupported stop), ARR,
unstable immediate/load/store variants, LAS; no claim of hardware lockup
or unstable silicon behavior. Reference: https://cc65.github.io/doc/cpus.html

Opcode map completed: 256/256 encodings are explicitly handled (244
executing instructions and 12 JAM encodings). JAM stops the player after
the opcode fetch; reinitialization clears it. This is not an electrical
lockup simulation. ARR covers binary and decimal adjustment. LAS and
masked stores (AHX/SHX/SHY/TAS) have a deterministic page-carry model;
XAA/LXA use a fixed 0xEE magic constant. These unstable instructions
vary by silicon and bus conditions; this model is not hardware-verified.
External functional test validated the earlier official instruction set,
not these undocumented instructions. Hardware RESET and exact IRQ/NMI
polling remain pending. Reference: https://cc65.github.io/doc/cpus.html

Machine milestone: CPU callbacks clock POKEY and PCM once per bus cycle,
including dummy reads/writes. RAM is flat 64 KiB except $D000-$D7FF I/O;
only implemented POKEY registers are accessible. Reads/writes happen at
the end of the modeled cycle. Primary POKEY IRQ feeds CPU. PCM is emitted
via synchronous optional callback; host idle advances sound without CPU
execution. Host calls use a synthetic $FFFF return sentinel and a cycle
budget checked per instruction. I/O faults, CPU JAM and budget exhaustion
are sticky. The final instruction may overshoot by up to seven cycles.
No OS ROM, ANTIC, GTIA, PIA, DMA, WSYNC, full interrupt timing or SAP-B
parser yet. Unknown I/O is rejected rather than silently emulated. This
is a restricted music runtime, not a complete Atari computer emulator.
Do not copy or move an initialized machine; its CPU bus points to itself.
Tests: original synthetic CPU programs write mono/stereo POKEY registers,
check sample count, cycle ordering, repeated calls and bounded failure.

SAP-B milestone: strict CRLF header, FF FF Atari executable segments with
inclusive little-endian ranges, optional segment separators, subsong
selection, PAL/NTSC, stereo and FASTPLAY. INIT receives the subsong in A;
PLAYER is called at the start of each interval and remaining cycles are
spent with CPU parked. INIT output is discarded, with hardware state
retained. INIT budget is two modeled seconds; PLAYER budget is one
interval. TIME is metadata only; no seek or automatic EOF. Loaded code
is limited to the restricted machine, with no ANTIC refresh stalls,
WSYNC/VCOUNT or other non-POKEY I/O. IRQs are sampled only while CPU runs.
Parser requires INIT and PLAYER addresses in loaded RAM segments.
The interval callback is experimental, not yet registered in Sauti.
Tests use original synthetic 6502 programs only. Format reference:
https://asap.sourceforge.net/sap-format.html

SAP-B listening diagnostic: tests/render_atari8_sapb.c writes standard
16-bit little-endian PCM WAV directly at 48 kHz, mono or stereo. It takes
an external SAP file, output path, duration (1..300 seconds, default 15)
and optional zero-based song (-1 uses DEFSONG). The final interval is
executed completely but output is capped at the requested sample count.
Errors report the stage, CPU PC, machine status and unsupported I/O
address; incomplete output is removed. Use a distinct output path.
External music remains outside the repository, e.g. ASMA:
https://asma.atari.org/ . No external decoder is linked.

ASMA compatibility milestone: the local listening diagnostic successfully
rendered Bhogoosh.sap (720000 PCM frames, 748 calls). Sixteen earlier
files failed at ALLPOT ($D208 read), possibly due to indexed-store dummy
reads; their original CPU traces have not been inspected. The POKEY read
map now includes headless POT0-7, ALLPOT, keyboard/serial idle and unused
register reads. POTGO starts a shared disconnected-input counter, which
saturates at 228 on scanline ticks (or master cycles in fast scan mode).
This is not a full analog paddle, serial or keyboard model. SKREST and
unused write $D20C are accepted; unsupported serial modes/writes and
non-timer IRQ enables still fault. The model uses the documented active
high busy bits of ALLPOT; no audio-register readback. Tests include
indexed STA dummy reads, mono/stereo register mapping and scan timing.
Reference: https://atariwiki.org/wiki/Wiki.jsp?page=AUDCTL and
https://doczz.net/doc/1531988/altirra-hardware-reference-manual .

ASMA follow-up: Atari_Style.sap rendered 720000 stereo PCM frames after
the ALLPOT change (local user report). Corrected a stale test assertion
that still expected POT0 reads to leave the result untouched; the invalid
register 16 now tests this contract. The external archive scanner
tests the first 100 sorted SAP-B files by default, one second of the
default subsong each, with a bounded subprocess timeout and CSV report.
It distinguishes valid nonzero WAV, silence, and error categories.
This measures short-render compatibility only, not music fidelity.
No external files are included.

ASMA baseline (commit 5cd9cfd, local report): 3824 SAP-B files tested
for three seconds, default subsong; 3546 nonzero WAV, 8 silence, 270
failures. Leading failure: 189 reads of $D01F. The machine now has a
headless GTIA read map (released triggers, no collisions, PAL/NTSC,
CONSOL output latch default $08); video writes are ignored except
CONSOL. Console speaker audio is not mixed. ANTIC VCOUNT reflects
master cycles / 114 and frame length; WSYNC stalls until the next
scanline boundary (approximation, not actual horizontal release phase).
POKEY and PCM advance during stalls; CPU cycles exclude stalled time.
NMIEN writes disabling both NMI sources are accepted, but enabling
either faults. No video DMA, DLI/VBI or full NMI emulation. Other
unsupported I/O remains a fault. Reference for register values:
https://www.oxyron.de/html/registers_gtia.html and
https://mads.atari8.info/library/doc/atari.html .
The scanner --retry option selects previous failures and silent WAVs
from a separate CSV; this is not a full regression scan.

ASMA retry after GTIA/ANTIC change: 209/278 nonzero, 9 silent,
60 failed. Combined with the previous 3546 nonzero files, the
estimated totals are 3755 nonzero and 3764 rendered of 3824, assuming
no regressions in the files not retested. This is not a full rerun.
The machine now models absent PBI/ECI and cartridge hardware at
$D100-$D1FF and $D500-$D7FF as XL-style pulled-up reads and ignored
writes. SEROUT stores a byte without transmitting; no SIO device,
serial timing, two-tone mode, or serial IRQ is emulated. Unsupported
write diagnostics include the attempted byte, so NMIEN/SKCTL failures
can be investigated without guessing. Active NMI sources still fault.
Reference: Altirra Hardware Reference Manual, bus pullups, PBI and
POKEY serial output. No emulator source imported.

ASMA retry2: 19 nonzero, 9 silent, 41 failures out of 69. Reported
SKCTL failure values: $8B (12 files), $20 (1 file); NMIEN values
$40/$60/$C0/$80 (26 files). SKCTL force-break two-tone with serial
clock disabled now reloads timer 1 on timer 2 underflow without
generating a spurious audio pulse or IRQ. Force-break alone is also
accepted with no audio impact. This is a steady-state approximation
of resynchronization, not the hardware propagation pipeline. Other
two-tone and serial clock modes, including $20, are still unsupported.
Tests cover suppression of timer 1 pulses and IRQs, timer 2 output and
exit from two-tone. Reference: Altirra Hardware Reference Manual,
section Two-tone mode, https://doczz.net/doc/1531988/altirra-hardware-reference-manual .
NMIEN remains a separate task.

ASMA retry3 (local report for 39fec39): 12 nonzero, 9 silent, 29
failures of 50; all seven regression tests passed. SAP host scheduling
is now explicitly selected for type B. Per the published SAP execution
model, PLAYER/FASTPLAY drives playback rather than ANTIC interrupts.
NMIEN writes latch the source bits in this profile but do not dispatch
ANTIC NMI. NMIST reports approximate VBI status from scanline 248
independent of enable; NMIRES clears it. DLI, precise VBI timing and
real ANTIC NMI delivery are not implemented. The default restricted
machine still faults on enabled ANTIC NMI sources. This policy is
not intended for a general Atari emulator. Reference:
https://asap.sourceforge.net/sap-format.html (Execution Model).
Stereo regression now also asserts that the generated left and right
sample streams differ for the synthetic dual-POKEY fixture.

ASMA retry4 (ddc6c16): 19 nonzero, 9 silent, 10 failed of 38;
seven regression tests passed. Eight budget failures (six at PC=0000),
one parser unsupported and one SKCTL $20. Do not increase the budget
or suppress IRQ without diagnosis. Machine records the last 16
instruction-boundary snapshots and first transition to PC=0000 during
a host call; renderer prints these on budget failures. Snapshot opcode
is backing RAM, not an extra bus read; IRQ/NMI flags are sampled before
CPU stepping. A new external comparison script checks pending entries
against an installed ASAP executable, prints unsupported header and
first nonzero sample at up to 60 seconds. This is onset/compatibility
diagnostics, not waveform fidelity; no external player code imported.

Pending comparison after ff3a519: all nine previously silent entries
match ASAP silence/onset over 15 seconds (maximum onset difference
13 ms, not a waveform comparison). Ten files still fail. Six enter
PC=0000 through absolute JMP with IRQ/NMI inactive; this is not evidence
of an interrupt fault. Two other PLAYER routines exhaust the interval.
Impossible_but_Real has a standard stereo TYPE B header (no COVOX);
parser rejected its segment overlap with I/O. SAP image loading now
copies backing RAM without bus writes, including segments crossing I/O,
while CPU accesses keep the existing map and MMIO entry points are
rejected. SKCTL $20 is accepted only as a headless initialization
case, not general serial support. Trace now includes operand bytes,
A/X/Y and the instruction history immediately before the first jump
to zero. No change to PLAYER timing yet. References: SAP format
specification https://asap.sourceforge.net/sap-format.html and Altirra
Hardware Reference Manual, SKCTL register layout.

Pending comparison after 094a1f8: Impossible_but_Real now renders
stereo with 21 ms onset (ASAP 23 ms); Zador_II advances from SKCTL $20
to $96. All seven tests passed. SKCTL async receive, serial mode 001,
now holds timers 3/4 reset while disconnected input waits for a start
bit; channels 1/2 and volume-only output remain available. No serial
data transfer. Reference: Altirra Hardware Reference Manual section
Asynchronous receive mode. SAP-B overlong PLAYER calls now finish
without reentry, skip deadlines on the existing FASTPLAY grid, and
report skipped deadlines. A bounded watchdog (up to eight intervals,
normally capped at two emulated seconds, at least one interval) still
rejects nonreturning calls. This is a compatibility policy for music
not conforming to the ideal timing contract, not verified equivalence
to ASAP scheduling. Six absolute JMP $0000 failures remain under
investigation; no special treatment of those jumps is introduced.

Pending comparison after f04fd9d: 7 regression tests passed.
Zador_II and Decision_in_the_Desert now render 15 s (onsets 1 vs 20 ms
and 201 vs 202 ms respectively). Seven files still fail, including
six JMP $0000 cases. SAP execution specification requires nine
refresh cycles per scanline even with display DMA off. SAP-profile
CPU bus accesses now stall at phases 25,29,...,57 (documented ANTIC
refresh slots); audio/master time continues, CPU cycles exclude
stalls. Both reads and writes stall in this approximation; real
write-cycle deferral is not modeled. No refresh is added during
CPU-idle or WSYNC time. General restricted machine is unchanged.
Regression: 106 CPU cycles span 115 master cycles on an aligned line.
The external comparison script now prints renderer deadline counts
and, on budget failure, original segment ranges, entry-point bytes
and possible absolute stores to a failing JMP operand. These pattern
matches are not proof of execution. No guest image is altered or
copied into the repository. Sources:
https://asap.sourceforge.net/sap-format.html (Timing) and Altirra
Hardware Reference Manual (Memory refresh DMA). The effect on
real songs and the seven remaining failures needs validation.

Pending comparison after a8eac54: all seven regression tests passed;
Zador_II onset now matches ASAP at 20 ms. Seven files still fail.
Local inspection of two user-supplied SAP images identifies an original
VBI chaining idiom: a routine saves VVBLKI ($0224/$0225) into an
absolute JMP operand, but INIT does not install that VBI. The direct
PLAYER call later jumps through its zero operand after restoring the
scratch area. SAP-B formally requires RTS; this is a narrow legacy
host ABI adaptation, not a 6502 behavior. After INIT the decoder
recognizes the two absolute load/store pairs and zero JMP operand,
without patching the file or guest memory. A jump to zero from a
recognized site can terminate a call only with the synthetic stack
frame intact, zero old vector and zero RAM[0], and no interrupt
dispatch. Such returns are counted separately. Arbitrary JMP $0000
and general machine operation remain strict. Synthetic positive and
negative regressions are included. The two supplied tracks and
independent instruction-level probe are not stored in the repository.
Chromatics also loops in its first PLAYER call; its cause remains
open. No claim of waveform fidelity or complete archive validation.
Reference: https://asap.sourceforge.net/sap-format.html (TYPE B).

Pending comparison after 7009ca1: all seven synthetic tests passed,
but all six real VBI chain failures remained. Independent execution
probe of Tinory_Quest_Morning confirmed that after INIT, VVBLKI is
the current PLAYER address ($9569), while the saved previous JMP
operand is $0000. The previous guard incorrectly conflated these
two values. Permit current VVBLKI to equal the current host call
entry (or zero); retain all existing recognized-site, stack, zero
operand, RAM[0] and interrupt guards. Added synthetic regression
for the installed-current-vector case and retained unrelated-vector
negative regression. No claim of successful real-file render until
retested. Chromatics remains a separate investigation.

Pending comparison after fb2fbc7: seven regression tests passed.
All six legacy VBI-chain cases now produce 15 s, each with 748
calls/legacy returns, zero skipped deadlines and onset within 1 ms
of ASAP. Only Chromatics remains unresolved in the pending list;
3823/3824 is an incremental estimate, not a fresh full scan.
Independent instruction-level probe of the supplied Chromatics file
observed a non-returning command loop during the first PLAYER call:
the guest's command interpreter repeatedly jumps to the same music
offset ($06F8) without POKEY writes. The unmodified input contains
that loop. More CPU budget is not a fix. Reference ASAP emits
nonzero PCM, but its sustained signal and exact execution path are
not yet established. No guest-specific or CPU changes introduced
here. Comparison utility adds optional path filter, input SHA256
and per-second PCM peak/RMS/nonzero counts to aid external
reference diagnosis. Reference remains a separate executable.

### Full SAP-B archive validation (fb2fbc7)

All seven regression suites passed. User-run complete repeat scan of
3824 ASMA SAP-B files, 3 seconds at 48000 Hz, default subsong:
3814 nonzero WAVs, 9 silent WAVs, 1 runtime budget failure (Chromatics).
3823/3824 (99.97%) conversion success, no additional failures. Report:
build/sapb-final-scan.csv (local, not committed). The nine initial
silences were previously checked against ASAP at 15 seconds.
This is not waveform fidelity or all-subsong validation.
Decision_in_the_Desert rendered 15 seconds with 114 skipped deadlines;
tempo fidelity remains unverified. Next diagnostic: obtain reference
CPU trace using the external asapscan tool and compare the first
PLAYER call, including the branch-table target at music offset $06F8.
No CPU or player changes, guest data, or reference source included.

### Chromatics: external reference trace evidence

The user supplied the first 300000 instruction trace lines from their
separately built ASAP asapscan -c on Chromatics.sap. Analysis finds 45
entries at PLAYER $9969, 45 synthetic JSRs from $D200 and 186950 BRK
instructions at $0000. The first call starts at trace line 63392;
ASAP schedules the next call at line 73221 before the previous call
returns (SP $EB before the synthetic JSR, $E9 at PLAYER; initial PLAYER
SP $FD). At line 73381 the guest executes JMP $0000 from $97C5,
followed by BRK at line 73382. Repeated calls occur despite this
broken control flow. The guest violates the TYPE B requirement that
PLAYER return via RTS (https://asap.sourceforge.net/sap-format.html).
Sauti's bounded non-reentrant scheduler detects the failure rather
than reproducing abandoned call frames and repeated BRK dispatch.
Reference PCM onset alone does not establish valid playback; check
per-second energy via the existing external comparison utility.
Keep the budget failure visible; do not count the file as rendered or
silently patch its data. No trace, guest bytes or reference code added.
Archive result remains 3823/3824. This evidence does not establish that
all SAP-B files are correct or that every other track matches hardware.

### Experimental frame-restart scheduling

A 30-second external ASAP render of Chromatics (SHA256
 db675978c3a0837bc26eb9bd1c6ae95b412ba88153190690a9d5f83542b51ccc)
has sustained nonzero PCM in every second (RMS 1002.60 to 2766.53).
It is not merely an initial transient; musical fidelity remains unverified.
Introduce an explicit alternate scheduler, never enabled by default.
The host schedules a six-cycle synthetic call on each FASTPLAY deadline,
retaining guest registers, RAM, and stack even after an unfinished call.
BRK runs normally. Normal returns park the CPU. Abandoned calls are
counted; I/O faults and JAM still fail. Initial SP, flags and phase are
adjusted only in this mode based on the observed external trace. The
call timing and INIT return address are approximations. Each call is
bounded by the next deadline plus instruction overshoot, and no source
or guest-specific bytes are imported. Synthetic tests cover repeated
abandonment, normal return and JAM. The regular 3823/3824 policy is
unchanged. Use --frame-restart on the diagnostic renderer or comparison
script; verify the real input before considering automatic selection.

### Frame-restart real-file validation (5788a52)

All seven user-run C regression suites PASS. Chromatics renders
30 seconds / 1440000 mono PCM frames at 48000 Hz with the opt-in
scheduler. Onset 84 ms in both Sauti and ASAP. Sauti executes 1496
PLAYER calls, all abandoned at their deadline, zero skipped deadlines.
All thirty one-second blocks contain nonzero output. Sauti RMS ranges
589.68–1479.49 vs ASAP 1002.60–2766.53, with broadly similar changes
in energy over time. Output level and waveform/tempo fidelity are not
established; no gain correction is applied on the basis of one track.
Combined observed file coverage: 3823 standard + 1 explicit legacy
mode = 3824/3824, across separate runs and default subsongs. No claim
of complete SAP-B conformance or all-subsong/audio fidelity.

The optional scanner flag --retry-frame-restart retries only a PLAYER
budget failure in a new process with the alternate scheduler. CSV
retains the original failure, both diagnostics and a separate mode
column; recovered nonzero output is counted separately. Silent retry
is not classified as recovery. Standard scan remains unchanged in
playback policy. This is a diagnostic policy, not automatic production
fallback. Repeat the full scan with the flag to obtain one combined
report. The legacy mode deliberately permits abandoning guest call
frames; it must remain explicit until further validation.

### SAP-B milestone and SAP-C initial implementation

Complete user-run combined scan at df2ea28: 3824/3824 ASMA SAP-B
files rendered (3814 nonzero standard, 9 silent standard, 1 nonzero
frame-restart). Three seconds, default subsong. No conversion errors.
Not an audio-accuracy, full-duration or all-subsong certification.
Chromatics requires the explicit alternate policy; no production fallback
or gain change is introduced. Before Sauti 1.0, a detailed licensing and
provenance audit remains a release gate, including tables and dependencies.

SAP-C (CMC calling convention) now shares the B parser, segment loader,
CPU, POKEY and normal scheduler. Header MUSIC replaces INIT. Initialization
uses PLAYER+3 twice: first A=$70, X/Y music address, then A=0 and X selected
subsong. Recurring calls enter PLAYER+6. Entry arithmetic is bounded before
narrowing; missing segments and incompatible header tags are rejected.
Frame-restart remains B-only. Existing internal sapb names retained for
compatibility, renderer prints the actual type. Synthetic tests cover ABI,
subsong selection, tick and malformed input. Scanner --type C selects
real C files without changing B default. No external player code or music
included. Real C corpus and regression runs pending.
Reference: https://asap.sourceforge.net/sap-format.html (TYPE C ABI).


### Session checkpoint — 2026-11-27 (resume here)

Branch: feature/atari8. Last tested code: 5c8c277.
All seven regression executables PASS, including SAP-B/C.

| Variant | Tested ASMA files | Nonzero | Silent | Failed |
| --- | ---: | ---: | ---: | ---: |
| SAP-B | 3824 | 3815 (1 frame-restart) | 9 | 0 |
| SAP-C | 1755 | 1741 | 13 | 1 |

Both scans used three seconds, 48 kHz, default subsong. SAP-B
result is 3824/3824 (100%) with the explicit alternate scheduler
for Chromatics; SAP-C is 1754/1755 (99.94%). This is render coverage,
not full-duration, all-subsong, or waveform-fidelity validation.
SAP-C silences have not yet been compared with ASAP. The one failure
is INIT/parse 2 (unsupported); exact file/header not yet inspected.
Local reports: build/sapb-complete-scan.csv and build/sapc-full-scan.csv.
SAP-R has passed synthetic tests and a real mono listening test earlier.
SAP-D and SAP-S remain to implement.

Next session: identify the unsupported SAP-C file and compare all
14 unresolved entries against the external ASAP executable at 15 s.
Use the existing diagnostic script from the repository root:

```sh
python3 tests/compare_atari8_sapb_pending.py \
    "$HOME/Sauti-tools/atari8/asma" \
    build/sapc-full-scan.csv \
    --asap "$HOME/Sauti-tools/atari8/asap/asapconv" \
    --seconds 15
```

The current renderer already supports SAP-C. After resolving or
documenting remaining cases, rerun C and B regressions before moving
to SAP-D/S. Do not classify a nonzero waveform alone as correct music.
Future work: compare audio levels, timing and timbre, mono/dual POKEY,
full durations and all subsongs, then remaining native Atari formats.
Listening test of Chromatics confirmed Sauti is quieter than ASAP;
do not apply global gain based on a single file. Production integration
and automatic fallback policy are still pending.

Keep ASAP, ASMA and all external diagnostic/reference material outside
the distribution and repository. Mandatory detailed licensing and
provenance audit immediately before Sauti 1.0 release; resolve all
license concerns before publishing. No decoder changes in this checkpoint.

### SAP-B/C final rendering validation — 2026-11-27

- SAP-B: 3824/3824 rendered (100%).
- SAP-C: 1755/1755 rendered (100%).
- Total: 5579/5579 rendered.
- SAP-B: 9 initial silences, 1 frame-restart recovery.
- SAP-C: 13 initial silences verified against ASAP.
- Fixed empty header lines in Hcl5.sap.
- All seven regression executables PASS.
- Zero rendering failures.

Scope: 3-second scans, 48 kHz, default subsong.
Full-duration, all-subsong and sound-fidelity
validation remain pending.

Next milestone: SAP-D implementation.

### SAP-B/C final rendering validation — 2026-11-27

- SAP-B: 3824/3824 rendered (100%).
- SAP-C: 1755/1755 rendered (100%).
- Total: 5579/5579 rendered.
- SAP-B: 9 initial silences, 1 frame-restart recovery.
- SAP-C: 13 initial silences verified against ASAP.
- Fixed empty header lines in Hcl5.sap.
- All seven regression executables PASS.
- Zero rendering failures.

Scope: 3-second scans, 48 kHz, default subsong.
Full-duration, all-subsong and sound-fidelity
validation remain pending.

Next milestone: SAP-D implementation.

### SAP-D D1 — continuous INIT (experimental)

Initial support for TYPE D without a PLAYER tag. INIT starts at the
header address with A set to the selected subsong and I clear. PCM
starts immediately; CPU state persists across absolute FASTPLAY chunks.
The existing SAP timing profile retains DRAM refresh, WSYNC, VCOUNT,
POKEY IRQ and disabled ANTIC NMI delivery. No periodic PLAYER calls
are implemented yet; D files with PLAYER explicitly return unsupported.
GTIA CONSOL audio and COVOX remain unimplemented. No external player
code is included. Specification: https://asap.sourceforge.net/sap-format.html

Synthetic regression and 94 no-PLAYER ASMA files await local validation.
Build the existing renderer and tests, then run:

    python3 tests/scan_atari8_sapb.py "$HOME/Sauti-tools/atari8/asma" \\
        --type D --without-player --seconds 3 --limit 0 \\
        --report build/sapd-d1-scan.csv

Do not interpret successful WAV generation as accurate sound.

### SAP-D D1 hardware follow-up

Baseline: 94 no-PLAYER files, 4 nonzero, 86 silent, 3 DMACTL write
faults and 1 PACTL write fault. The continuous profile now mixes the
CONSOL bit-3 speaker with provisional gain (8 of 60 POKEY level units,
clamped). Gain and waveform agreement are not yet validated. DMACTL
writes are accepted only with display/player/missile DMA disabled;
PACTL control is modeled without enabled external interrupts. No
full ANTIC or PIA emulation is claimed. B/C/R paths are unchanged.
Renderer records POKEY audio writes, CONSOL writes/edges, CPU PC,
IRQEN and SKCTL for diagnostics. Synthetic speaker test added.
All changes await local compilation and corpus validation.

### SAP-D D1 PORTB follow-up

After CONSOL support: 92/94 no-PLAYER files rendered nonzero in a
3-second scan, with no silent results and two PORTB faults (one read,
one write). The SAP-D-only PIA model now supports PORTB/PBCTL data
and direction registers with pulled-up inputs, initially FE/3C/FF
(PORTB/PBCTL/DDRB). Memory remains flat 64 KiB as specified by SAP;
OS ROM, external banks, and PIA interrupts are not emulated. This is
an explicitly limited compatibility model, not full XL/XE banking.
Synthetic register readback and flat memory regression added.
Retest both failed files and all regressions before claiming coverage.

### SAP-D periodic PLAYER (experimental)

Confirmed on Fedora at 2c74df9: all 94 no-PLAYER files render nonzero
(3 seconds, 48 kHz, default subsong); SAP-B/C/D1 regression PASS.
Sound fidelity remains unverified.

TYPE D now accepts optional PLAYER, validates its loaded entry and
runs it at absolute FASTPLAY boundaries starting at time zero before
INIT. Save and restore CPU A/X/Y/P/SP/PC across the bounded host call;
retain guest RAM, IRQ state, master cycles and audio evolution. A call
must return via RTS; overlong calls skip elapsed deadlines, and an
unreturned call faults within the existing watchdog budget. Host call
setup is not cycle-exact interrupt-entry emulation. No new ROM, video,
COVOX or source code from other players is included.
Synthetic tests cover registers, timing, malformed data and watchdog.
The full 751-file SAP-D corpus (657 with PLAYER) awaits local testing.

### SAP-D full corpus: headless hardware follow-up

At a1efc06, Fedora SAP-B/C/D regression passed. Full SAP-D scan:
751 files, 674 nonzero, 4 silent, 73 execution failures (3 s, 48 kHz,
default subsong). Most faults were ANTIC video setup and PIA PORTA.
This revision adds PORTA/DDRA and ANTIC video configuration latches
for D only. Active graphics DMA requests are counted, not executed:
the SAP timing profile keeps graphics DMA disabled. This does not
emulate graphics, full PIA interrupts, or prove original hardware
sound fidelity. Existing POKEY IRQEN/SKCTL restrictions remain; do
not mask unsupported audio modes. Test and rescan locally, then
inspect remaining PLAYER budget faults, POKEY writes and silences.

### SAP-D pending diagnostics: timer-only profile

At 6d43ca3 the SAP-B/C/D test passed, but the 21-file retry still
contained 17 runtime failures and four silent files. Five D406 faults
advanced to D40C. Implement disconnected light-pen reads as FF (an
idle approximation). D-only IRQEN accepts all masks but models only
bits 0..2; non-timer requests are counted explicitly. SKCTL 23 uses
normal modeled audio clocks without serial transfers, retaining its
raw setting and counting the request. No complete SIO, keyboard or
serial-complete IRQ semantics are claimed. Strict/B/C unchanged.
Basis: SAP execution model, https://asap.sourceforge.net/sap-format.html
Remaining watchdogs and silent outputs require comparison with ASAP;
no watchdog suppression or forced PCM is introduced here.
Local regression and retry results pending.

### SAP-D pending PLAYER compatibility experiment

Fedora at cd17365: regression PASS; all 11 remaining I/O failures
resolved in the 21-file retry. Four initially silent tracks produce
PCM by 7.505 seconds; their onset differs from external ASAP by
6–12 ms in the 15-second comparison. Combined scan/retry coverage:
745/751 files rendered, six PLAYER watchdog failures remain.
Five traces show non-returning guest execution (including sample loops
and stack resets); one shows an unacknowledged timer IRQ loop.

Experimental --frame-restart now also accepts D with PLAYER. Inject a
new call on the absolute FASTPLAY grid; restore saved registers on a
matching RTS, otherwise retain live guest registers and stack at the
next deadline. This is a separate explicit diagnostic policy, not a
claim of hardware equivalence or a default fallback. An unfinished
frame may leak stack entries; count abandoned calls and compare sound
with the reference, including full duration, before considering any
production use. JAM and unsupported I/O still fail. Default D watchdog
and B/C paths unchanged. New synthetic regression awaits local test.

### SAP-D periodic IRQ entry correction

Fedora at ab6ccec: regression PASS. Experimental frame injection
rendered 15 seconds of all six formerly failing files. Lemmings and
four Vaxeen files had nonzero PCM throughout all 15 one-second bins;
75–117 abandoned calls each. Das Omen Intro had 740 abandoned calls
and silence after the first second while ASAP remained active.
Consequently rendering coverage is not equivalent to playback accuracy.
RMS levels generally lower than ASAP; no gain adjustment made.

Hypothesis from the pending IRQ trace: periodic service must be able
to execute while INIT has a pending timer IRQ. Set I at entry in both
D schedulers, restore interrupted flags on normal return, leave timer
pending state untouched. Guest CLI can still enable IRQ. This models
one aspect of an interrupt-like service, not cycle-exact NMI entry.
The SAP specification does not explicitly prescribe PLAYER entry I.
Synthetic pending-IRQ regression added. Retest Das Omen in standard
mode first, then experiment with frame injection only if required;
rescan the entire D corpus and retest the five compatibility files.
No production fallback or fidelity claim yet.

### SAP-D IRQ correction confirmed; five compatibility candidates

Fedora at 9411b0b: regression PASS. Das Omen Intro now renders 15 s
in standard mode, 748 completed calls, no skipped deadlines, onset
22 ms versus ASAP 20 ms, active signal in all fifteen one-second
bins. Ten-file pending retry: five standard nonzero (including four
known delayed-onset files) and five PLAYER budget failures. Combined
historical coverage 746 standard / 751, pending full post-change scan.

The scanner now accepts --retry-frame-restart for D as well as B,
only on a standard PLAYER budget failure and only by explicit opt-in.
It labels experimental results separately. No decoder default or
production fallback changed. Run a complete 3-second D scan with
this option, and a 60-second reference comparison of the five
remaining candidates before promoting any compatibility policy.
RMS and onset alone do not establish fidelity; listen and compare
waveforms/timing across complete tracks and subsongs separately.

### SAP-D 60-second compatibility follow-up; SAP-S initial implementation

Five remaining D candidates rendered 60 seconds each with explicit
frame injection at ceee2aa/9411b0b, 2,880,000 mono frames each at 48 kHz,
2,992 calls each, zero skipped deadlines and no entirely silent
one-second bins. Lemmings Intro / Cygnus Lyrae / Poison / Star Pawns /
Vaxeen 4U: abandoned calls 407 / 361 / 300 / 374 / 477; Pearson
correlation of one-second RMS bins against ASAP .967 / .987 / .944 /
.796 / .952; aggregate RMS differences -6.13 / -4.82 / -5.06 / -4.85 /
-5.29 dB. These are not waveform fidelity metrics; no gain change or
production fallback. Full D post-IRQ corpus scan still unreported.

SAP-S is now parsed with required INIT and ignored optional PLAYER.
It runs continuously in the existing headless audio profile. At each
FASTPLAY boundary decrement byte $0045, increment $B07B only on zero
result, with modulo-256 wrap. Default interval 78*114 cycles, explicit
FASTPLAY honored. Initial RAM clock tick is placed at time zero and
subsequent updates occur at instruction boundaries; exact timing and
real files await comparison. No external player code incorporated.
Source: https://asap.sourceforge.net/sap-format.html (TYPE S).
Synthetic tests cover counter wrap, ignored PLAYER, default subsong,
NTSC/FASTPLAY override, malformed segment and CPU stop. Scanner now
supports --type S. No claim of real-file coverage until local tests.

### SAP-S first real-file scan

Fedora at 0980a33: SAP-B/C/D/S synthetic regression PASS. All seven
SoftSynth ASMA files (Husak Jakub) rendered nonzero mono PCM for
15 seconds, 720,000 frames per file at 48 kHz, 2,992 RAM clock ticks,
8,892 master cycles per interval, no runtime failures. This confirms
execution coverage, not correct musical progression or fidelity.
The final $B07B value was zero in all seven reports; verify clock
behavior and musical progression against the reference before release.
Comparison tool now supports --all to include successful scan rows.
Combined historical coverage of ASMA B/C/D/S: 6,337 files, including
explicit experimental scheduler retries and delayed onsets. Final
post-IRQ D full scan, all subsongs, longer playback and fidelity checks
remain outstanding. SAP-R has separate tests outside this ASMA count.
No decoder code changed in this checkpoint.

### SAP-S reference comparison (30 seconds)

Fedora at 541a9a4 (decoder unchanged from 0980a33): all seven SAP-S
files rendered 1,440,000 mono frames at 48 kHz, 5,984 clock ticks,
no entirely silent one-second bins. Onsets match external ASAP at
reported millisecond precision (1–5 ms). Pearson correlation of
one-second RMS bins, all 30 / excluding the first bin, and aggregate
RMS ratio in dB (Sauti relative to ASAP):

| File | r (30 bins) | r (29 bins) | dB |
|---|---:|---:|---:|
| Aquanaut | .8413 | .9932 | +2.18 |
| Do_You_Want_to_Dance_With | .8943 | .9977 | +1.86 |
| Kim_Wilde | .8235 | .9967 | +2.13 |
| Opanowanie_Swiata | .9815 | .9897 | +0.50 |
| Ucieczka_w_Nicosc | .9628 | .9689 | -1.29 |
| Wodospadem_Czasu | .9763 | .9984 | +1.19 |
| Wsrod_Gwiazd_Nadziei | .9683 | .9881 | +1.24 |

Computed from rounded RMS values in the local comparison report.
Initial transients differ substantially in some files. These are
energy-envelope measurements, not waveform or listening validation.
The Sauti/ASAP level ratio differs across SAP types; no global gain
adjustment. Clock progression is promising, but cycle-level fidelity
and full-track playback remain unverified. No decoder changes.
Next checkpoint: full post-change B/C/D/S corpus regression, all seven
synthetic test executables, then duration/subsong and fidelity audit.

### Full synthetic regression checkpoint

Fedora at cb057f9: all seven test executables rebuilt with C99,
-Wall -Wextra -Werror -pedantic -O2 and passed (core, cpu, machine,
pcm, pokey, sapb, sapr). This covers all five implemented SAP types
and mono/dual POKEY, not complete hardware or musical fidelity.
Next: repeat the full ASMA B/C/D/S scans with the current decoder,
explicit frame-restart retries for B/D only. Keep delayed-onset and
experimental results separately classified. All subsongs, complete
track durations, fidelity and provenance audit remain outstanding.
No decoder code changed in this checkpoint.

### Full ASMA regression checkpoint (2026-11-27)

Fedora, decoder at cb057f9, scanner at b01f40b. All seven synthetic
executables passed before corpus testing. Full ASMA scan at 48 kHz,
3 seconds, default subsong, explicit frame-restart retries for B/D:

| Type | Standard nonzero | Frame-restart nonzero | Silence | Runtime failures | Total |
|---|---:|---:|---:|---:|---:|
| B | 3814 | 1 | 9 | 0 | 3824 |
| C | 1742 | 0 | 13 | 0 | 1755 |
| D | 742 | 5 | 4 | 0 | 751 |
| S | 7 | 0 | 0 | 0 | 7 |
| Total | 6305 | 6 | 26 | 0 | 6337 |

All 6,337 files rendered; this is execution coverage, not fidelity.
D scan interrupted by operator; --resume validated 609 existing rows
and completed the remaining 142, with aggregate counts intact.
Previously investigated delayed onsets and experimental compatibility
cases are not new failures. No default fallback enabled. SAP-R tested
separately. Basic SAP implementation milestone complete; production
integration, complete durations, all subsongs, fidelity and detailed
license/provenance audit remain open. No decoder changes.

### All ASMA subsongs execution checkpoint

Fedora at 14bb6ad, same decoder as full default-subsong regression:
additional non-default subsongs, 3 seconds each at 48 kHz.

| Type | Standard nonzero | Frame-restart nonzero | Silence | Total |
|---|---:|---:|---:|---:|
| B | 1295 | 0 | 3 | 1298 |
| C | 661 | 0 | 3 | 664 |
| D | 48 | 2 | 0 | 50 |
| S | 0 | 0 | 0 | 0 |
| Total | 2004 | 2 | 6 | 2012 |

Combined default/non-default coverage: 8,349/8,349 rendered,
8,309 standard nonzero, 8 explicit frame-restart nonzero, 32 silent
at 3 seconds, zero runtime failures. This is not musical fidelity.
The six additional silent entries and two compatibility entries
require targeted reference checks. Comparison tool now passes the
CSV's zero-based song index to both Sauti and external asapconv (-s,
see https://asap.sourceforge.net/convert.html). Explicit --report-mode
uses the recorded scheduler per row; existing default behavior is
unchanged. No decoder changes. Full durations and production work remain.

### Additional subsong reference checks and declared-duration scan

Fedora at 2247577: eight pending non-default subsongs compared for
60 seconds each, zero runtime errors. Vox Regis songs 1/2/3 (zero-based)
Sauti/ASAP onsets 7.702/7.703, 7.701/7.701, 7.701/7.701 seconds.
Greenmon/Hello/Ray song 1 entirely silent in both players for 60 s.
Microx songs 3/4 experimental frame-restart: both onsets 20 ms;
53/422 abandoned calls, no skipped deadlines. Song 3 has 46 silent
one-second bins in both players. Pearson correlations of 60 RMS bins
for the five non-silent comparisons .99950/.99976/.99928/.99885/.99575;
aggregate Sauti/ASAP levels -6.72/-6.42/-6.48/-4.72/-6.75 dB.
These metrics confirm progression and explain silence, not waveform
fidelity or correctness of experimental stack behavior.

Renderer accepts explicit --milliseconds (before optional
--frame-restart), 1..5999999 ms, exact 48 frames/ms at 48 kHz.
Default seconds CLI remains unchanged. Scanner --full-duration tests
all subsongs including default, using per-song TIME tags in header
order. LOOP is recorded but only the declared interval is rendered;
missing, invalid or zero TIME are separate untested classifications.
WAV validation reads bounded chunks. New CSV includes song,
duration_ms and loop; resume validates the task prefix and metadata.
Source: https://asap.sourceforge.net/sap-format.html (TIME).
This is a diagnostic tool, not decoder EOF/loop/seek implementation.
Start with a small pilot per type before the entire corpus; recompile
the renderer first. New tool changes not yet locally tested.

### Parallel PCM-only duration pilot

Fedora at 05c4aaa, ASUS i7-12700H, first 20 SAP-B subsongs at
individual declared TIME, explicit B frame-restart retry enabled,
--no-wav. All five runs: 20/20 nonzero, no failures.

| Jobs | Wall seconds | User CPU seconds |
|---:|---:|---:|
| 4 | 85.548 | 213.167 |
| 8 | 51.341 | 220.557 |
| 12 | 43.891 | 225.295 |
| 16 | 33.074 | 241.294 |
| 20 | 25.821 | 263.324 |

20 workers fastest in this pilot (3.31x relative to 4), not a
sustained-load benchmark. PCM-only mode checks frame count, channels,
sample rate and nonzero status without WAV serialization; this does
not measure fidelity. Continue B using sapb-duration-fast20.csv with
--resume --limit 0, same renderer and duration policy. Other types
use distinct reports; B/D only enable explicit frame-restart retry.
No decoder changes. Full-duration coverage remains unverified.

### Full declared-duration corpus checkpoint

Fedora, PCM-only scanner, 20 workers, all 8,349 ASMA B/C/D/S
subsongs enumerated. User reported the following final CSV counts:

| Type | Standard nonzero | Frame-restart nonzero | Unknown TIME | Zero TIME | Total |
|---|---:|---:|---:|---:|---:|
| B | 5114 | 4 | 4 | 0 | 5122 |
| C | 2416 | 0 | 0 | 3 | 2419 |
| D | 790 | 8 | 3 | 0 | 801 |
| S | 7 | 0 | 0 | 0 | 7 |
| Total | 8327 | 12 | 7 | 3 | 8349 |

All 8,339 positive declared durations rendered exact frame counts
and nonzero PCM, with zero reported runtime failures. Ten entries
without positive duration were not tested at full length (previous
3-second coverage exists). Twelve compatibility rows versus eight
in the 3-second scan; identify exact changed rows before implementing
any automatic fallback. Do not infer correct audio from nonzero PCM.
LOOP entries rendered one declared duration, not validated looping.
Next: targeted 60-second reference comparison of unknown/zero TIME,
review headers and all compatibility rows; production metadata,
seek/loop, fidelity, security and provenance remain open. Comparator
supports repeatable --result filter; no decoder changes.

### Missing and zero TIME reference checkpoint

Fedora at 398e68f: all ten entries excluded from positive-duration
scan compared to external ASAP for 60 seconds. Seven unknown TIME
entries rendered nonzero (B: Why Do You Dance With Me, Mission Failed
Successfully, Unicum, Yo Ho; D: Veeblefetzer, Ataraxia, Silky Adventure).
Reported onsets agree within 1 ms, zero skipped deadlines. Three C
zero-TIME entries (Greenmon, Hello, Ray, song index 1) were silent in
both renderers throughout 60 seconds. No runtime errors. Unknown TIME
must remain distinct from zero TIME; these bounded tests cannot prove
an unknown end time. All 8349 subsongs now have execution coverage:
8339 at positive declared TIME, ten exceptions at 60 seconds. Fidelity,
loop behavior and production API remain unverified. Next inspect the
12 full-duration frame-restart rows, including late failures, before
automatic fallback design. No decoder changes.

### Full-duration compatibility comparison and rejected stack experiment

All 12 frame-restart subsongs matched external ASAP's channel count
and exact declared PCM frame count. One-second RMS envelopes (not
waveform or note-level equivalence), user runs 1153959 and 05ee15e:

| Subsong | Baseline full RMS r | Baseline tail r | Baseline relative dB | Restore-SP full RMS r |
|---|---:|---:|---:|---:|
| Chromatics | .944687 | .977252 | -6.77 | .944687 |
| Face of the Galaxy | .937735 | -.012874 | -6.52 | .937735 |
| Get Lucky | .967607 | .535404 | -6.52 | .967607 |
| Graphic Demo 8 | .976316 | .954547 | -4.83 | .976316 |
| Lemmings Intro | .932484 | .911238 | -6.01 | .838693 |
| Microx 3 | .666772 | .669218 | -4.71 | .624632 |
| Microx 4 | .996800 | .999969 | -6.71 | .801113 |
| Vaxeen Cygnus Lyrae | .942756 | .849974 | -4.72 | .919005 |
| Vaxeen Photographic | .958287 | .959410 | -4.32 | .952429 |
| Vaxeen Poison | .953130 | .988483 | -4.74 | .947907 |
| Vaxeen Star Pawns | .792967 | .906671 | -4.96 | .774648 |
| Vaxeen 4U | .936785 | .997811 | -4.54 | .897776 |

Restoring SP after abandoned calls leaves B reported metrics unchanged
and degrades full-envelope correlation for every D row. Six D rows
end at PC=$0000 in that experiment. Reject and remove the option;
restore all four source/tool files to 1153959. No automatic fallback
or global gain correction. Next run a paired control on Microx songs
0,1,2 (standard vs frame-restart, same reference and duration), plus
short Face of the Galaxy before the late budget failure. This tests
whether differences are introduced by scheduler even when standard
returns normally. It does not establish waveform fidelity.

### POKEY diagnostics and analog mixing experiment

Microx songs 0/1/2: standard and frame-restart reported identical
RMS metrics (.752651/.995567/.996657), POKEY write counts, and zero
abandoned calls in restart mode. AUDCTL no-reset experiment was
rejected (songs 0 and 3 worsened to .734507/.570444); reverted.
Synthetic SAP-B fixtures confirm steady-state divider frequencies;
slow 6.8 Hz tone has matching FFT peak despite misleading crossing
count. POLY4 phase sweep yielded mathematically allowed families in
Sauti, while ASAP selected a fixed family for the tested NOP delays.
No hardware phase correction inferred from that comparison alone.

Mixer test f16447c: constant other-channel bias 0/15/30/45 with
volume-15 DAC modulation: relative RMS Sauti 100/100/100/100%,
ASAP 100/52.75/22.71/11.90%. Hardware saturation is independently
documented in Avery Lee, Altirra Hardware Reference Manual, appendix E.2
(https://www.virtualdub.org/downloads/Altirra%20Hardware%20Reference%20Manual.pdf).
An opt-in 61-entry, normalized 16-bit LUT implements the published
piecewise exponential transfer approximation on the instantaneous
sum of four digital levels, before cycle integration. Generated from
the mathematical specification; no external emulator code/table used.
Uniform DAC weights, existing single DC blocker and provisional GTIA
mix remain approximations. Legacy path stays the default; no change
to CPU/POKEY digital scheduling. Select --nonlinear-mix in the renderer
and both reference comparison scripts. First local regression and
mixer/Microx comparisons pending; no claim of physical calibration.

Local 44db740 comparison: all 25 mixer fixtures completed. At DAC
volume 15, bias 0/15/30/45 normalized RMS now 100/55.74/27.34/13.41%
(vs ASAP 100/52.75/22.71/11.90%). Absolute response is not calibrated.
Microx all five exact-length results, unchanged CPU/write counters:

| Song | Linear RMS r | Nonlinear RMS r | Linear relative dB | Nonlinear relative dB |
|---|---:|---:|---:|---:|
| 0 | .752651 | .799459 | -5.30 | -.67 |
| 1 | .995567 | .995154 | -7.13 | -.52 |
| 2 | .996657 | .998522 | -7.08 | -.96 |
| 3 | .666772 | .563789 | -4.71 | -.63 |
| 4 | .996800 | .999905 | -6.71 | -.61 |

Keep the nonlinear option, not yet default. Song 3 remains an open
fidelity issue despite improved overall level. Add wide-integrator
regressions and a deterministic --sample selection to compare both
mixers on a larger corpus including stereo and other SAP types.

Deterministic 8-per-type sample (79a029c local report): all 31
nonlinear renders match declared frame counts and have absolute
relative RMS level difference below 1 dB. All mono. Linear SAP-B
section and regression output absent from supplied log. Paired C/D/S
rows: 19/23 improve full envelope correlation, 22/23 improve absolute
level difference (one unchanged). Unweighted per-subsong means:

| Type | Count | Linear RMS r | Nonlinear RMS r | Linear abs dB | Nonlinear abs dB |
|---|---:|---:|---:|---:|---:|
| B | 8 | missing | .980233 | missing | .4550 |
| C | 8 | .963217 | .969107 | 6.2925 | .5100 |
| D | 8 | .935453 | .970932 | 5.05125 | .54875 |
| S | 7 | .871425 | .995983 | 1.45857 | .45429 |

All seven ASMA S entries exceed .99 full-envelope correlation with
nonlinear mix. Keep option and test stereo explicitly before changing
default. --stereo-only selects STEREO header rows before --sample.
No waveform equivalence or full regression success inferred.

Stereo validation (b6b3427): paired deterministic 12 SAP-B subsongs,
all exact stereo frame counts and zero skipped deadlines. Mean absolute
relative RMS level difference 6.001667 -> 0.508333 dB; mean full
one-second RMS envelope correlation .972506 -> .985761. All 12 improve
level, 10 improve correlation. Train 3 song 3 (.979718 -> .976782) and
Byzex (.945422 -> .941799) regress slightly in correlation. Arsantica End
Theme improves .907006 -> .984348. Combined stereo RMS is not a
channel-isolation or waveform test.

Promote nonlinear mixing to the B/C/D/S SAP open default. Raw machine
API remains linear; SAP-R has a separate linear PCM path and still
needs independent nonlinear validation. Renderer and comparison
scripts accept --linear-mix for old baseline, --nonlinear-mix as
explicit alias of default. PCM scale is selected before audible
output (B/C INIT audio discarded and integrator reset). New default
regression and compatibility reruns pending; do not infer production
readiness or physical analog calibration from envelope metrics.

Local ad2c277 regression: all seven test executables PASS under
C99 -Wall -Wextra -Werror -pedantic -O2 (core, CPU, machine, PCM,
POKEY, SAP-B/C/D/S, SAP-R). Shared the same unmodified saturation
LUT between machine and SAP-R paths. SAP-R still defaults to linear
pending validation; its standalone renderer accepts --nonlinear-mix.
Added tests for both modes in mono/stereo and exact per-sample
comparison with a direct cycle-fed DAC oracle with independent
left/right sequences. This is an integration oracle using the same
PCM integrator, not a physical hardware reference. Regression rerun
and real SAP-R sample comparisons pending.

Local 50a011e: all seven strict C99 regression executables PASS,
including SAP-R mono/stereo in both mixing modes and exact DAC
sample integration oracle. Real sample comparison remains pending.

### SAP-R stereo music and default mixer (2026-11-27)

A local ASAPSCAN PAL video-frame register dump of ASMA Bad Apple Stereo
song 0 was converted to SAP-R using the diagnostic converter. 1500
register frames (18 bytes each), 30.084s, exactly 1444021 stereo PCM
frames at 48kHz in both mixers. Compared first 30s against original
SAP-B rendered by external ASAP; 100ms per-channel RMS envelopes:

| Mixer | L level dB | R level dB | L RMS r | R RMS r |
|---|---:|---:|---:|---:|
| Linear | -6.334 | -6.118 | .986002 | .949804 |
| Nonlinear | -.446 | -.303 | .993252 | .977616 |

No endpoint PCM samples in either Sauti render or ASAP reference.
Swapped-channel correlations were lower (.818474/.849871 nonlinear),
supporting left/right ordering for this generated stereo fixture.
Video-frame snapshots lose within-frame writes; this is not a
bit-exact comparison, not an independently authored stereo SAP-R file,
and not physical hardware validation. Generated music stays local.

Promote nonlinear mixing to the SAP-R open default, aligning all five
SAP types. Explicit --linear-mix preserves the previous renderer
baseline; --nonlinear-mix is an alias for the new default. Added
assertions for default selection. Final regression and byte-for-byte
comparison against previously rendered SAP-R PCM pending.

### SAP metadata

Local 5c49ac1 and c12bb6f: all seven strict C99 regression tests PASS.
TIME metadata now exposed for each B/C/D/S subsong and for R; absent,
valid (including zero), and malformed are distinct, and LOOP is recorded
only for valid syntax. No change to EOF/loop policy. R still uses
payload length to determine EOF. NAME/AUTHOR/DATE are retained in
owned NUL-terminated 256-byte fields with present/truncated flags.
Existing printable-ASCII and quoting rules remain; repeated text tags
use the last value. Text field regressions are pending local execution.

### Exact PCM EOF, seek and buffered reads

Local 46d3bf4, 87aa51e and 52ea070: all seven strict C99 regression
executables PASS at each checkpoint. Text metadata, optional B/C/D/S
sample-exact declared EOF and SAP-R transactional replay seek are tested.

New executable SAP pull layer (atari8_sapb_stream) owns an immutable
source copy and a separately allocated immovable machine. It queues
PCM emitted by a scheduler interval, supports arbitrary read sizes,
reports the consumed position, exposes optional declared length and
seeks by replay into a private replacement state. The old stream
survives failed seeks. Mono frames are padded with a zero right sample.
Buffer cap: one million stereo PCM frames; required allocation failures
report NO_MEMORY, while reaching the buffer cap reports RUNTIME. Valid zero TIME yields EOF; unknown/invalid TIME is unbounded.
LOOP is informational; no implicit repeat or automatic scheduler fallback.
Seek is linear in target playback time; metadata pointer returned by
stream_info is valid only until seek/close. The new pull layer is not
registered in production MaktabaSauti. Its sample-exact tests are pending.

Local 6deb509: all seven strict C99 regression executables PASS,
including the buffered executable SAP pull layer and seek tests.

Common atari8_sap_stream now dispatches B/C/D/S to the buffered layer
and R to the register reader. It owns the input, exposes stable metadata,
read/length/tell/seek/reset and opt-in whole-song repeat for known,
nonzero lengths. Repeat restarts the complete song, not a native loop
point; TIME LOOP remains informational. Errors are not treated as EOF.
Repeat and seek tests for all five types are pending local execution.
This is still an internal interface, not production registry integration.

Local bf5417b: all seven strict C99 regression executables PASS,
including common stream whole-song repeat across B/C/D/R/S.

### Sanitizer audit (2026-11-27)

Local 517f9aa deterministic fuzz harness, GCC ASan/UBSan with leak
checking and halt-on-error: PASS, 55,621 parser cases (1,654 executable
and 1,438 register inputs accepted) and 2,500 runtime cases. All 500
runtime opens per type succeeded. Fault observations B/C/D/R/S:
228/280/150/0/138 (observations, not unique failing inputs). No sanitizer
or leak reports. Guest errors from mutated instructions are expected.

Added separate Clang libFuzzer parser harness checking format-specific
structural and metadata invariants, intended for a local ASMA/SAP-R
corpus. No third-party samples committed. Coverage-guided run pending;
full regression suite under sanitizers also pending. These tests do
not establish production safety, in particular replay seeks are still
linear in position and need a resource/cancellation policy in the
public adapter. No automatic alternate scheduler fallback enabled.

Local 6d85841 coverage-guided parser run (Clang libFuzzer with
ASan/UBSan, local ASMA and generated SAP-R corpus): 1,000,000 runs
completed in 12 seconds, average 83,333 executions/s, final cov=321,
ft=958, active corpus=339/233 KiB, peak RSS=526 MB. No sanitizer or
crash report in supplied final log. The log is a tail of the run,
not a line-coverage report; coverage counters are not percentages.
Combined with the previous deterministic harness: 1,058,121 executed
cases (not necessarily distinct). Full regression suite under sanitizers
and resource-bound policy for the public adapter remain pending.

Local b5ac959: full strict C99 regression suite under GCC ASan/UBSan
with leak detection: 7/7 PASS, no sanitizer reports.
Added a pthread regression with 10 independent workers, all five SAP
variants in mono/stereo, mixed rates and explicit B alternate scheduler.
Each worker performs 20 open/read/seek/repeat/reset/close sessions and
compares output to serial PCM. TSan execution pending. The concurrency
contract is separate stream instances; concurrent calls on a single
instance require caller synchronization.

Local efd690d: ThreadSanitizer PASS after installing missing system
libtsan. 200 independent concurrent sessions on 10 threads, PCM
compared with serial baselines, no TSan reports.

### Common stream resource policy

The common pull interface now rejects reads larger than 65,536 PCM
frames, limits each repeating read to 16 song restarts, and defaults
seek replay targets to 600 seconds at the selected sample rate.
A caller may explicitly adjust the per-instance seek limit in frames.
A zero seek budget still permits reset. Known out-of-range targets
remain BAD_FORMAT. Resource rejection returns recoverable LIMIT,
without altering position on rejected read/seek; repeat LIMIT may
return a valid consumed prefix, and subsequent reads can resume.
These are work-size bounds, not wall-clock deadlines or cancellation.
Low-level diagnostic APIs are unchanged. Regression tests for the
resource policy are pending local execution.

### Session checkpoint: Face of the Galaxy scheduler transition

Local e09c10f: diagnostic renderer built with strict C99. Face of the
Galaxy song 0, 345.730s, nonlinear mixer, external ASAP comparison:

| Scheduler | Full RMS r | Last 10s r | Relative level | Abandoned calls |
|---|---:|---:|---:|---:|
| Restart from open | .963728 | -.029649 | -.46 dB | 2221 |
| Standard then switch after 729 calls | .948963 | -.386351 | -.41 dB | 2221 |

Both rendered exactly 16,595,040 mono frames at 48kHz, 20,718 calls,
zero skipped deadlines and zero silent one-second bins. Transition at
PCM frame 583951, master cycle 21774253. In the 270–300s window the
transition improves RMS r from .287572 to .946895, but 300–330s
worsens from .517399 to -.104251. Reject promotion of the hybrid
scheduler; retain --switch-after as a diagnostic only. No production
emulator behavior changed. RMS envelopes do not establish fidelity.

Session stop: user prefers to finish the Atari8 format family before
MaktabaSauti integration. SAP remains experimental: 12 compatibility
subsongs, detailed POKEY timing/noise and seek efficiency unresolved.
Next SAP session: investigate phase/state divergence using targeted
reference traces rather than another unvalidated global scheduler change.
Then native Atari8 formats (RMT first), with shared Atari8 backend and
family-level integration deferred until appropriate. Keep reference tools
and music external. No additional local test requested at this checkpoint.

### RMT v1 intake (2026-11-29)

#### High-note default tuning

When no caller tuning table overrides a pure-frequency distortion, the
default voice now limits notes 42–60 to a descending one-divider-per-note
progression. This models the high-note behavior observed in the standard
driver while keeping the independent equal-temperament helper unchanged.
On generated single-note fixtures, five pure-frequency distortions each
match 57/61 sampled ASAP AUDF/AUDC pairs, up from 45/61; notes 5, 6, 36
and 39 remain different. In the first 1,500 sampled video frames of the
local Aurora stereo module, register 2 improved from 1,372 to 1,436 exact
samples; the remaining 17 register counts were unchanged. These samples
do not demonstrate full-song, waveform or PCM equivalence. Explicit tuning
tables still override this approximation.

Subsequently, four one-divider corrections for notes 5, 6, 36 and 39
raised the same five-distortion synthetic comparison to 61/61 each.
In the same 1,500-frame Aurora sample, 17 of 18 registers matched on
every sampled frame, and register 9 matched 1,110/1,500; its remaining
differences involve other tuning behavior. This is not a PCM, timing,
whole-song, or alternative-driver equivalence claim. Supplied tuning
tables continue to take precedence over these default corrections.

The default unlinked C-bass mapping now uses a compact, empirically fitted
standard-driver approximation. Its effective tuning constant is not a
claim about the physical POKEY clock. Against local ASAP, generated
single-note C-bass fixtures match 61/61 sampled AUDF/AUDC pairs (previously
29/61). Aurora matches all 18 sampled registers for 5,000 video frames
without supplied tuning. Tests cover transition notes, portamento, linked
fallback and caller-supplied tuning; the independent physical approximation
helper remains available. The result does not prove PCM, intermediate
register timing, alternative-driver, or full-song equivalence.
The first 2,000 sampled frames of Chicken Valley match 8/9 registers
throughout; the remaining frequency register matches 536/2,000, so other
bass tuning still requires work.

The unlinked E-bass fallback now also uses a compact empirical model of
the standard driver's tuning; the separate physical approximation helper
and caller table overrides are unchanged. The local synthetic note probe
matches 61/61 AUDF/AUDC pairs instead of 32/61. Chicken Valley now matches
all nine sampled registers for 8,500 video frames. Voice and adapter tests
pass with ASan/UBSan. These observations do not establish PCM equivalence,
intra-frame timing or compatibility with every RMT driver.

The default unlinked C and E bass calculations find the closest eligible
divider on each side of the ideal frequency instead of scanning all 256
dividers. Tests cover all 61 notes for both mappings against the previously
verified standard-driver values. A local microbenchmark of two million
pairs of low-note calculations took 0.03 s instead of 0.62 s; this measures
the tuning calculation only, not overall decoder throughput.

The default linked 16-bit bass approximation now uses a separately fitted
tuning constant, without changing the physical approximation helper or
POKEY clock. On synthetic single-note fixtures compared with the local
ASAP RMT player, exact linked periods improved from 6/61 to 35/61; remaining
errors are largest at the lowest notes. Explicit shared or per-distortion
16-bit tables still take precedence. In 5,800 sampled frames of the local
Why Do You Dance With Me RMT, 15/18 registers matched throughout; the
remaining frequency registers matched 4,761, 5,598 and 4,559 frames.
These are sample-boundary register comparisons, not PCM or general-driver
equivalence. Voice and adapter tests pass with ASan/UBSan.

Subsequently, empirical corrections to the calculated linked dividers
raised the standard-driver single-note comparison to 61/61. The locally
supplied standard SAP and ASAP's native RMT player agreed for all 61
synthetic linked notes. Without a supplied tuning profile, the local Why
Do You Dance With Me RMT now matches all 18 registers over 5,800 sampled
video frames. This is not evidence of intra-frame timing, PCM or modified
driver equivalence. The corrections apply only to the built-in fallback;
caller tables and the physical approximation helper remain unchanged.

At 4cf8e3d, an extended comparison of three locally supplied RMT files
(Chicken Valley, Aurora and Why Do You Dance With Me) matched every sampled
POKEY register for 15,000 video frames per file against ASAP's native RMT
player. This covers 135,000 mono and 540,000 stereo register values; it is
not a comparison of intermediate writes or PCM. The external files and ASAP
remain separate from the repository. Reproduce with the regression-built
register dumper and, for each local file:

    ASAN_OPTIONS=detect_leaks=0 python3 tests/compare_atari8_rmt_registers.py FILE.rmt /path/to/asapscan \
        build/rmt-regression/registers 15000 --strict

At ba5cfe9, this comparison was repeated for the same three files: all
15,000 sampled register rows per file still matched. The self-contained
regression suite and its optional ASAP probes also passed, including
overlapping data, track-index wrap, inferred subsongs, empty channels,
and mono/stereo multi-speed fixtures. A fresh 10-second Chicken Valley
PCM comparison gave sample correlation 0.516 and 100 ms envelope
correlation 0.990, confirming that sampled register agreement does not
resolve the documented waveform and timing differences. Reference tools
and music remain external; the comparisons do not establish full-format
or hardware equivalence.

#### NTSC sample clock

RMT PCM integration and cycle-derived durations use the NTSC master clock
as the exact ratio 3,579,545/2 Hz instead of rounding it to 1,789,773 Hz.
The integrator uses integer time units, so this also applies to fractional
sample boundaries without accumulating rounding error. PAL remains at
1,773,447 Hz. This corrects a small long-duration drift; it does not resolve
POKEY waveform, player timing, or emulator-specific resampling differences.
The clock values are documented in the [ASAP SAP timing specification](https://asap.sourceforge.net/sap-format.html). The shared PCM integrator
retains its existing integer-clock mode for other callers.

#### RMT PCM comparison diagnostic

`tests/render_atari8_rmt_pcm.c` renders bounded 48 kHz PAL signed 16-bit
PCM, and `tests/compare_atari8_rmt_pcm.py` compares it with WAV rendered
by a locally supplied ASAP executable. It reports sample correlation,
one-second sample correlations, level and 100 ms RMS-envelope correlation;
temporary reference audio is not kept. The renderer was checked with mono
and stereo generated fixtures under ASan/UBSan.

    cc -std=c99 -O2 -Wall -Wextra -Werror tests/render_atari8_rmt_pcm.c \
        src/decoders/retro/atari8/atari8_rmt.c src/decoders/retro/atari8/atari8_rmt_voice.c \
        src/decoders/retro/atari8/atari8_rmt_player.c src/decoders/retro/atari8/atari8_core.c \
        src/decoders/retro/atari8/atari8_pokey.c src/decoders/retro/atari8/atari8_pcm.c \
        -o build/render_atari8_rmt_pcm
    python3 tests/compare_atari8_rmt_pcm.py INPUT.rmt build/render_atari8_rmt_pcm /path/to/asapconv --seconds 10

In the first 10 seconds of local Chicken Valley, sample correlation was
0.516 and 100 ms envelope correlation 0.990. In local stereo Aurora,
sample correlations were -0.110 and 0.353, while envelope correlations
were 1.000 and 0.997 (rounded). These results demonstrate substantial
waveform/phase differences despite the previously observed register
agreement; they do not by themselves isolate scheduling from POKEY or
mixer/resampler behavior. Reference music and executables remain local.

`tests/probe_atari8_rmt_write_timing.py MODULE ASAPSCAN --frames 4` inspects
direct absolute POKEY stores in a local ASAP CPU trace. On the generated
mono fixture and one local mono song, instruction entries for D200..D208
occurred at cycles 34, 38, 50, 54, 66, 70, 82, 86 and 90 of each sampled
video frame. In one local stereo song the two POKEYs' stores interleaved,
with instruction-entry offsets ranging from 34 to 169 cycles. The native
RMT player currently writes the computed registers together, so matching
frame-boundary values cannot establish matching within-frame timing. These
are instruction-entry timestamps, not bus-write times; indexed stores are
omitted, and four frames from a few local fixtures do not establish a
universal driver schedule. The diagnostic changes no playback behavior.

The experimental SDK option `rmt.pokey_init=skctl64` holds SKCTL at
zero for 64 master clocks on each active chip, then writes 3. This happens
before the first player call and does not consume PCM frames. Seek and
reset preserve this selection. The default `native` keeps the original
startup phase. The controlled start supports repeatable chip comparisons
and does not imply that every original driver uses that reset sequence.

The RMT player can schedule those observed mono/stereo stores instead of
applying them simultaneously.
`tests/compare_atari8_rmt_pcm.py ... --timed-writes` selects this mode in
the diagnostic renderer. The public decoder offers the experimental option
`rmt.write_timing=staggered`; `simultaneous` remains the default. Seek and
checkpoint state retain the chosen schedule. It models one reference driver,
does not identify the driver used by a module, and may sound less accurate for
other players or hardware. A call interval too short for every scheduled store
is rejected, since the overlapping player calls are not modeled.
Pending writes are part of the player state; synthetic mono/stereo tests
check register convergence, state copies and identical continuation PCM.
With a diagnostic 1,773,490 Hz timebase and 18-sample delay, five-second
sample correlation for the local Chicken Valley fixture changed from
0.749 to 0.087; stereo Aurora changed from 0.522/0.153 to -0.780/0.937.
These mixed results exclude a general improvement from this schedule.
For the first five seconds of the stereo `hightide.rmt` example from tracker
revision `78f89a9`, compared with ASAP `466f966`, sample correlations changed
from 0.027/0.243 to 0.184/0.416 and 100 ms envelope correlations changed from
0.975/0.944 to 0.997/0.989. These are measurements of one file, not a general
quality guarantee.
A fresh five-second Aurora stereo PCM comparison against ASAP `466f966`
showed sample correlations changing from -0.149/0.340 to -0.013/0.045
when staggered writes were enabled; 100 ms envelope correlations remained
above 0.999 in both modes. This reinforces keeping the schedule optional;
these are emulator measurements, not physical POKEY measurements.
For synthetic stereo modules at instrument speeds 5–8, explicit FASTPLAY
312 PAL or 262 NTSC, 25 randomized cases per speed and clock matched 20,000
sampled register rows with ASAP. The cases combine wide effect parameters,
note-table changes, tempo changes and jumps. A PAL 20-case subset also matched
with the optional staggered write schedule. With shorter FASTPLAY 62 PAL or 52
NTSC, other generated cases diverged at frame-boundary snapshots in both write
modes. Some reference rows contain a mixture of register states. In the PAL
seed `20261201`, case 3, FASTPLAY 62 trace, ASAP restarts its SAP-B player
trampoline at cycle 33,069 while the call started at cycle 26,001 has not yet
returned. In 12 frames the trace shows one interrupted and 59 completed calls.
This establishes an overlapping-call mechanism in that case; it does not
explain every mismatch or model the interrupted player's partial state. The
last observed instruction before that restart was at `$08F6`, with `X=1`,
after processing had entered a channel's instrument state; replay cannot be
modeled as merely dropping a complete call. The CPU trace diagnostic reports
the last observed instruction for interrupted calls of this ASAP trampoline.
The register dumper now advances by exact POKEY cycles for FASTPLAY
modules, instead of estimating the video boundary from whole PCM frames.
For FASTPLAY 157, a prior comparison at frame 77 sampled the native player
before the reference boundary and incorrectly showed a register mismatch;
with cycle-boundary sampling, 100 generated stereo cases matched all 20,000
sampled register rows using the experimental staggered write schedule.
Another 40 generated cases with seed 518309 matched 4,000 register rows
at FASTPLAY 157 using that schedule; this is a register comparison, not
evidence of cycle-exact audio.
Four additional FASTPLAY values (155, 156, 158 and 159), each with 40
synthetic fixtures, matched another 32,000 sampled register rows. A
CPU trace showed no interrupted calls in the initial case. The default
simultaneous mode still differs at that boundary, where the reference has
only written part of its next register set. This validates those snapshots,
not general timing or PCM equivalence. The cycle-step API
and ordinary PCM reads are tested for identical player state and samples in
PAL/NTSC and both write modes.
The register dumper and polyphonic probe accept
`--timed-writes` to investigate the alternative write schedule.
The offsets are nominal final instruction cycles inferred from one ASAP
driver, not measured hardware bus events; NTSC and other drivers have not
been validated. Keep default playback unchanged.

`tests/probe_atari8_rmt_audctl_switch_phase.py` measures a sustained
pure voice that temporarily changes from slow to fast clock and back. On
16 generated PAL fixtures (four AUDF values and four switch durations),
all sampled registers matched ASAP, but post-transition relative phase
differences ranged from about 14° to 171°. Simply retaining the existing
native countdown instead of restarting it improved some cases and worsened
others; it was not adopted. The [MAME POKEY implementation](https://github.com/mamedev/mame/blob/master/src/devices/sound/pokey.cpp)
models separate 8-bit counters and delayed borrow, while the native model
currently combines counter and reload delay. This suggests that accurately
handling transitions needs those states to be represented separately. The
measurements compare emulators and do not establish physical phase. Set
`RMT_REFERENCE_PCM=1` with `RMT_ASAPSCAN` to run the new probe.
With count conversion and a separate pending fast borrow, the same 16
fast-clock fixtures reduced absolute phase difference against ASAP in eight
cases, increased it in six, and left two unchanged relative to the earlier
restart model. The remainder is not evidence of physical timing accuracy.
The probe's `--base-clock` variant switches between the 64 kHz and 15 kHz
sources. Retaining the running count follows the independent MAME model;
it reduced absolute phase difference against ASAP in 10 of the 16 cases,
increased it in five, and left one unchanged. Several cases still differ
substantially. Timer-edge pipeline and reference
player timing remain unresolved, so this is not a general PCM-equivalence
claim.

The tone, phase-transition and gate probes also accept `--timed-writes`.
With the experimental schedule, 24 isolated frequency excursions at one
start point still differed by at most 0.24 degrees from ASAP. In 20 mute
cases and five same-note retriggers, its relative phases were unchanged
from the simultaneous-write mode: Sauti preserved phase through every
mute, while ASAP inverted it in 10 of 20. Thus this particular scheduled
write model does not explain the muted-tone phase discrepancy; it also
does not establish which emulator matches a physical POKEY.

`tests/probe_atari8_rmt_pcm_tones.py` uses a generated mono fixture to
repeat the PCM comparison for direct pure dividers 6, 12, 31, 60 and 100.
In a local five-second probe, whole-second positive zero-crossing counts
after the first second agreed to within one crossing in each case. The
reference has additional raw zero crossings concentrated near startup,
especially the first millisecond; raw crossings can include low-amplitude
ringing and are not a reliable general pitch estimator. This narrows the
investigation but does not isolate startup phase, filtering and sub-frame
register timing, or justify changing the POKEY clock. No player behavior
was changed by this diagnostic.

The tone diagnostic also estimates relative phase in 100 ms windows and
the best integer sample lag (ambiguous modulo a tone period). During the
first ten seconds, phase slopes imply reference-minus-Sauti frequency
differences corresponding to approximately +43.06, +43.07, +43.08,
+43.15 and +43.34 Hz at the effective master-clock level for AUDF values
6, 12, 31, 60 and 100, respectively. These are local ASAP-versus-Sauti
measurements, not independent physical-clock measurements; the source
could include timebase or resampling differences. No clock change is made
without independent evidence. Synthetic tests check phase sign, lag,
silence and window bounds.

Inspection of the local ASAP implementation identifies a quantitative
source of this drift: its 18-bit fixed-point sample factor at 48 kHz PAL
is 7,095. The implied timebase is 48,000 × 2^18 / 7,095 =
1,773,490.063425 Hz, or +43.063425 Hz relative to 1,773,447 Hz. This
explains the measured slope for stable tones without asserting a different
physical POKEY clock. `tests/compare_atari8_rmt_pcm.py` can print this
version-specific calculation with `--reference-clock-diagnostic`; it
does not modify playback or explain the remaining phase and mixing errors.

The PCM tools accept diagnostic-only clock, sample delay and polarity
experiments; they do not change production playback. At 1,773,490 Hz the
measured relative phase drift of five synthetic pure tones dropped to
approximately 0.05–0.09 equivalent clock Hz over ten seconds. Inverting
those tones and delaying Sauti by 18 samples also yielded correlations of
0.95–1.00 over five seconds. The same polarity inversion was wrong for the
two tested music modules. Without inversion but with that experimental
clock and delay, ten-second correlations were 0.697 for Chicken Valley
and 0.443/0.549 for stereo Aurora. Aurora's per-second correlations still
changed sign, despite the first two seconds exceeding 0.95 per channel.
This rules out a universal fixed polarity/latency correction and motivates
isolating phase transitions after register changes. These are emulator
comparisons, not measurements of physical hardware.

`tests/probe_atari8_rmt_pcm_transition.py` now generates independent mono
RMT fixtures that briefly change AUDF and then return to the initial tone;
the phase change is measured relative to an unchanged control separately
for each renderer. Optional `--dump` and `--asapscan` also verify that the
entire sampled register sequence and intended transition agree. For four
initial dividers, two excursion dividers, three hold lengths and four
starting positions (96 cases), measured phase-change differences were at
most 0.24° in this local ASAP comparison. All 24 traces at start position
25 were additionally checked register by register. This does not establish
absolute phase or cover note retriggers, multiple channels, distortions,
linked timers or within-frame register-write timing. The diagnostic's
generated fixture layout has independent synthetic tests; no player change
was made based on these cases.

`tests/probe_atari8_rmt_pcm_gates.py` compares a held tone against the
same tone with a transient zero-volume envelope, or with a same-note
retrigger, measuring post-event phase against the independent control.
For five pure dividers and mute durations 1, 2, 4 and 8 video frames,
Sauti preserved relative phase in all 20 cases; ASAP showed a 180-degree
post-mute difference in 10/20. All five same-note retriggers preserved
phase in both. In every case, the sampled frequency and volume register
traces matched and the expected mute pattern was verified. This is an
ASAP PCM observation, not proof of physical behavior: earlier Altirra
mute-phase experiments used different setups and preserved phase. Do not
replace the POKEY model solely to fit this discrepancy. These results
suggest one possible source of PCM phase differences that register
snapshots cannot reveal; other distortions and channels remain untested.

An independent full AltirraSDL PAL probe now covers the same five AUDF
values and four mute durations. Two synchronized pure channels were
recorded before and after muting one, normalized against a single-channel
recording. All 20 cases preserved relative phase; normalized two-channel
amplitude stayed near 1 (approximately 0.9998–1.0009 before and after).
This agrees with Sauti's behavior and differs from the above ASAP RMT PCM
observation. The Altirra test synchronizes channels with STIMER and uses
volume 3, so it is not an identical RMT-driver execution or real-hardware
measurement. `tests/probe_atari8_bridge_rmt_mute.py` requires a locally
running AltirraSDL Bridge and its separately installed SDK; no emulator or
reference audio is bundled. No production POKEY change was made.

#### Command 7 driver variation (diagnostic)

`tests/probe_atari8_rmt_command7.py` compares locally supplied SAP drivers
using a transient stereo fixture and one sampled video frame per parameter.
With note 24 and distortion A, the standard local driver produced AUDF1/AUDC1
`00/00`, `3C/FF`, `00/00`, `00/00`, `00/00` for parameters
`7F`, `80`, `81`, `FE`, `FF`, respectively. The modified `-132` driver
produced `00/00`, `3B/AF`, `3A/AF`, `3B/AF`, `3B/FF` for the same inputs.
These observations do not establish the modified driver's general command
semantics or intermediate register timing. In particular, interpreting every
high-bit parameter as DAC would be incorrect. No reference driver or music
is included in the repository.

The public option `rmt.command7=audctl` now selects the newer command-7
interpretation explicitly; `classic` is the default. Values `$00..$fb` set
the voice's AUDCTL while keeping its current note, and `$ff` requests
volume-only output. `$fe` enables and `$fd` disables POKEY two-tone mode;
`$fc` leaves the state unchanged, as observed in the sampled local driver.
Conflicting two-tone commands on a POKEY give priority to its lowest-numbered
voice. The existing POKEY force-break model is a steady-state approximation,
and the RMT player changes SKCTL at the high-level tick rather than at an
emulated player instruction; this does not establish cycle-exact PCM.
The chosen AUDCTL persists until another change or a new note. On generated
fixtures, all 252 ordinary values on each mono and stereo channel matched
the standard reference with equivalent fixed AUDCTL over four sampled
frames; the volume-only exception, eight distortions and 81 multi-voice
combinations with and without filtering also matched. For a
modified local 4x driver, command and fixed AUDCTL matched independently
for 2,016 single-channel cases and 81 multi-voice settings. This does not
establish every newer-driver effect or its custom tuning and PCM fidelity.
For two-tone, 50 generated stereo cases matched 300 SKCTL state pairs in
the same driver's CPU trace, including silent voices, conflicts and the
`$fc`/`$ff` cases.
Another 500 independently randomized multi-voice fixtures matched 3,000
sampled SKCTL pairs. With volume and instrument changes, 100 fixtures
matched 3,200 pairs; ten longer fixtures matched another 3,000 pairs over
300 frames each. For speeds 1x through 4x, 30 fixtures per speed matched
9,600 pairs in total over 80 frames per fixture. These compare register
snapshots against one modified driver; they do not prove sub-frame timing
or PCM equivalence.
Use `tests/probe_atari8_rmt_two_tone.py` with the local driver and ASAP;
the optional regression runs fixed and seeded instrument-switch cases at
all four speeds when `RMT_MODERN_REFERENCE_SAP` is set.
The switch generator was corrected after an earlier run accidentally used
stationary tracks. The 100-fixture, 300-frame and four-speed results above
were rerun after the fix; a self-contained fixture test now checks the
encoded volume and instrument changes.

`tests/probe_atari8_rmt_two_tone_pcm.py` generates two-tone and control
fixtures, checks their sampled audio registers and SKCTL against a locally
supplied modified driver, and compares three seconds of PCM. In two audible
cases (note pairs 28/26 and 32/28), sample correlations against local ASAP
were 0.185 and 0.084 with the normal clock and no alignment. With the
diagnostic-only 1,773,490 Hz sample timebase and an 18-sample delay, they
were 0.986 and 0.985; the two-tone-disabled control was 0.995. In the
inverse 26/28 case the reference was silent and Sauti had a small startup
transient (RMS 33 over three seconds). These are isolated synthetic cases,
not evidence of phase accuracy for arbitrary music or real hardware.
The probe and reference files remain local; set `RMT_REFERENCE_PCM=1` along
with `RMT_MODERN_REFERENCE_SAP` and `RMT_ASAPSCAN` to include it in the
optional regression. The renderer's `--command7-audctl` switch and PCM
comparison's `--reference` option are diagnostic, not new public settings.
Tracker command reference: https://github.com/raster-atari-org/RASTER-Music-Tracker/blob/1.36/doc/rmt_en.md

The 1,000-case randomized stereo run with switched instruments, note tables
and wide effect values matched ASAP over 200,000 sampled register rows at
the pre-change revision. It tests the classic mode, not the new option.
At f82e50c, a second seed (7310409) with 500 generated stereo fixtures,
switched instruments, tables, wide effects and notes matched ASAP across
100,000 sampled register rows. This checks register snapshots, not PCM
fidelity. The same probe accepts `--progress-every 50` for long runs.

RMT work now starts with a dependency-free, non-playing v1 module reader.
It accepts the documented `RMT4` and `RMT8` binary-load layout, validates
the first load segment and its absolute table addresses, and exposes module
geometry plus the optional song name segment. Legacy pre-release layout
(`version 0`) and the draft RMT v2 layout are deliberately reported as
unsupported at this historical checkpoint. This initial reader was not a player and was not registered in MaktabaSauti:
the RMT replay routine must be independently implemented from the public
format semantics, rather than copied from a GPL tracker/player.

    make test-atari8-rmt

Format reference: RASTER Music Tracker, "RMT Module File Format", v1,
https://github.com/peterdell/RASTER-Music-Tracker/blob/dev/doc/rmt_format.md

Later update: the parser and player also accept draft v2 with only the
first segment, which the draft specifies to replay as v1. They additionally
accept RMX1 plus its required run-address segment when the metadata contains
quoted NAME, AUTHOR and DATE fields, optional SONGS 1,
DEFSONG 0, NTSC, STEREO, FASTPLAY and one valid TIME. FASTPLAY specifies
1–32767 scanlines of 114 cycles per player call; without it, the existing
engine-speed-based timing remains unchanged. The explicit `rmt.fastplay`
option accepts 1–32767 scanlines and overrides both the header-derived
interval and v2 FASTPLAY metadata; it is retained across seek and used in
cycle-derived duration. A local RMT extracted from a SAP with FASTPLAY 112
matched all registers for 1,000 sampled frames when configured with that
option. In 58 PAL files whose original SAP and extracted RMT had differed,
the original SAP timing alone resolved two comparisons of 300 register rows;
the other 56 still differed. The value is not inferable from a v1 RMT alone.
NTSC selects the NTSC clock
unless the caller explicitly supplies `rmt.clock`; STEREO is checked
against the module header. The text fields are exposed as title,
artist/author and date tags; no embedded display code is executed. By
default, TIME bounds output at the declared duration when starting at line
zero; explicit `rmt.loops` or a nonzero start line retain cycle-based
behavior. Common `loop=off` also honors a valid TIME, while `loop=on`
plays indefinitely. An invalid TIME value remains available as raw metadata and falls
back to cycle-based duration without preventing playback. Later TIME records
remain available but do not replace the first song's duration. The TIME LOOP
marker is informational. Unknown metadata fields
and structurally valid unknown typed segments are ignored as the draft's
extensibility goal specifies. Metadata declaring multiple songs is playable
when the caller supplies an explicit `rmt.start_line`; the draft does not
define a mapping from song numbers to standard sequence lines, so automatic
song selection remains unsupported. In that case cycle analysis supplies
the duration rather than associating an arbitrary TIME with the chosen line.
Supplying both `rmt.start_line` and `rmt.subsong` explicitly associates a
line with a song number and uses that song's valid TIME; `rmt.loops` or
`loop=on` takes precedence, and missing or invalid TIME falls back to cycle
analysis. The same explicit association works for single-song metadata:
`rmt.subsong=0` can associate TIME with a nonzero start line. An out-of-range
song number is rejected. For such an explicit association, the matching
`rmt.subsong.N.start_line` tag returns the supplied line. Other songs in a
multi-song metadata file still have no inferred mapping or complete
`rmt.subsong.count`; `rmt.declared_song_count` reports the metadata count.
Requests for a song index beyond that declared count report out of range,
even when mappings for valid indices are unavailable.
Known playback-affecting fields not yet implemented and PLR or TUN segments
remain explicitly unsupported.
This is limited draft compatibility, not full v2 support.
The upstream format document now contains an open TUN1 proposal: it calls
for a driver-layout identifier and optional tuning settings and explicit
table blocks, but leaves the binary representation undecided and says that
nothing reads or writes the segment yet. Consequently, the existing
diagnostic tuning options are not treated as a TUN1 decoder. See the
[upstream TUN proposal](https://github.com/peterdell/RASTER-Music-Tracker/blob/dev/doc/rmt_format.md#open-proposal-content-of-the-tun-segment).
The legacy version 0 instrument layout is also interpreted: its fixed eight-byte
note table, packed lengths and loops, and envelope entries are mapped onto the
native replay model. Generated mono and stereo v0 modules and their equivalent v1 modules produce
identical PCM and seek results; a separate test checks maximum table and envelope
lengths. A voice-level comparison also exercises all eight note-table lengths,
four table modes and changing envelope commands over 160 ticks per case.
These synthetic checks do not establish compatibility with every historical v0 player.
For seven local RMT v1 examples from tracker revision `78f89a9`, instruments
representable in v0 were independently repacked into the old layout and
appended to the first module segment. All seven repacked modules matched their
originals byte-for-byte for ten seconds of PCM. These are converted v1 songs,
not historical v0 recordings. `tests/probe_atari8_rmt_v0_equivalence.py`
repeats the check for a supplied module; `RMT_V0_REFERENCE_MODULE` adds it to
the regression suite. Instruments with more than eight table entries, more
than 32 envelope steps or AUDCTL bits unavailable in v0 cannot be repacked.
The layout was identified from the tracker's historical instrument loader at
https://github.com/raster-atari-org/RASTER-Music-Tracker/blob/78f89a9cdbbc021417ecbe2ba11312612ec02c8a/src/cpp/InstrumentsAtaFormat.cpp.
Instrument speeds 5 through 8 are also accepted, matching the range read by
the historical tracker. Without FASTPLAY, calls are spaced across the video
frame using alternating whole-cycle intervals when the division has a remainder;
the accumulated time remains exact over each complete group of calls.
Seek tests compare PCM across ten-second checkpoints for PAL speed 5 and
NTSC speed 8, including the saved fractional timing phase.
With explicit FASTPLAY, synthetic speed 5–8 fixtures matched 100 sampled
register rows each against ASAP in PAL and NTSC, including track volume and
note changes. Ordinary v1 PAL speed 6 and 8 fixtures also matched when their
intervals are exact whole scanlines: 20 cases and 2,000 rows total. This does not establish
the intended scheduling of all historical high-speed players, especially at
speeds 5 and 7, or PCM equivalence.
Malformed descriptive fields remain available as raw records but do not
block playback; for duplicates the first usable field is exposed as the
ordinary title, artist or date tag. The supported text subset includes printable $20–$7c and graphical glyphs
$00–$1a, with inverse-video styling discarded. Actual editor-control byte
values are excluded even when their inverse glyphs exist. The glyph mapping
includes supplementary-plane Unicode symbols; the caller receives UTF-8.
Other control characters are retained as raw metadata, not treated as
UTF-8 or Latin-1. If a requested tag contains one of these,
that tag returns unsupported without preventing module playback or access
to unrelated tags. The `rmt.text_encoding` option applies only to v1 names.
ATASCII reference: Atari 800 Technical Reference Notes, Appendix G,
https://www.atarimania.com/documents/atari-800-technical-reference-notes.pdf
Unicode legacy-computing mapping proposal (ATARI8IG),
https://www.unicode.org/L2/L2019/19025-aux-mappings.zip
The internal `atari8_rmt_v2_inspect` also validates the draft RMX1 metadata
segment, its required run-address segment and bounded typed extra segments;
it reports whether PLR or TUN is present and exposes the metadata text as a
borrowed ATASCII byte span. It neither executes display/player code nor
interprets the proposed tuning data. This structural API is separate from
playback, which accepts only the metadata-only subset described above.
For FASTPLAY values 78, 100, 157, 312, 500 and 1000, 40 generated mono
modules each matched 80 sampled frames against equivalent local ASAP SAP
wrappers (19,200 register rows). The public adapter's duration and seek
tests cover PAL/NTSC and mono/stereo. Extremely short intervals are modeled
as ideal high-level calls; a `FASTPLAY 1` reference probe disagrees with the
CPU-driven ASAP player, so this does not establish emulation of player-call
overruns or cycle-exact timing at such rates.
With NTSC selected in v2 metadata and equivalent SAP wrappers, 50 generated
stereo modules for each FASTPLAY value 131, 262 and 524 matched 100 sampled
frames against local ASAP. The cases combine wide note and effect parameters,
tempo changes and multiple instrument table entries. This compares snapshots,
not intermediate register writes or PCM fidelity.
`atari8_rmt_v2_metadata_next` iterates the raw RMX records in order,
preserving repeated keys and the original ATASCII values and quotes. It
does not yet interpret playback-affecting tags; malformed or truncated
records fail transactionally.
`atari8_rmt_v2_segment_next` similarly exposes each validated extension's
three-letter type, version digit and borrowed payload, in file order. It
accepts optional binary-load markers and returns EOF or a transactional
error without executing or interpreting PLR/TUN contents. This structural
access does not make modules containing those segments playable.
For playable v2 files, the MaktabaSauti tag interface exposes all RMX
records in original order as `rmt.metadata.N.key` and
`rmt.metadata.N.value` (zero-based). Repeated and unknown keys are retained,
and values preserve their original quotation marks. Keys are ASCII; values
are converted from supported ATASCII glyphs to UTF-8. An out-of-range index
ends enumeration; control bytes in a value report unsupported for that tag.
`rmt.declared_song_count` exposes an explicit SONGS declaration,
`rmt.default_song` exposes DEFSONG (default zero), and `rmt.song.N.time`
exposes the corresponding raw TIME value. These describe metadata, not a
mapping from song numbers to standard-player sequence lines.
Synthetic tests and three local external RMT modules (one mono and two
stereo) pass; external files remain outside the repository. This checks
the header and table layout, not individual instrument or track events.

The reader accepts up to 256 entries in the track-address tables, including
slots that cannot be selected in a sequence. Generated modules with 255 and
256 entries and track 253 in channel 2 matched ASAP in all nine sampled
registers over 100 frames. Sequence bytes `$fe` and `$ff` retain their jump
and empty-track meanings even when those table slots exist. In the sampled
classic driver, `$fe` in any sequence channel
instead jumps to the address in bytes 2–3 of the line, after loading prior
channels. This behavior is implemented, including their retained cursors;
a generated second-channel jump matched ASAP for 100 register rows. This
does not establish the behavior of every modified driver.
Consecutive sequence jumps are followed until a pattern or a repeated
address is reached, instead of stopping after 256 jumps. A generated chain
of 256 jumps matched the classic reference for 100 sampled register rows;
the public decoder test also checks playback and seeking for that module.
Playback also follows jump addresses inside a sequence line; pattern
advancement and cycle analysis retain the exact byte offset. Ten generated
mono/stereo offsets matched a classic reference player for 1,000 register
rows. Subsong inference follows those byte-offset jumps and avoids counting
overlapping bytes as separate entries; start lines remain aligned and the
result is heuristic when data and sequence bytes are shared.
Playback also follows addresses before the sequence table when they lie
inside the loaded segment. Mono and stereo examples matched the classic
reference player for another 200 register rows; the public decoder test
covers subsong selection, playback and seeking for this layout.
For RMT8, a final jump on the second channel can end after four bytes;
the player reads only the channels preceding the jump. A generated case
matched the classic reference for 100 stereo register rows, and its
public decoder test covers two cycles and seeking past the first jump.
Ten generated mono/stereo non-leading jumps subsequently matched ASAP
for 600 register rows, including jumps whose low or high target byte is `$fe`.
Another 530-row reference-player SAP comparison covered a 256-row pattern:
a track loaded before the jump resumed through an empty destination and
changed the first channel's volume at row 511.
With channels initially empty instead, the classic reference driver keeps
an initially zero track pointer. Its countdown wraps after 255 rows and it
reads track events beginning at address `$0000`. The standalone player
models zero-filled memory below the classic player's zero-page workspace
`$cb`, stopping before that workspace or the loaded module. For a module
loaded at `$0001`, its first byte supplies the second byte of the first
event; if it loads at zero, its actual data are used. The resulting muted
notes can still set AUDCTL through instrument 0. Host memory outside the
module is not defined by RMT, so this is a convention for the standalone
player and does not predict later reads into unknown memory or workspace.
A synthetic stereo loop previously diverged at frames 511 and 767 when
initially empty channels retriggered; it now matches the classic reference
for all 1,000 sampled frames.

This fixes the previously documented stereo example (seed 902103, case 104):
all 300 sampled register rows now match ASAP, including frame 261's right
AUDCTL `$ff`. The following command reproduces that specific case, which is
also checked when `RMT_ASAPSCAN` enables the optional reference suite. All
105 original cases matched 31,500 register rows; a later run of 400 cases
matched 180,000 rows. A separate 250-case speed-7 effect probe matched
62,500 rows. These check sampled registers, not arbitrary host memory,
intermediate writes, or PCM equivalence.

    ASAN_OPTIONS=detect_leaks=0 python3 tests/probe_atari8_rmt_patterns.py \
        build/rmt-regression/registers /path/to/asapscan --cases 105 --start-case 104 --frames 300 \
        --seed 902103 --tracks 8 --instruments 8 --track-jumps \
        --switch-instruments --long-pauses --multi-tables

The standalone reader also exposes bounded track slices and decodes note,
volume, pause, speed, jump and end events. It does not execute jumps or
render instruments. Duplicate and absent track pointers are supported;
malformed offsets and truncated events fail without advancing the cursor.
The row scheduler wraps a full 256-byte track's index, including when the
two bytes of an event straddle the end of the track. Synthetic fixtures
matched local ASAP over 270 frame snapshots for repeated whole-track wrap
and 129 snapshots for a note split across the boundary. The latter check
stops before subsequent bytes would select an unavailable instrument.
Both cases also match a stereo reference. Owned-stream tests check the
calculated 256-row cycle length and exact seeking across the wrap in mono
and stereo.
Playback also supports tracks with different start addresses that share a
suffix: the sequencer may read past a later track pointer and into sequence
bytes within the load segment, while the standalone track-inspection API reports bounded
slices. Synthetic stereo fixtures with sequential reading and a jump into
the shared suffix each matched 100 local ASAP register snapshots; the
optional reference suite repeats both checks.
A stereo fixture with tracks continuing into sequence data matched 300
local ASAP register snapshots; indexed reads remain bounded by the segment.
A track can also start inside or after the sequence; a separate stereo fixture
matched 300 ASAP register snapshots for the overlapping case. Standalone
inspection accepts these addresses and bounds the slice at the next track,
the segment end or 256 bytes; a preceding track is still bounded by a later
sequence. Playback can follow shared suffixes beyond these inspection bounds.
Instrument replay similarly permits its table and envelope to overlap other
instrument data, while remaining bounded by the module and the 8-bit index.
An overlapping stereo fixture matched 100 local ASAP register snapshots;
standalone inspection still exposes separately bounded instrument slices.
The replay view also permits instrument data to overlap sequence bytes,
provided they remain inside the first load segment. A synthetic stereo
fixture matched 300 register snapshots against local ASAP; this does not
establish PCM or hardware timing equivalence.
Playback also accepts an instrument beginning after the sequence's loop
within the first segment. A synthetic stereo case matched 300 ASAP register
snapshots; a public-decoder test covers playback and exact seek. Inspection
also accepts such instruments and bounds each slice at the next track,
instrument, or segment end; truncated headers remain invalid.
The test program accepts local RMT paths and walks their track events; the
three local modules above yielded 6,865 decoded events in 161 tracks.
Sequence-line access now handles 4/8 channels, empty tracks, absolute
jump addresses and a four-byte final stereo jump. Instrument lookup exposes
the encoded header and a bounded raw slice; it does not interpret envelopes
or emulate a player. Synthetic boundary tests and the same three external
files cover 72 sequence lines and 37 present instruments. Real-file
acceptance is not evidence of playback or musical correctness.
An experimental per-track row cursor follows track jumps, expands pauses,
reports speed changes and detects non-progressing command loops. It leaves
state unchanged on errors and exposes track end to its caller. Synthetic
tests cover those transitions; 10,304 rows from the three external modules
were traversed without errors. Exact event timing, cross-channel ordering,
pattern end semantics and fidelity against the original player remain to be
established; this cursor is not yet connected to audio output.

The local external ASAP converter can wrap an RMT module and its reference
player as SAP, then the Sauti SAP machine executes that external input.
The diagnostics `tests/trace_atari8_sap_memory.c` and
`tests/compare_atari8_rmt_track_ref.c` inspect explicitly supplied guest
RAM addresses; no reference player or music is bundled. For local
Chicken Valley, song 0, mono, track slots 0, 2 and 3, the byte offset after
each of the first 64 rows matches for all 192 comparisons. This probes
position progression, not note, volume, speed, sound or whole-song
behavior; it relies on the chosen driver's RAM layout and 8-frame speed.

    cc -std=c99 -Wall -Wextra -Werror -pedantic -O2 \
        src/decoders/retro/atari8/*.c tests/compare_atari8_rmt_track_ref.c \
        -o build/compare_atari8_rmt_track_ref
    # Generate REFERENCE.sap externally using asapconv -o REFERENCE.sap INPUT.rmt.
    build/compare_atari8_rmt_track_ref INPUT.rmt REFERENCE.sap 0 0x280 0x284 0x288 8 64

An experimental song-row interpreter now loads all channel tracks, follows
sequence jumps, expands track rows and handles early track end or the module
track length. It accepts a starting sequence line and reports per-channel
events and speed. This is a work in progress, not an audio player: ordering
of simultaneous speed changes and early end still needs focused reference
tests, and instruments are not executed. `tests/compare_atari8_rmt_song_ref.c`
compares active channel track addresses and offsets with a local external
player wrapped as SAP. For Chicken Valley song 0, 1,300 successive rows
(4,880 active channel positions, including the sequence loop) matched.
It does not compare note values, sound, inactive channels or subsongs.

    cc -std=c99 -Wall -Wextra -Werror -pedantic -O2 \
        src/decoders/retro/atari8/*.c tests/compare_atari8_rmt_song_ref.c \
        -o build/compare_atari8_rmt_song_ref
    build/compare_atari8_rmt_song_ref INPUT.rmt REFERENCE.sap 0x280 0x284 0x288 1300

The instrument envelope cursor validates its encoded bounds and loop,
unpacks the two volume nibbles, distortion, command, parameter, filter and
portamento, and advances one step per call. It does not execute these
effects or calculate output levels. Synthetic tests and 64 steps per each
of the 37 present instruments in the three local modules pass. External
reference comparison for Chicken Valley instrument 4 matches the first
16 post-tick envelope positions, including its final-step loop. Reference
driver addresses are diagnostic inputs and not part of the playback API.

    cc -std=c99 -Wall -Wextra -Werror -pedantic -O2 \
        src/decoders/retro/atari8/*.c tests/compare_atari8_rmt_envelope_ref.c \
        -o build/compare_atari8_rmt_envelope_ref
    build/compare_atari8_rmt_envelope_ref INPUT.rmt REFERENCE.sap 4 0x2bb 0x2bf 0x2c3 16

An experimental independent voice now converts an envelope command 1
(direct AUDF) into POKEY AUDF/AUDC values for supported distortions. The
caller supplies the effective 4-bit volume; AUDCTL, filtering, portamento,
and some commands are
explicitly unsupported. A synthetic tone drives the existing core and PCM
integrator, producing nonzero samples. On an original synthetic RMT fixture,
the first register pair matches external ASAP: `3C AF`. The following DAC
command yields `F3 FF` in the reference. Later support for this command
is described below. No claim of complete waveform fidelity follows.

    cc -std=c99 -Wall -Wextra -Werror -pedantic -O2 \
        src/decoders/retro/atari8/atari8_rmt.c \
        src/decoders/retro/atari8/atari8_rmt_voice.c \
        src/decoders/retro/atari8/atari8_pokey.c \
        src/decoders/retro/atari8/atari8_core.c \
        src/decoders/retro/atari8/atari8_pcm.c tests/test_atari8_rmt_voice.c \
        -o build/test_atari8_rmt_voice
    build/test_atari8_rmt_voice /tmp/sauti-rmt-voice-fixture.rmt
    # Optional independent development reference, not distributed:
    asapscan -d /tmp/sauti-rmt-voice-fixture.rmt

An experimental RMT PCM stream now connects song rows and envelope voices
to the shared POKEY core and integrator. It currently accepts engine
speeds 1 through 4, direct-frequency, DAC and selected approximate pure-note commands,
reporting UNSUPPORTED when
other features occur. It has no seek,
duration detection, repeat policy or public decoder registration. Synthetic
mono/stereo tests produce audio and reject an unsupported modulation command at the
tick where it is encountered. For the generated direct-frequency fixture,
the alternating AUDF/AUDC pairs `3C AF`, `64 AF`, `3C AF` match external
ASAP at the first three video frames. This is register-level evidence for
one fixture, not a full PCM fidelity or format compatibility result.

    cc -std=c99 -Wall -Wextra -Werror -pedantic -O2 \
        src/decoders/retro/atari8/atari8_rmt.c \
        src/decoders/retro/atari8/atari8_rmt_voice.c \
        src/decoders/retro/atari8/atari8_rmt_player.c \
        src/decoders/retro/atari8/atari8_pokey.c \
        src/decoders/retro/atari8/atari8_core.c \
        src/decoders/retro/atari8/atari8_pcm.c tests/test_atari8_rmt_player.c \
        -o build/test_atari8_rmt_player
    build/test_atari8_rmt_player /tmp/sauti-rmt-direct-player.rmt
    # Optional external development reference:
    asapscan -d /tmp/sauti-rmt-direct-player.rmt

Corrected track volume decoding: the two volume bits in the first event
byte are the low bits and the two bits in the second byte are the high
bits. Independent synthetic probes cover all 256 track/envelope volume
pairs against ASAP: rounded `(track * envelope + 7) / 15` matches all 256
first-frame POKEY volume nibbles. The experimental player now applies this
rule and retains track volume across rows, including volume-only track
events. This does not validate all stereo interactions or all
driver variants. Probe sources are original and generated fixtures remain
temporary; the reference executable is external.

    python3 tests/probe_atari8_rmt_volume.py /tmp/sauti-rmt-direct-player.rmt /path/to/asapscan

Instrument speed 2 is scheduled twice per video frame while row duration
remains in video frames. Synthetic PAL and NTSC tests check interval size,
envelope stepping and row progression. On a synthetic PAL module, external
ASAP reports `FASTPLAY 156`: its envelope advances on each player call and
the first row lasts eight calls at song speed 4, agreeing with this model.
This comparison uses the external player through the existing SAP machine;
it does not establish cycle-exact PCM alignment. The local ASAP version
rejects this particular short synthetic module at speeds 3 and 4; this is
not a general limitation of ASAP or of the RMT format.

    python3 tests/probe_atari8_rmt_speed.py /tmp/sauti-rmt-direct-player.rmt \
        /path/to/asapconv /path/to/asapscan --trace build/trace_atari8_sap_memory

The player now schedules instrument speeds 1..4. For PAL this corresponds
to 312, 156, 104 and 78 scanlines per call; the same number of calls is
used per video frame when counting song rows. Synthetic tests check PAL and
NTSC cycle spacing and row progression. On a separate local stereo RMT,
ASAP accepts all four speeds and its first video-frame snapshots agree with
the corresponding 1x player-call positions; converted SAP headers specify
FASTPLAY 156, 104 and 78 for 2x, 3x and 4x. This checks reference timing
and first-frame phase, not the experimental player's full 3x/4x audio or
NTSC reference timing. A separate 4x local module now opens and reaches
its first unsupported 16-bit bass effect after 481 PCM frames.

    python3 tests/probe_atari8_rmt_speed.py INPUT.rmt /path/to/asapconv \
        /path/to/asapscan --any-module --check-phase

Pure distortion A, envelope command 0, now renders notes with an original
equal-tempered calculation (A4=440 Hz, C3 as note 0, 1,789,773 Hz POKEY,
28-cycle divisor). The generated 12-note base frequencies are calculated
from the standard semitone ratio and do not reproduce a third-party table.
Signed-byte envelope note offsets are supported; results outside 0..60
produce silence. This is an
approximate tuning mode, not faithful classic RMT tuning: against local ASAP
on original synthetic fixtures, 45/61 AUDF values match, and notes 50..60
in particular differ. Other distortions, tuning tables and many pitch effects
remain unimplemented. The player is experimental and not registered publicly.

    cc -std=c99 -Wall -Wextra -Werror -pedantic -O2 \
        src/decoders/retro/atari8/atari8_rmt.c \
        src/decoders/retro/atari8/atari8_rmt_voice.c \
        tests/dump_atari8_rmt_notes.c -o build/dump_atari8_rmt_notes
    python3 tests/probe_atari8_rmt_notes.py /tmp/sauti-rmt-direct-player.rmt \
        /path/to/asapscan --sauti build/dump_atari8_rmt_notes

Commands 2 (add frequency), 3 (add to base note), 4 (accumulate frequency
shift), and 7 (set base note or volume-only DAC) are implemented for the
approximate pure-tone model. Shift affects subsequent note and DAC commands;
the direct-frequency command is unaffected.
Arithmetic follows 8-bit wrap; invalid note values silence the output. A
synthetic external-player comparison covers commands 0, 1, 2, 3, 4 and 7,
parameters 00, 01, FF and 80, over four ticks each, and four mixed-command
sequences: 112/112 AUDF/AUDC pairs match ASAP for the chosen notes. This is
not comprehensive effect or audio
fidelity validation, and the known tuning discrepancies still apply.

    cc -std=c99 -Wall -Wextra -Werror -pedantic -O2 \
        src/decoders/retro/atari8/atari8_rmt.c \
        src/decoders/retro/atari8/atari8_rmt_voice.c \
        tests/dump_atari8_rmt_command.c -o build/dump_atari8_rmt_command
    python3 tests/probe_atari8_rmt_commands.py /tmp/sauti-rmt-direct-player.rmt \
        /path/to/asapscan --sauti build/dump_atari8_rmt_command

Volume slide now operates on an 8-bit fractional track-volume accumulator
after the first envelope wrap, with the encoded minimum and track-volume
changes respected. The voice API's caller remains responsible for scaling
and slide; the experimental PCM player implements both. On original
synthetic modules, 2,400 sampled volumes across 60 slide/minimum/track/
envelope combinations match the external ASAP reference. A separate
synthetic test covers a volume-only track event during the slide. This does
not prove every combination, all driver variants, or exact timing in songs
with other unimplemented effects.

    python3 tests/probe_atari8_rmt_slide.py /tmp/sauti-rmt-direct-player.rmt \
        /path/to/asapscan --sauti build/test_atari8_rmt_player

Instrument note/frequency tables now support fixed and cumulative modes,
loop offsets and a step period of 1..64 calls. They are applied to the
approximate pure-note path; direct-frequency envelope commands bypass the
table while its cursor continues to advance. Synthetic comparison with
external ASAP covers six table configurations, six envelope commands and
12 ticks: 429/432 register pairs match. The three differences are the
already documented approximate tuning at notes 5 and 6. More combinations,
nonzero command parameters, unusual loop layouts and real-file output still
need independent validation.

    cc -std=c99 -Wall -Wextra -Werror -pedantic -O2 \
        src/decoders/retro/atari8/atari8_rmt.c \
        src/decoders/retro/atari8/atari8_rmt_voice.c \
        tests/dump_atari8_rmt_table.c -o build/dump_atari8_rmt_table
    python3 tests/probe_atari8_rmt_table.py /tmp/sauti-rmt-direct-player.rmt \
        /path/to/asapscan --first 0 --second 1 --sauti build/dump_atari8_rmt_table

Delayed automatic frequency shifting now accumulates on each instrument
tick after the configured delay; delay zero disables the automatic effect.
It combines with command 4 and other supported note commands, while direct
frequency remains unaffected. Synthetic comparisons against external ASAP
cover delays 0, 1, 2 and 4, shifts 0, +1 and -1, and five mixed commands:
174/174 AUDF/AUDC pairs match for the selected note. This does not validate
other distortions, every delay value, or complete PCM playback.

    cc -std=c99 -Wall -Wextra -Werror -pedantic -O2 \
        src/decoders/retro/atari8/atari8_rmt.c \
        src/decoders/retro/atari8/atari8_rmt_voice.c \
        tests/dump_atari8_rmt_modulation.c -o build/dump_atari8_rmt_modulation
    python3 tests/probe_atari8_rmt_modulation.py /tmp/sauti-rmt-direct-player.rmt \
        /path/to/asapscan --sauti build/dump_atari8_rmt_modulation

The three documented vibrato levels now follow periodic triangular patterns
after the same effect delay, and combine with automatic frequency shift and
the supported envelope commands. The external synthetic modulation probe
now covers 654/654 matching register pairs across delays, levels, shifts and
selected command interactions. This establishes those cases only; other
distortions, instrument speeds, full-song timing and PCM fidelity need more
testing. The tuning approximation remains unchanged.

Bass distortions C and E now have experimental independent tuning derived
from POKEY's documented poly4 periods and divider residue constraints.
They both write AUDC distortion C; their allowed divider classes and target
octaves differ. The nearest allowed frequency is calculated from equal
temperament, without copying a tracker tuning table. Bass C can be unstable
depending on POKEY phase, and the resulting tuning is not classic-RMT exact.
Hardware behavior reference: https://www.atari.org.pl/artykul/znieksztalcenie-c-w-generatorze-dzwiekowym-pokey/46

Local Chicken Valley now renders a 10-second prefix without an unsupported
feature (480,000 output frames, 479,866 nonzero); previously it stopped at
15,402 frames on bass E. A 500-video-frame register comparison against
external ASAP gives AUDF/AUDC exact matches by channel: 500/444, 500/500,
80/500, 496/500; AUDCTL 500/500. These are counts out of 500, not a claim
of audio fidelity: channel 3's approximate bass tuning and channel 1 volume
remain substantial differences, and the POKEY model itself is experimental.
The diagnostic only supports mono PAL output and keeps reference music and
executables outside the repository.

Follow-up: fixed retained fractional slide phase causing a volume-only row
to round above its newly selected track volume. A synthetic 7-to-5 volume
change with envelope 9 now matches the external reference, and the previous
2,400 synthetic slide comparisons still pass. Chicken Valley then matched
all four AUDC registers through 1,070 complete video-frame rows (21.4s):
AUDF/AUDC by channel 1070/1070, 1070/1070, 142/1070, 1062/1070; AUDCTL
1070/1070. At the next row the experimental player returns UNSUPPORTED on a
non-pure distortion. Bass and four high-note discrepancies remain; these
figures are register comparisons, not a PCM or whole-song fidelity claim.

Subsequently enabled note-based POKEY distortions 0, 2, 4 and 8, using the
same independent approximate note mapping as distortion A and the requested
AUDC waveform bits. Synthetic reference probes show that ASAP uses the
same AUDF mapping for all five distortions across the 61 measured notes;
Sauti retains the previously documented 45/61 exact matches per distortion.
Local Chicken Valley now renders 180 seconds including a loop (8,640,000
frames; 8,391,233 nonzero) without UNSUPPORTED. In 8,500 PAL video-frame
register comparisons, each AUDC and AUDCTL matches 8,500/8,500; AUDF by
channel matches 8,380, 8,428, 3,716 and 8,132 respectively. This is not
proof of waveform, full-format or general-song fidelity; the bass and tuning
differences remain significant.

    cc -std=c99 -Wall -Wextra -Werror -pedantic -O2 \
        src/decoders/retro/atari8/atari8_rmt.c \
        src/decoders/retro/atari8/atari8_rmt_voice.c \
        src/decoders/retro/atari8/atari8_rmt_player.c \
        src/decoders/retro/atari8/atari8_pokey.c \
        src/decoders/retro/atari8/atari8_core.c \
        src/decoders/retro/atari8/atari8_pcm.c tests/dump_atari8_rmt_registers.c \
        -o build/dump_atari8_rmt_registers
    python3 tests/compare_atari8_rmt_registers.py INPUT.rmt /path/to/asapscan \
        build/dump_atari8_rmt_registers 500


### Targeted CPU/POKEY trace diagnostic

Added optional machine observers (disabled by default) and standalone
`tests/trace_atari8_sapb.c`. It replays from open and records boundary
snapshots in a selected zero-based interval range, including the initial
boundary and each completed interval. Optional `--events` emits CPU
instruction-boundary snapshots and raw POKEY write attempts in execution
order, capped at 300,000 combined events per run. The final marker reports
whether the cap was reached. B/C INIT is not traced; D/S INIT is part of
playback. CPU cycles in the trace are master cycles relative to playback
open, not the CPU-only counter. No scheduler policy or mixer changed.
Register snapshots are per Sauti interval, not necessarily aligned with
ASAPSCAN video-frame dumps; compare phase and cadence before attributing
mismatches to POKEY. Reference tooling and generated traces stay local.

    cc -std=c99 -Wall -Wextra -Werror -pedantic -O2 \
        src/decoders/retro/atari8/*.c tests/trace_atari8_sapb.c \
        -o build/trace_atari8_sapb

    build/trace_atari8_sapb INPUT.sap 0 frame-restart 0 1000 > build/trace-boundary.tsv
    build/trace_atari8_sapb INPUT.sap 0 frame-restart 700 50 --events > build/trace-events.tsv

Observer regression and real reference comparison pending local execution.


### Relative phase isolation (2026-11-28)

Local 27bde1d: strict C99 trace renderer and machine observer test PASS.
Face of the Galaxy, NTSC, song 0, explicit frame-restart: all 20,718
boundary AUDF/AUDC/AUDCTL snapshots equal external ASAPSCAN -d rows.
This does not establish equal within-frame writes. A local NTSC SAP-R
derived from the same snapshots gives full-second RMS correlations
SAP-B/ASAP .963729, SAP-R/ASAP .968888, SAP-B/SAP-R .966764.
Last ten complete seconds: -.006920, -.640435, .174271 respectively.
Largest discrepancies 339--342s coincide with repeated active tone AUDF
in 41/60, 45/60, 47/60, 47/60 frames. AUDCTL is always zero.

Independent isolated-channel fixtures changing channel 2 AUDF to 12
after 60 calls yield relative phases (degrees):

| Initial AUDF | Sauti | ASAP |
|---|---:|---:|
| 12 | 0 | 0 |
| 13 | 55.38 | 27.69 |
| 14 | -83.08 | 83.08 |
| 19 | 69.23 | -96.92 |
| 31 | -96.92 | -152.31 |

Removing STIMER and explicitly holding/releasing SKCTL during INIT do
not change these relative phases. Both renderers show old 32-tick
half-period followed by new 13-tick half-period in the AUDF=31 test.
Measured ASAP effective NTSC clock depends on output rate (32/96 kHz:
1789760.614 Hz; 44.1 kHz: 1789835.950 Hz; 48 kHz: 1789633.338 Hz);
Sauti at 48 kHz: 1789773 Hz. No change to Sauti clock. Absolute PCM
phase comparisons must account for timing origin and reference rate
error. No physical-hardware correctness claim.

New diagnostic compare_atari8_phase_transition.py starts both channels
at AUDF=12, changes the second to 31 after 30 player calls, then back
after a controlled number of calls. Isolate each channel by zeroing
volume only. Measure relative phase before and after each excursion.
This removes unequal initial periods as a confounder; still not a
hardware oracle. Execution pending. No production decoder changes.


### INIT phase divergence: diagnostic results

All six frequency excursions match ASAP relative phase (rounded to
.01 degree): +55.38, +13.85, -27.69, -27.69, +83.08, +166.15.
An additional seven excursions starting at PLAYER calls 1, 2, 3, 5,
10, 20, 29 and returning at call 60 also match: -152.31, -110.77,
-166.15, -83.08, -69.23, +55.38, +138.46. Initial equal tones have
zero relative phase in both renderers.

Absolute first PLAYER entry is master cycle 29883 in both traces.
Adding 0/14/28/56/112 NOPs ahead of INIT POKEY configuration gives
Sauti relative phase -96.92/-96.92/+166.15/+166.15/+166.15 degrees;
ASAP remains -152.31 in all five variants. Sauti preserves timer state
during INIT and alignment, while upstream ASAP explicitly mutes all
channels during INIT and unmutes afterward; its mute operation disables
channel tick scheduling, then restarts ticks on unmute. See upstream
epi/asap asap.fu PlaySong and pokey.fu PokeyChannel.SetMute. This
explains the observed difference; exact local ASAP revision and
experimental startup-state comparison remain to be verified.
SAP specification mandates initial register values but does not by
itself establish a unique timer phase. Do not copy reference code or
treat its initialization policy as proof of physical hardware fidelity.
Keep existing clock, reload and production scheduler unchanged.


### Experimental post-INIT sync (renderer only)

`--sync-init-timers` (last option) requires explicit SAP-B frame-restart,
AUDCTL=0, enabled slow clock and IRQEN=0 at open. After successful INIT,
force a common first 28-cycle timer tick one master cycle after playback
origin and uniform output latch values. This is an original diagnostic
approximation of simultaneous startup, not a physical hardware model or
a port of reference code. Preserve CPU, RAM, register values and noise
state. No changes to production decoder, API, seek or defaults.
Run `tests/compare_atari8_init_sync.py --asap /path/to/asapconv` after
rebuilding the renderer to compare nine unequal-initialization cases
and six frequency excursions against baseline and ASAP. Pending local
compilation and validation; do not promote on reference agreement alone.


### Post-INIT sync outcome: reject production promotion

Local 1c81385: strict C99 renderer compilation PASS; all 15 synthetic
relative-phase comparisons match ASAP to 0.01 degree with explicit
sync, including all six previously matching excursions. Real Face of
the Galaxy SAP-B NTSC song 0, 345.730 seconds: 16,595,040 PCM frames,
20,718 calls, zero skipped deadlines, 2,221 abandoned calls unchanged.

| One-second RMS correlation | Baseline restart | Init sync |
|---|---:|---:|
| 0--345s | .963729 | .954114 |
| 300--330s | .517399 | .464727 |
| 330--345s | .138423 | -.335876 |
| 335--345s | -.006920 | -.431217 |
| 339--343s | -.229795 | -.432250 |

Reject production promotion. Keep the opt-in renderer experiment as a
diagnostic, not a physical-hardware claim. Initial timer state alone
does not resolve the real-song discrepancy. Next isolate active
equal-frequency pairs around 339--343s using actual within-frame
frequency/control write timing and channel-relative phase, not another
global reset. No production decoder changes.


### Whole-song write comparison diagnostic

Targeted frames 20341--20348 show the same direct STA register order and
values, with small differences in instruction/bus timing; equal AUDF B6
on channels 2/4 and nearby B5 on channel 3. New trace option `--writes`
uses the existing 300,000-event cap but omits instruction records.
`tests/compare_atari8_writes.py` compares full NTSC mono SAP-B traces
with external ASAPSCAN CPU traces, recognizing direct absolute STA to
D200--D20F only. It flags unequal sequences rather than silently
aligning them, and separates repeated values from changed values.
Reference timestamps are nominal STA completion (entry +4), aligned
to the nine-cycle host grid, not reference bus observations. Refresh
stalls and other store forms can affect the comparison. Pending local
execution. No production behavior changes.


### Whole-song write comparison result and timing replay

Local 6afe5c5 strict C99 trace build PASS. Face of the Galaxy: 20,718
of 20,718 frames match direct STA address/value sequences; 147,976
writes per renderer, zero unequal sequences. Changed values/strobes
25,528; nominal Sauti-minus-ASAP timing differences 0--9 master cycles.
Reference upstream ASAP handles nine refresh cycles as a scanline
event; Sauti distributes them at cycles 25,29,...,57. The timing
comparison is not a physical bus oracle. Test causality by exporting
the two audio-only schedules with compare_atari8_writes.py --replay-out
and replaying each from the same Sauti post-INIT state with the
standalone renderer --replay-writes=PATH (last option). No CPU is
executed after INIT. First require byte-identical baseline replay PCM;
then compare shifted schedule RMS. Only mono SAP-B frame-restart and
D200--D208 writes supported. No production changes; local validation
pending.


### Timing replay outcome

Local f19a177 strict C99 renderer build PASS. Original write replay is
byte-identical to ordinary playback (SHA-256
19f556b97dd4d101ec58f899f9b8834c33dd812f28359e525926bd4ba6d417a9).
Both schedules replay all 147,976 events and produce 16,595,040 frames.

| RMS correlation vs ASAP | Original | Reference timing replay |
|---|---:|---:|
| 0--345s | .963729 | .961225 |
| 270--300s | .287572 | .328608 |
| 300--330s | .517399 | .486260 |
| 330--345s | .138423 | .138425 |
| 335--345s | -.006920 | -.006968 |
| 339--343s | -.229795 | -.229860 |

Reject promotion of the timing change. The isolated timing shift does
not resolve the final passage. This is not a hardware validation of
either refresh implementation. Next compare individual audio channels
and relative phase of the equal-frequency channel 2/4 pair, without
fitting more global parameters to this single song. The new script
uses audio-only replay with other channels' AUDC volume cleared,
leaving their timer activity intact. ASAP user mute disables selected
timers, so the comparison is restricted to the observed AUDCTL=0
independent-channel profile, not linked/filter configurations.
INIT volume in Sauti is not rewritten before the first playback
writes; ignore initial second. No production changes.


### Channel isolation and volume-zero phase

Local ed2f19b: independent channel RMS correlations (seconds 1--344)
are .995560, .999046, .996633, .997540 for channels 1--4. Tail
335--344: undefined, .762013, .998283, .979337. Channel 4 minus
channel 2 phase near frame 20343 is -160.33 degrees in both engines.
Summing isolated PCM does not fix tail correlation (.011960 versus
mixed -.006920). The largest pairwise cross-energy discrepancy is
channels 2/4 (2457734.10 in PCM squared units), then 2/3 (1249353.43)
and 3/4 (765736.44). Reference-clock rescaling changes tail
correlation to .071567; insufficient to resolve the discrepancy.

Upstream ASAP pokey.fu PokeyChannel.SetAudc/Slope uses a signed
amplitude that loses its sign at volume zero. Original two-channel
NTSC fixtures with equal AUDF=12 and one channel set to AUDC=A0
temporarily show Sauti relative phase 0 degrees for all seven
mute durations (1,2,3,5,10,30,60 frames); ASAP shows 180 degrees
for 10 frames and 0 otherwise. This confirms a specific reference
phase divergence on volume-only writes, not a proof that it explains
all real-song differences or that Sauti is universally hardware-exact.
Keep oscillator phase independent of volume. Do not imitate the
reference behavior. Next validate against a separate hardware-oriented
emulator or physical POKEY, and add a native regression for phase
continuity at zero volume. No production changes.


### Native zero-volume regression

Added `test_mute_phase` to the existing POKEY unit suite. It compares a
continuously audible generator against an otherwise identical generator
temporarily set to volume zero: 8,000 combinations across PAL/NTSC,
28/114 divisors, four channels, five AUDF values, four waveform modes,
and five initial offsets and mute durations each. Check counter, output
latch, prescaler phase and restored level. This is a native invariant
test, not a hardware measurement. Production implementation unchanged.
Local strict C99 compilation and execution pending. Independent
reference remains necessary for remaining hardware-timing questions;
do not tune to ASAP's volume-zero phase inversion.


### Standard-scheduler failure recheck and forward seek

Local strict POKEY regression at 4db721f passed all 8,000 new
mute-phase combinations. All 12 legacy full-duration compatibility
rows still fail the standard PLAYER budget (machine status 4).
B: Chromatics 0 completed calls, Face 729, Get Lucky 6771,
Graphic Demo 8 6912. Face/Graphic Demo reach zero/BRK loops.
D: five self-loop waits (Lemmings, Microx 4, Cygnus Lyrae,
Star Pawns, Vaxeen 4U); three other long-running sample-related
loops (Microx 3, Photographic, Poison). No blanket watchdog increase,
no name-based hacks, and no forced standard-policy promotion.
The explicit frame-restart mode remains available; fidelity and
independent reference checks are not complete. Altirra GUI testing
was inconclusive (program error), not a hardware oracle.

Forward executable SAP seeks now clone the private decoder state
and unread PCM, rebind CPU bus and capture sink contexts, discard
only the remaining distance, and commit on success. Backward/reset
seeks still replay from the beginning. No change to scheduling,
resource limits, public adapter registration or SAP-R. Extended
PCM equality targets exercise within-buffer and forward interval
crossings. Strict regression/sanitizer execution pending.


### Bounded seek checkpoints

Local e9eb71c strict SAP-B/C/D/S regression PASS. Executable SAP
streams now cache at exact ten-second output positions reached during
read or seek. Up to 32 immutable states in a bounded circular index;
each checkpoint holds at most 65,536 unread frames. Checkpoint
allocation failure leaves playback unaffected. Choose the nearest
state at or before the target (including the current state), clone
it and replay the remaining distance. Failed seek retains the old
playback state; valid intermediate cache entries may remain. Reset
starts fresh, with the cache still available for later seeks.
Added sample-exact backward/forward/reset tests for PAL mono standard
and NTSC stereo restart, asserting actual discarded-frame counts.
No change to SAP-R, scheduler policies or seek budget. Build,
regression and sanitizer validation pending.


### Optional offline automatic scheduler selection

Local b473ecd: all seven strict C99 ASan/UBSan/leak-check test suites
PASS, including the new checkpoint regressions. Add an opt-in
`atari8_sapb_select_mode` and common `atari8_sap_stream_open_auto`.
Execute the entire declared duration without publishing PCM; retry
from INIT in restart mode only after standard playback B/D PLAYER
budget exhaustion. Never retry INIT, JAM or I/O faults. Mode remains
fixed for read/seek/reset/repeat. Absent/invalid TIME or a duration
above the supplied per-pass ceiling returns LIMIT. SAP-R does not
need scheduler selection. This intentionally trades startup cost
for deterministic PCM and compatibility; callers can use explicit
mode or cache a separately validated decision. No default change.
This validates execution, not music fidelity. Added synthetic late
failure, mode stability, missing TIME, duration ceiling and JAM tests.
Local build and real corpus validation pending.

Local 9212ffe strict synthetic SAP regression PASS. Added standalone
selector and targeted report-driven real-file check (all compatibility
rows plus four standard controls by default). No decoder changes.
Real-file results pending.

Local 626a791: targeted real-file selector test 16/16 PASS at 48 kHz,
all 12 B/D compatibility rows selected restart, four Aki controls
selected standard. No WAV files generated. This is execution-policy
validation, not independent hardware or PCM fidelity certification.
Added synthetic D auto-vs-explicit PCM/seek and common auto-open
checks for B/C/D/S/R (R bypasses the duration ceiling). Local strict
and ASan/UBSan validation pending. Automatic preflight is synchronous
and optional; unknown TIME cannot be certified by this selector.

Local 119f358 sanitizer run stopped at the common auto-open assertion:
the ownership test intentionally zeroed the input before auto-open.
Reorder tests, preserve ownership check and print type/status on failure.
No decoder changes. Rerun sanitizer test to confirm.


### SAP engineering checkpoint

Local 706e5fc strict C99 ASan/UBSan/leak-check SAP suite PASS
after correcting the destructive fixture ordering. Common auto-open
covers all five SAP types; synthetic B/D restart PCM matches explicit
mode, including reset/seek cases. The previous full seven-suite
sanitizer run at b473ecd passed; no scheduler/POKEY changes since then
other than the opt-in preflight API.

Coverage: 8,349 ASMA executable SAP subsongs executed, 8,339 at
positive declared TIME and ten at a bounded 60 seconds. All 12
previously identified compatibility rows selected restart, four
standard controls remained standard. SAP-R has separate fixture
coverage. This is an internal implementation milestone, not a
release certification or a claim of bit-exact physical POKEY.
Remaining: independent hardware/phase validation, unresolved
reference envelope differences, optional synchronous preflight cost
and unknown-duration policy, backward SAP-R replay cost, production
adapter/provenance review after the Atari8 family is complete.
The 32-entry checkpoint cache accelerates executable SAP seeking only
when a suitable cached state exists; reset remains deterministic.
No change to production registration or default scheduler.

### Register SAP-R seek checkpoints

The owning common stream now caches up to 32 ten-second SAP-R states
while reading or seeking. Each state contains the POKEY generators,
PCM integrator, register frame cursor and immutable owned-input
reference. Forward/backward seeks select the nearest valid earlier
state, then use sample-exact low-level replay; final EOF validation
is preserved. Allocation failure only disables cache acceleration.
Reset preserves cached states. Low-level SAP-R API and scheduler
policies are unchanged. Common last-seek replay diagnostic covers
all five types. Added PAL mono/NTSC stereo PCM equality, replay count,
EOF and reset tests. Strict build and sanitizer validation pending.

Local c022ba6 strict C99 and ASan/UBSan/leak-check SAP regression
PASS, including PAL/NTSC SAP-R checkpoint tests.

### Execution-only preflight acceleration

During optional automatic scheduler selection only, advance the exact
PCM sample clock and frame counter without mixing or integrating audio.
CPU, POKEY, IRQ, master cycles and watchdogs still execute normally.
INIT remains unchanged. The disposable preflight state is never used
for listening; actual playback always opens a fresh full PCM state.
Explicit playback and diagnostic NULL-sink users keep normal mixing.
Tests compare full and count-only execution for B mono/stereo PAL/NTSC,
both schedulers and four rates, including RAM, core state and clocks.
Local regression, compatibility rerun and performance measurement pending.

Local 1869417 strict SAP suite PASS; real selector recheck 16/16
PASS. Single ASUS measurement Face of the Galaxy: 10.983 s before,
8.250 s after (24.9% wall-time reduction; approximately 1.33x).

### Caller-owned scheduler decision cache

Optional common open_cached uses a process-local FIFO of 16 exact
source copies, each at most 1 MiB (16 MiB payload ceiling). Key also
includes requested song, sample rate and max_ms. No filename, weak
hash or stale persistent decisions. Only successful auto-opens are
cached. Hits skip preflight but still perform normal playback open.
SAP-R, oversized inputs, NULL cache bypass caching. No shared global
state; caller synchronizes use of a shared cache. Cache lifetime is
independent of open streams. Added standard/restart hit, PCM equality,
changed content, rate/song/limit, JAM and ownership regressions.
Strict and sanitizer validation pending. No production registration.

### Functional SAP freeze checkpoint

Local be80f83 strict C99 regression PASS and ASan/UBSan/leak-check
SAP suite PASS. Scheduler cache tests cover standard/restart hits,
exact content identity, song/rate/ceiling isolation, failure handling
and independent stream ownership. All five SAP types have common
pull playback and bounded seek checkpoints. The 16-entry cache is
optional and process-local. No claim of full hardware fidelity or
production readiness. Stop adding auxiliary SAP features for now;
focus on independent POKEY timing/phase validation, including the
known Face of the Galaxy tail discrepancy. Do not tune blindly to
ASAP or alter the default scheduler. Keep Atari8 integration deferred
until the family is ready. Real hardware or independent emulator
validation remains outstanding.

### Independent AltirraBridge STIMER experiment

Local AltirraBridge headless test (PAL): fast independent timer 1
AUDF 0/1/3/12/31/63/127/255 steady IRQ intervals 4/5/7/16/35/67/131/259
cycles; initial IRQ at period+4 (extra T+1 events for AUDF 1 and 31
in a reused timer, not explained). Changing AUDF 63 to 12 after STIMER
at delays 0/1/2 produces IRQ 20/36/52; delays 3/4/5/6 produce 71/87.
These are emulator observations, not measurements on physical POKEY.
Consistent with Avery Lee, Altirra Hardware Reference Manual,
chapter 5 timer reload timing (2024-09-21 revision, p.108).
Implement original opt-in two-stage STIMER prototype: latch reload at
T+3, apply at T+4. Default reset and playback behavior unchanged.
Tests cover all 256 fast timer 1 periods and the observed AUDF boundary
in both standards; only PAL measured against the reference so far.
Old pending IRQ/borrow cancellation, slow clocks, joined timers,
ordinary reload deadlines and repeated STIMER writes remain unverified.
Do not enable by default until independent regression evidence exists.
Local strict test pending.

Local 0443673 strict POKEY suite PASS. AltirraBridge PAL slow timer 1
steady periods match (AUDF+1)*divider for both 28 and 114 divisors,
AUDF 0/1/3/12. Relative to a preceding IRQ, with AUDF=3, STIMER at
D=0..5 yields first IRQ 4*divider-D; at D=divider-5..divider it
yields 5*divider-D. This demonstrates preserved slow divider phase
relative to observed IRQ, but does not establish the precise edge
ordering or propagation delay. Added external probe to narrow the
boundary and measure joined high-timer intervals for both pairs.
Run with external SDK; no production changes. Probe execution pending.

Local 3c677f3 external PAL probe: 16/16 joined high-timer steady
periods match, both pairs, fast N=0/1/64/255/256/320 and slow N=3.
N=0 fast has a transient first sequence 3/8/7/7; no claim that
initial pipeline is exact. Slow STIMER sweep: last delay giving
4*divider-delay is divider-8 (20/106); at divider-7 first IRQ jumps
by one full divider. This is consistent with separate slow-clock
pulse and IRQ timing rather than an immediate IRQ. Reference manual
chapter 5 describes slow clock initialization and low/high timer
underflow offset. Existing experimental STIMER model has not been
shown to reproduce these boundaries. Add external --phase probe
for SKCTL release and paired IRQ lag. No production changes.

Local 6b63417 external PAL phase probe: SKCTL release unlinked
IRQST first values 25/53/109 (div28), 84/198/426 (div114), AUDF
0/1/3. Published hardware manual gives 24/83 for AUDF0, one cycle
less than bridge observations. Linked low/high IRQ separation is
3 cycles across all 12 measured configurations (both slow divisors
and fast, N=0/1/3/64). Experimental model only: shift effective slow
counter tick by three cycles relative to polynomial clock, delay low
or unlinked IRQ observation three additional cycles and linked high
IRQ six. These are phenomenological offsets, not a validated silicon
pipeline. STIMER sweep should preserve divider phase and reproduce
observed boundary; test all offsets for both divisors. Audio waveform
edge timing, pending borrow cancellation, IRQEN propagation and mode
transitions remain unverified. Default playback remains unchanged.
Local strict regression pending.

Local e26303b strict POKEY suite PASS, including experimental STIMER
and slow IRQ phase regressions. Add renderer-only --experimental-timing
option (last argument) and internal open_model to enable the prototype
before INIT on every active chip. All existing open_mode callers still
use legacy timing. Reject combinations with write replay, post-INIT
sync or midstream scheduler switch. First real-song A/B validation
pending; no change to public adapter, preflight or default playback.
Comparison against ASAP is a diagnostic, not an independent audio
oracle. AltirraBridge IRQ agreement does not certify waveform phase.

Local b6a4150 experimental timing render Face of the Galaxy: full
16,595,040 PCM frames, 20,718 calls, 2,221 abandoned, zero skipped,
same execution counts as legacy. One-second RMS correlations versus
ASAP (legacy -> experimental): full .963729 -> .968432; 300--329
.517399 -> .527828; 330--344 .138423 -> .176863; 335--344
-.006920 -> .083959; 339--342 -.229795 -> -.229797. Modest envelope
agreement improvement, critical tail discrepancy unresolved. Not a
waveform or hardware fidelity measurement. Retain experimental flag;
no default promotion. Next gate: compatibility on remaining B/D
restart rows and independent audio-phase evidence.

Local 1c62f02: all 16 A/B rows rendered to exact expected shape.
Full RMS correlation versus ASAP increased in eight and decreased in
eight. Major regressions: Get Lucky .968244 -> .854955; Microx song 3
.273549 -> -.261892. Lemmings tail .937084 -> .709034, Star Pawns tail
.839705 -> .616016. Face full .963729 -> .968432. No default promotion.
Separate the two experimental components into independent diagnostic
flags; combined flag preserves previous behavior. Add --split and
repeatable --only to comparison script for targeted ablation. This
separates hypotheses, not a search for a song-specific workaround.
Strict POKEY test and render comparison pending. No default change.

Local 97c1b0d split test 4/4 rendered. STIMER-only metrics identical
(to reported precision) to legacy for Face, Get Lucky, Microx 3/4;
slow-IRQ-only metrics identical to combined. Regressions therefore
isolated to the slow-timing experiment in this sample, not proof of
sample-exact STIMER equivalence. Add bounded trace comparison of
legacy vs slow-timing for Get Lucky and Microx 3: CPU/clock boundaries,
register snapshots, pending IRQ, waveform latches, write sequence and
timestamps. Capped trace explicitly reported. No decoder changes.
Local trace run pending.

Local 5c7b119 trace comparison, first 500 intervals (501 boundaries):
Get Lucky 9,229 and Microx song 3 73,836 playback POKEY writes,
all address/value/timestamp sequences identical, neither trace capped.
CPU/clock, register and pending IRQ boundary snapshots identical.
Waveform latch divergence first at boundary 1 and 162 respectively.
This localizes the observed early divergence to audio generator state,
not proof of identical CPU execution over the entire songs. IRQ
measurements alone cannot determine the waveform phase. Keep both
experimental timing flags opt-in; obtain independent recorded PCM
or direct waveform state before further changing the phase model.

Independent full AltirraSDL headless AUDIO_RECORD (NTSC, 44.1 kHz,
16-bit mono) succeeded. Equal AUDF=12, pure tone, volume=3, common
STIMER, then volume-only channel isolation: mixed RMS divided by
sum of individual RMS values CH1+2 .999769, CH1+3 0, CH2+4 0,
CH3+4 .999771. Confirms modeled relative channel polarity under this
configuration, not absolute phase or waveform fidelity in all modes.
Add external probe of phase preservation through temporary volume zero
for same-polarity and opposite-polarity pairs (1/2, 2/4), exact NTSC
mute intervals 1/2/3/5/10/30/60 frames. Separate recordings, middle
half RMS, normalized to single-channel control. Local probe pending.
No production changes.

Local 7d8c05f independent mute phase probe: all 14 cases preserve
relative phase after volume zero and restoration; same-polarity ratio
.999745--.999808, opposite-polarity ratio zero. No 180-degree flip
at 10 frames (unlike earlier ASAP experiment). This agrees with
Sauti for the tested modes, not a certification of general fidelity.
Add AUDF reload boundary PCM probe and matching native digital phase
probe. Temporary AUDF 12->25->12 should either introduce a half-
period phase inversion or leave phase unchanged, depending on reload
capture timing. Compare observed cancellation/addition, not absolute
PCM RMS between models. NTSC SKCTL reset/STIMER setup, 16 delays
350--365. Local comparison pending. No decoder changes.

Local 6da4c92 NTSC PCM phase probe: temporary CH2 AUDF 12->25->12
changes the final phase when written through cycle 361 inclusive,
not from 362 onward. Native legacy/STIMER-only threshold is 355;
slow IRQ/combined threshold is 358. Thus 7- or 4-cycle disagreement
in effective capture boundary, not necessarily waveform edge delay.
Do not shift all counter/IRQ timing to fit this single experiment.
Add --audf-reload direct CH2 IRQ probe around independently measured
first IRQ, both slow dividers and AUDF 3/12. First and next IRQ gap
separate reload capture from waveform phase; no PCM or source import.
Local run pending. Production behavior unchanged.

Local 2120a16 CH2 NTSC IRQ probe: all 44 offsets across div28/114,
AUDF 3/12 have unchanged first IRQ (109/361/426/1452). Next gap
is twice the original period through IRQ-2 inclusive, unchanged
from IRQ-1 onward. Experimental slow event currently precedes IRQ
by three cycles: capture AUDF two cycles after that event, with
provisional reload safe before the next slow tick. Apply only to
unlinked slow timers outside two-tone; cancel pending reload on
timer restart, SKCTL initialization, async reset or STIMER apply.
No change to default timing, IRQ event or waveform edge. Native
regression tests cover the 44 measured combinations plus PAL model
predictions (88 cases). Strict tests pending. Earlier IRQ-disabled
PCM phase threshold 362 differs from IRQ-enabled reload threshold
360; do not treat both observations as a single confirmed edge.

Local 6b75e5c strict POKEY suite PASS, including all 88 slow
AUDF capture regressions. Native phase threshold now 360 for
slow/combined, legacy/STIMER-only 355. Matches IRQ-enabled Altirra
reload threshold but not earlier IRQ-disabled PCM threshold 362.
Add --irq-compare: identical PCM procedure with IRQEN=0 and IRQEN=2,
delays 356--364, same register setup and cycle-step chunk sizes.
This tests whether IRQ configuration explains the discrepancy; no
assumption that it does. No production changes. Local run pending.

Local 5b8ab06 NTSC PCM IRQEN A/B: all 18 observations agree with
threshold 362 when IRQEN=0 and 360 when IRQEN=2. The only changed
configuration is enabling CH2 IRQ. Ratios below the threshold are
zero and at/above it approximately one. The current experimental
native threshold 360 matches the IRQ-enabled reference and its
period probe. The IRQ-disabled reference differs by two cycles.
No evidence from physical POKEY establishes that this dependence
is a silicon property; an emulator implementation difference remains
possible. Do not introduce IRQEN-dependent audio timing solely to
match Altirra. Retain both timing flags as opt-in. Re-run the
full-duration 16-row comparison after the delayed AUDF capture
change, before considering further changes. Default decoder unchanged.

### SAP timing research checkpoint

Local d020834 full-duration comparison: 16/16 successful renders
with exact PCM shape (12 compatibility subsongs, four standard
controls). Combined timing versus legacy: seven full-track RMS
correlations improved and nine decreased relative to ASAP. Major
unresolved differences include Get Lucky (.968244 -> .854955),
Microx song 3 (.273549 -> -.303391), and Face of the Galaxy
(.963729 -> .954244; tail -.006920 -> .083959). ASAP correlation
is not hardware fidelity; independent Altirra PCM probes support
relative channel polarity and mute-phase preservation in Sauti,
but AUDF timing differs depending on IRQEN in Altirra. No physical
POKEY verification. Keep legacy production default; retain optional
STIMER and slow timing experiments and all diagnostic probes.
Stop the current timing investigation at this checkpoint rather
than tuning to individual tracks. Functional SAP B/C/D/S/R scope
remains complete within documented limits; full final strict and
sanitizer regression on current revision still pending. Do not
claim cycle-exact POKEY or sample-exact audio. No MaktabaSauti
integration or merge of the Atari8 family at this checkpoint.

### Experimental RMT sequence-cycle analysis — 2026-11-29

The bounded cycle analyzer detects repeats of the row-scheduler state,
including canonicalized sequence jumps, per-track cursors and song tempo.
It reports intro/loop rows and instrument ticks, with a caller-supplied row
limit; malformed non-advancing jumps are errors. No audio is rendered and
no PCM, envelope-state, tail, or audible-loop equivalence is claimed. The
reported cycle is a valid scheduler repeat and is not necessarily the
earliest musically equivalent repeat. Three local reference modules yielded
loops of 8,704, 24,320 and 12,672 instrument ticks respectively. This is
internal analysis and also supplies the opt-in stream boundary below.

    cc -std=c99 -Wall -Wextra -Werror -pedantic -O2 \
        src/decoders/retro/atari8/atari8_rmt.c \
        src/decoders/retro/atari8/atari8_rmt_cycle.c \
        tests/test_atari8_rmt_cycle.c -o build/test_atari8_rmt_cycle
    build/test_atari8_rmt_cycle

### Caller-provided RMT tuning

The internal player accepts optional, caller-supplied raw AUDF tables for
notes 0–60: pure, bass C, bass E and linked bass 16-bit. Each table can be
provided independently; missing tables use the existing approximation.
The stream copies the data at frame zero and invalidates seek checkpoints
when tuning changes. Tests exercise every note, portamento interaction,
copy ownership and sample-exact seeks. No original player or frequency
table is distributed. Other differences between tracker drivers are not
covered, so supplying tuning alone does not prove full fidelity.
MaktabaSauti options `rmt.tuning.pure`, `rmt.tuning.bass_c`
and `rmt.tuning.bass_e` each accept exactly 122 hexadecimal characters:
61 AUDF bytes in ascending note order, no separators. `rmt.tuning.bass16`
accepts exactly 244 hex characters, 61 little-endian AUDF16 pairs (for
example `3412` encodes 0x1234). Any subset may be supplied; malformed
options are rejected. Tests cover every table, byte order, PCM effects,
ownership and seek through the adapter.

The optional `rmt.tuning.dispatch` supplies eight hexadecimal bytes (16
characters), ordered by tracker distortion 0, 2, 4, 6, 8, A, C, E. Each
byte's high nibble selects frequency: 0 = pure, 1 = bass C, 2 = bass E,
3 = linked bass with C fallback, 4 = linked bass with pure fallback. The low nibble selects the POKEY AUDC
high nibble. For example `0002043c080a0a2c` changes distortion C to
pure frequency and AUDC A while preserving the default mappings elsewhere.
This is an explicit caller choice, not automatic extraction of a driver.
Tests compare all 8×8 mappings across channels, commands and portamento,
and verify the C-to-A example through the host; default register comparisons
for direct bass and out-of-range notes remain unchanged.

Additional independently optional `rmt.tuning.dist0`, `dist2`, `dist4`,
`dist6`, `dist8`, `dista`, `distc`, `diste` options each contain 61 raw
AUDF bytes (122 hex characters) and override the shared 8-bit table for
that tracker distortion. `rmt.tuning.silent8` supplies eight raw silent
note dividers (16 hex characters). `rmt.tuning.silent16` contains a mask
byte followed by eight little-endian 16-bit silent dividers (34 characters);
each mask bit retains the linked pair for the corresponding distortion on
an out-of-range note. A zero effective volume disables linked mode.
`rmt.tuning.fastclock` accepts one hexadecimal byte whose bits correspond
to distortions 0, 2, 4, 6, 8, A, C and E. For an audible selected distortion
on POKEY channel 1 or 3, it enables that channel's fast clock; other
channels and zero-volume notes do not enable it. The measured-driver probe
exports this mask as part of its options. For one local mono module, its
modified driver uses fast clock on distortion 6: the measured profile then
matched all nine registers for 3,000 sampled frames, including AUDCTL.
For drivers that use other low-channel AUDCTL combinations,
`rmt.tuning.audctl0` and `rmt.tuning.audctl2` each accept eight hex bytes,
one per distortion, ORed into the chip's AUDCTL for an audible voice on
channel 1 or 3 respectively. `rmt.tuning.odd0` through `odde` (using the
same names as `dist0` through `diste`, with `odd` in place of `dist`) supply
separate 61-byte tables for channels 2 and 4. Per-distortion odd tables take
priority over the corresponding shared table on those channels. These
settings can be exported by the probe. Isolated synthetic notes for all four
channels matched a local modified driver using AUDCTL $d0/$a8 and different
odd-channel tables for 200 sampled rows each. Interactions between several
voices and out-of-range note dividers remain driver-dependent; `--strict`
verifies only the target playback sampled by the probe.
`rmt.tuning.low_unmodulated` accepts a one-byte distortion mask for drivers
whose low channels ignore direct-frequency, shift, vibrato and portamento
modulation for selected distortions. The probe checks three commands on a
generated note and exports a candidate mask when they match the base note.
Against one modified local driver, isolated combinations of three distortions,
eight commands and four channels matched over eight ticks each. In a separate
200-case multivoice test with filters and commands, 90 cases still differed;
filter and voice arbitration initially remained incomplete.
`rmt.tuning.filter_odd` specifies distortions that use the odd-channel table
and suppress the low-channel special mode while filtering is active.
`rmt.filter_voice=preserve` retains the borrowed filter channel's AUDC; the
default `mute` retains classic behavior. With both options, those 200 cases
matched the local driver for 30,000 sampled register rows; another seed
matched 40,000 rows over 200 cases. The tuning probe
can infer `filter_odd` from its isolated note check and accepts
`--preserve-filter-voice`; it exports both settings as decoder options.
Use `--profile-output` to save a temporary RMTT4 diagnostic profile for
`tests/probe_atari8_rmt_variant_filters.py`. These samples do not establish
agreement for every filter interaction or PCM phase.
For this low-channel convention, frequency-table mode uses the original
track note after checking the note modified by the envelope command. An
out-of-range modified note remains silent, and a following direct command
can return to the original track note. A focused voice regression checks
both transitions. The filter probe's `--wide` also varies note, table,
volume slide, vibrato and command parameters. When effective volume is zero,
the low-channel convention falls back to the odd-channel divider table.
Ten generated wide cases matched 1,500 sampled rows after these corrections;
the next case exposed a driver convention for a direct command after an
out-of-range note. `rmt.tuning.low_invalid_direct` accepts a mask byte and
eight divider bytes (18 hexadecimal characters) for this low-channel
convention; it applies only to distortions also selected by
`rmt.tuning.low_unmodulated`. The probe samples two invalid notes and exports a candidate only
when they produce the same audible divider and AUDCTL. With that profile,
two wide multivoice runs matched 35,000 sampled rows across 200 cases. The
measurement still does not establish behavior for every instrument state.
In this convention, a low-channel portamento command initializes its target
from the odd-channel divider table, even though its current output uses the
special low-channel table. This matters when a later instrument uses the
retained portamento state. A generated instrument transition now matches 150
sampled rows from the local driver; the voice regression checks the retained
target directly. The optional filter probe supports `--commands` for all
eight commands and `--start-case` to reproduce a particular generated case.
When a preceding command changes the instrument note in frequency-table
mode, the portamento target uses that changed note even though the special
low-channel divider still uses the original track note. A third seed found
one differing case among 500 before this correction; all 100,000 sampled
register rows matched afterward. A previous 200-case seed also still matched.
In a 200-case wide command sweep, the first observed register difference
remained in 30 cases after this change, down from 32. In this driver a muted
out-of-range note still writes the portamento divider; modeling that reduced
the same sweep to four differing cases. The remaining cases used portamento
targets read beyond the ordinary note table. Optional `rmt.tuning.overflow0`
through `rmt.tuning.overflowe` provide 195 hexadecimal bytes for tracker
notes 61–255, ordered by note; each suffix is an even distortion code.
These overrides apply to frequency-table portamento and take precedence over
the built-in standard-driver memory-layout model. `--measure-overflow`
samples those targets from a supplied local SAP and exports decoder options.
The diagnostic test utility accepts RMTT5 as well as older RMTT3 and RMTT4
profiles. Results can depend on player memory and instrument state,
so sampled tables should only be used with the corresponding driver.
With a measured profile, the original 200-case sweep matched 30,000 sampled
register rows, and another seed matched 40,000 rows over 200 cases. This does
not establish compatibility with every driver or every playback state.
Another seed matched 300,000 rows across 1,000 cases. The filter probe also
accepts `--wide --commands --full-range`, varying selected instrument
parameters over all byte values; 500 such cases matched 100,000 rows. A
separate classic stereo probe matched 80,000 rows over 400 cases with
instrument switches and expanded tables. These are register snapshots,
not evidence of cycle-exact output or compatibility with other players.
The mono filter probe also accepts `--tables` to generate two multi-entry
tables with independent loops. Combined with `--wide`, `--commands` and
`--full-range`, 500 cases matched 100,000 sampled rows for the same modified
player. This does not cover every table length or player layout.
The probe's `--instrument-audctl` additionally varies instrument AUDCTL and
two-tone settings. With the same modified player and the measured profile,
seed 881422, case 0 differs at frame 0 when AUDCTL already enables a filter:
the reference writes AUDF1 234 and AUDCTL 215, while Sauti previously wrote
0 and 135. The measured profile now models the different divider used by the
voice and the filter when no second filter is active. The original case now
matches for 200 sampled rows. Across two generated runs, differing cases fell
from 43 to 34 out of 100 and from 106 to 84 out of 300, with no newly
differing cases in those runs. Other manual AUDCTL interactions remain
unresolved; these comparisons do not establish full player compatibility.
The analogous pre-enabled second filter now allows the third channel's
special divider when the first filter is inactive. In the same two runs,
the numbers of differing cases fell further from 34 to 27 and from 84 to 65;
neither run gained a newly differing case. Mono and stereo tests cover both
the second filter alone and simultaneous first/second filters.
When instruments already set both filter bits, the first low channel can
still use its special divider even with the second filter active. Modeling
this reduced differing cases in those runs from 27 to 19 and from 65 to 55,
again without newly differing cases in these samples. Other combinations
remain unresolved.
For this player, an audible third-channel voice using its low-channel
convention also retains its own divider when both filter bits are pre-enabled;
a muted voice still receives the first filter divider. Modeling that case
reduced differing cases in the same two runs from 19 to 3 and from 55 to 8,
with no newly differing cases in these samples. The remaining cases need
separate analysis; the comparison is limited to this measured driver.
The third channel can likewise retain its divider when only the first
filter is pre-enabled, provided the second filter is not active. The same
two comparisons then had two differing cases each, down from three and
eight, with no newly differing cases in these samples. Other manual AUDCTL
interactions remain unresolved.
When only the already enabled second filter is active, an unfiltered first
voice can also retain its low-channel divider. With this adjustment both
prior AUDCTL sweeps match all 400 cases and 80,000 sampled rows. A third
seed matched another 400 cases and 80,000 rows. These remain comparisons of
one measured player at frame boundaries, not complete RMT or PCM coverage.
The probe also supports `--all-distortions` with `--commands`; 400 cases
covering all eight distortion codes matched 80,000 sampled rows for that
player. The tuning measurement now also checks low-channel modulation for
drivers using a fast 8-bit clock. For one local fast-clock player this
infers distortion 6 as unmodulated, and a generated case that previously
differed at frame 8 matches for 200 sampled rows. Its real target matches
3,000 rows with the measured profile. Other generated filter combinations
for this player still differ, so this inference does not imply full driver
compatibility. A later correction applies the retained low-channel divider
only when `rmt.filter_voice=preserve`: the default mute mode must let the
filter overwrite and mute that voice. In a 100-case fast-clock sweep this
removed the previously observed difference and all rows matched; on a
second 100-case seed, differing cases decreased from 15 to 4, with no newly
differing cases. Reference SAPs and measured profiles are not bundled.
Measuring that player's out-of-range portamento table with
`--measure-overflow` also removed the four remaining differences in the
second 100-case sweep. A further 400 cases with all eight distortions,
manual AUDCTL and multi-entry tables matched 80,000 sampled register rows.
Those measurements remain specific to the supplied player and memory layout.
Another seed matched 1,000 cases across 300,000 sampled rows with the same
profile and options. This is a wider register comparison of that player,
not verification of PCM fidelity or arbitrary embedded player variants.

For drivers with different joined-channel tuning per distortion, the
independent options `rmt.tuning.dist16_0`, `dist16_2`, `dist16_4`,
`dist16_6`, `dist16_8`, `dist16_a`, `dist16_c`, and `dist16_e` each
contain 61 little-endian AUDF16 values (244 hex characters). The full
`rmt.tuning.` prefix applies to every name. A supplied per-distortion
table overrides `bass16` only for that distortion; otherwise the shared
table or built-in approximation is used. This allows describing such
drivers but does not automatically identify or extract their tables.
The local behavioral probe now measures a separate 16-bit table for every
distortion observed to use a linked pair, including drivers that do not
link distortion 6. Its temporary RMTT4 diagnostic container carries those
tables and is not a public or persistent file format. Synthetic tests cover
linked-table precedence and truncated input. For the previously sampled
5,800 video frames, the standard local SAP still matches 18/18 sampled
registers throughout; the modified SAP still matches 15/18 throughout,
with the other three divergent. These samples do not establish PCM or
intermediate register timing equivalence.

An optional behavioral diagnostic measures tables from a locally supplied
SAP by replacing its RMT segment with generated fixtures, then compares the
matching external RMT without retaining measured data in the repository.
For one local 4x stereo `Why Do You Dance With Me-132` pair, all 18 register
bytes matched for 300/300 video frames after applying the measured tables;
over 5,800 video frames, 12 of 18 bytes matched on every frame. The remaining
differences include volume and one low-frequency channel. This is not a PCM
or hardware-fidelity claim, and these measured values may be unsuitable for
other drivers. The diagnostic runs the supplied SAP in an emulator, never
executes it on the host, and stores its temporary artifacts outside the repo.

    python3 tests/probe_atari8_rmt_driver_tuning.py STEREO_FIXTURE.rmt \
        REFERENCE.sap TARGET.rmt /path/to/asapscan build/dump_atari8_rmt_registers \
        --frames 5800 --examples 1

With `--options-json /path/to/options.json`, the diagnostic exports the
measured dispatch, per-distortion tables, silent-note behavior and selected
replay conventions as a JSON object mapping public MaktabaSauti option keys
to values. Callers can pass those pairs as `maktabasauti_option_t` entries.
The output is written only after comparison completes; `--strict` requires
every sampled register to match. It is an opt-in export, not automatic driver
identification or a TUN segment decoder. For one local stereo module with a
modified driver, its default profile differed while the measured profile
matched all 18 registers for 1,000 sampled frames. The exported options also
reproduced 2,048 stereo PCM frames from that profile through the public
adapter. No reference song, player or measured options are bundled.
The diagnostic accepts both generated mono and stereo fixtures. Pass
`--fastplay N` when the reference SAP uses an explicit call interval; the
target comparison then uses that interval and exported options include
`rmt.fastplay`. A local mono RMT using a modified player differed in all
four frequency registers with the default profile, but its measured profile
matched all nine registers for 5,000 sampled frames. The optional ASAP suite
also exercises measurement and option export against a generated mono SAP.

### RMT volume-slide phase correction

Volume-only track events now retain a separate fractional slide phase;
the phase stops advancing when the slide reaches its minimum. A new note
resets it. Synthetic comparisons against two local 4x SAP drivers matched
6,000/6,000 instrument-tick volumes in the phase model and 1,152/1,152
stereo values around volume-only events; 2,400 existing standard-driver
slide values also remain exact. On the measured custom-driver example above,
15 of 18 POKEY bytes now match all 5,800 compared video frames, versus 12
before this correction; three bytes still differ, so this is not full-song
or PCM fidelity. All reference songs, players and measured tables remain
external.

Three independently selectable conventions cover additional patched-player
behavior. `rmt.linked_voice=hold` suspends the instrument state and slide of
a voice while a joined bass borrows its channel; `continue` is the classic
default. `rmt.linked_dac=mute` mutes a borrowed volume-only channel, while
the default `preserve` leaves it audible. Track events still apply, and a
previously selected instrument AUDCTL is retained. The borrowed voice's
two-tone commands do not execute while it is suspended. These options do not
identify a player or derive its tuning from an RMT v1 module.
`rmt.linked_filter=linked` gives a joined bass priority over an automatic
filter in a conflict; the classic default `filter` gives the filter priority.

Against a local modified 4x SAP player, generated 200-case stereo matrices
matched 16,000 sampled channel-volume values per run at speeds 1x–4x,
including both POKEY pairs, various slide rates, volumes and borrow lengths.
Additional matrices covered delayed borrowing, retriggers, alternating
envelope volume/frequency, AUDCTL and two-tone commands, and DAC muting.
Filter/linked-bass conflicts were also checked on both POKEY pairs with the
modified driver; this does not establish all multi-filter combinations.
The classic profile was independently checked against a standard driver.
At 43b7cb7, the delayed-borrow matrix was repeated with ASan/UBSan for
retriggered lower voices with alternating envelopes, simultaneous filters,
volume-only output, and two-tone commands. Each of the four matrices
matched 16,000 sampled volume values; the two-tone matrix also checked
SKCTL. The retrigger case is included in the optional reference regression.
For the local `Why Do You Dance With Me-132` pair, applying the hold mode
along with behaviorally measured tuning improved sampled agreement from
15/18 to 18/18 registers for all 5,800 video frames; 1,120 previous
differences in the right low-frequency register and 720 combined volume
differences disappeared. This is one local module and one sampled boundary
per video frame, not PCM or general-driver equivalence. Generated reference
fixtures and external players remain outside the repository. The optional
`RMT_MODERN_REFERENCE_SAP` regression includes linked-voice matrices.
At 2510bbc, repeating the modified-player comparison with measured tuning,
`--command7-audctl` and `--hold-linked-voice` matched all 18 registers for
15,000 sampled video frames. `--strict` makes a measured-profile mismatch
fail the comparison command; this result remains specific to that driver
and module, and does not establish intermediate timing or PCM equivalence.

For that modified driver, an independent generated probe also measured all
256 track/envelope volume pairs on each of the eight channels, with the
other stereo side set to zero. All 2,048 values matched rounded product/15.
Thus the outstanding differences are not explained by a different static
volume multiplication table or selection of the other stereo side. The
diagnostic accepts `--channel 0..7` and `--opposite-envelope 0..15` to
repeat this experiment; it does not establish other effect behavior.
Longer stereo slide probes with changing envelope values, five different
minimum volumes, volume-only events and note retriggers matched 172,800
sampled channel values against the same modified driver. The diagnostic
accepts `--frames`, `--envelope`, `--second-envelope`, `--minimum` and
`--retrigger` to reproduce these cases. This narrows the cause of the
remaining real-song differences but does not identify it.

For the same RMT paired with its standard-driver SAP instead of the patched
`-132` variant, behaviorally measured tables yield 5,800/5,800 exact values
for each of the 18 POKEY bytes sampled at video-frame boundaries. This is
one module and one sampled boundary per four player calls; it does not prove
intermediate register timing, PCM equivalence or general RMT compatibility.

    python3 tests/probe_atari8_rmt_volume_rebase.py REFERENCE_4X.sap /path/to/asapscan
    python3 tests/probe_atari8_rmt_stereo_slide_change.py REFERENCE_4X.sap \
        /path/to/asapscan build/dump_atari8_rmt_registers

### Experimental RMT out-of-range notes — 2026-11-29

Notes beyond the playable range remain silent but now follow the 8-bit
divider/modulation path, including the distinct bass 6/C silent divider,
frequency shifts, vibrato and portamento. Vibrato is also applied when
portamento supplies the divider for ordinary valid notes. Generated
fixtures covering four channels, five distortions, portamento on/off and
three modulation configurations matched all nine ASAP registers in
480/480 rows. This does not establish every table or effect interaction.

    python3 tests/probe_atari8_rmt_outnote.py /tmp/sauti-rmt-direct-player.rmt \
        /path/to/asapscan build/dump_atari8_rmt_registers

### Experimental RMT direct-frequency bass — 2026-11-29

Direct-frequency commands now accept bass distortions 6, C and E in their
8-bit paths: AUDF is the encoded parameter and AUDC uses waveform C. The
already supported linked 16-bit path for distortion 6 instead ignores the
parameter and retains approximate note-derived tuning. Forty generated
8-bit cases (four parameter values across eligible channels and bass
distortions) matched all ASAP registers over four frames each, 160/160
rows. The linked path remains approximate and was excluded from that exact
comparison; broader effect interactions still need validation.

    python3 tests/probe_atari8_rmt_direct_bass.py /tmp/sauti-rmt-direct-player.rmt \
        /path/to/asapscan build/dump_atari8_rmt_registers

### Experimental RMT owned stream — 2026-11-29

An internal pull stream now owns its input, reads arbitrary frame counts,
and performs sample-exact seek by replay. Failed seek is transactional;
read errors return the valid PCM prefix. Tests compare chunked and whole
reads and forward/backward seeks in mono and stereo, verify independent
source ownership, and exercise a late malformed track. The stream retains
up to 16 optional checkpoints at ten-second intervals; seeking replays from
the closest earlier checkpoint or state and remains transactional on error.
Long seeks also record checkpoints along the replayed path. A later backward
seek can reuse them; valid intermediate checkpoints may remain after a failed
seek, while the playback position and state remain unchanged.
Synthetic 20-second mono/stereo tests verify exact samples after seeks and
that seeking to ten seconds plus 17 frames discards only 17 frames. Cache
allocation failure falls back to replay. An optional cycle limit supports
intro plus a chosen number of scheduler loops and EOF at the corresponding
sample boundary; the default remains unbounded. This does not reset the
synthesizer between loops or include an audio tail, and does not establish
waveform repetition. Tests cover PAL/NTSC, mono/stereo, engine speeds 1–4,
EOF, seek and removing the limit. The stream is now exposed through the
experimental MaktabaSauti codec described below; RMT compatibility remains
incomplete.
The stream also accepts caller-supplied allocation callbacks for its input,
state and optional checkpoints; tests cover allocation failure and matching
deallocation. This prepares it for the MaktabaSauti host allocator contract.

An experimental native MaktabaSauti codec descriptor now wraps this stream,
using the host allocator and propagating playback errors rather than turning
them into EOF. It opens RMT4/RMT8 v1 and the documented draft v2 subset at 48 kHz PAL by default, defaults to one detected
sequencer cycle, and leaves length unknown when the bounded analysis cannot
establish a cycle. Standalone tests exercise mono/stereo, ownership, seek,
EOF and a late unsupported instrument. A separate test now registers this
descriptor in a custom registry and exercises the real MaktabaSauti host,
including mono/stereo S16-to-float conversion, position, EOF, sticky errors,
reset and a counted custom allocator. A failed seek leaves the RMT player's
position intact, but the public decoder keeps a seek error sticky until a
successful seek or reset, as required by the MaktabaSauti API. A host test
checks recovery at the previous position and sample-identical output. The descriptor is now included in the
default MaktabaSauti registry with the EXPERIMENTAL flag; fidelity and RMT
feature coverage remain incomplete. Options include `sample_rate` (or
`rmt.sample_rate`) 8000–192000, `rmt.clock` = `pal`/`ntsc`, `rmt.start_line`
0–255, and `rmt.loops` 0–1000000 or `infinite`. The common `sample_rate`
overrides `rmt.sample_rate`; `rmt.loops` overrides common `loop=on/off`.

For multiple v1 modules packed into one XEX segment, use
`rmt.module_range=HHHH-HHHH` with inclusive absolute hexadecimal addresses
from the original driver. For example, `AA66-AB96` selects the second
module in Dimos Quest Ingame. Selecting a smaller range requires v1 for
both the outer and selected modules and rejects trailing data. A range
matching the complete music segment also accepts v0 and supported v2 files.
It preserves optional v0/v1 names and v2 RMX1 metadata. Normal metadata validation applies.
The caller supplies the boundaries and the usual subsong options apply
inside the selected range. Without this option the entire input is used.

One loop is the default. Explicitly requested finite loop counts fail if
bounded cycle analysis cannot establish a limit; the default instead leaves
the length unknown when analysis encounters a later invalid sequence or an
unsupported feature, allowing any playable prefix to be read before the
decoder reports the error. A scheduler cycle is not necessarily an audio loop.
For the ASAP example `aurora_s.rmt`, the analyzer reports a 12,672-call
sequencer cycle. At b2d2981, 12,720 stereo register snapshots matched ASAP,
including the cycle boundary; comparing the 48 snapshots after that boundary
with the first 48 gives only 39 matches. Thus even a matching sequencer
position need not reproduce the initial register state. To inspect another
module, `compare_atari8_rmt_registers.py` accepts `--compare-cycle FRAMES`;
this comparison does not establish a PCM or analog loop.
An internal register-only tick can now advance tracker and voice state
without evolving POKEY or PCM; it uses a dedicated player that cannot later
render audio. This enables bounded control-state experiments without
rendering minutes of samples. The test register dumper exposes `--logical`
for one-call-per-frame modules without FASTPLAY or staggered writes. Its
12,720 Aurora register rows matched the ordinary renderer, and PAL/NTSC
mono/stereo tests compare logical ticks against the normal cycle path. This
includes bounded cycle detection over scheduler, voice, volume and POKEY
register state. The analysis compares fields explicitly rather than object
padding, leaves its input unchanged, and returns LIMIT when the requested
tick bound is exceeded. For Aurora it finds a 385-tick control-state intro
followed by a 12,672-tick cycle; 1,000 register rows after that boundary
repeat in the generated trace. It does not model timer/PCM phase or claim
that the resulting control-state cycle is a sample-exact audio loop. The
default stream duration continues to use the existing sequencer analysis.
The Linux player requests `rmt.reported_limit=on` (SDK default `off`).
For a checked recovered PAL v1 map, a positive non-looping time report
can shorten the default sequence cycle. The player checks all volume
nibbles on both chips for 100 video frames after the proposed end. Any
nonzero volume, analysis failure or analysis beyond 120000 PLAY calls
preserves the original length. This bounded check cannot rule out a later
restart. Explicit durations, loop options, control cycles, manual maps,
FASTPLAY overrides and NTSC retain their own duration policy.

Set `rmt.loop_basis=control` to use the control-state intro and cycle for a
finite duration instead; `rmt.loop_basis=sequence` selects the default.
The control option overrides a declared TIME, works with `rmt.loops`, and
returns unsupported if a control cycle cannot be established within one
million ticks. `loop=on` or `rmt.loops=infinite` remains unbounded. This
option does not reset POKEY or add a tail, and does not promise a seamless
PCM loop.
When a finite control limit is active, `rmt.control.intro_ticks` and
`rmt.control.loop_ticks` expose the detected prefix and cycle in logical
player calls. They are unavailable for other limit modes. These values are
recomputed with the limit if the internal stream's tuning is changed; a
failed reanalysis preserves both the previous limit and cycle values.
The regression suite also checks 120 generated stereo modules combining
instrument switches, tempo changes, wide effects and note tables. After
each predicted control cycle it compares the following 1,024 register
states, including PAL/NTSC and caller-supplied tuning cases. These checks
cover register repetition, not the evolution of POKEY or PCM state.
On 177 local tracker examples, both length analyses completed; control-based
length was longer for 159, shorter for 16 and identical for two. The largest
extension was about 785.6 seconds (`bmaster1-stereo.rmt`), whose predicted
control cycle also repeated the next 1,024 register states. A shorter example,
`speedchanges.rmt`, has a 32-tick sequencer intro versus a one-tick control
intro, with the same 720-tick loop: control detection can begin inside a row.
Neither number proves a sample-exact audio loop. `tests/probe_atari8_rmt_lengths.c`
reports both estimates for locally supplied files without bundling music.
For `bmaster1-stereo.rmt`, the 42,432-tick control loop equals 13 sequencer
loops of 3,264 ticks. Envelope and filter-offset state in channel 8 differs
between loops, but every register state matches when offset by one sequencer
loop across the full control loop. This does not make that state universally
irrelevant: a generated fixture with an active two-step frequency envelope
across a three-tick sequencer loop differs on all six ticks of its control
cycle. `tests/probe_atari8_rmt_control_redundancy.c` reproduces the register
comparison for local modules; it does not compare POKEY or PCM phase.
Optional names are exposed as case-insensitive `title` and `instrument.N`
tags (zero-based instrument numbers). Only present instruments consume a
name entry. Since v1 does not identify the names' encoding, the public UTF-8
interface accepts ASCII/valid UTF-8 and reports unsupported for other byte
sequences rather than guessing a code page. Missing names are out of range;
a truncated instrument name is corrupt data. Parser tests cover sparse
instrument tables and names missing at the end of the optional segment.

The bounded libFuzzer target `tests/fuzz_atari8_rmt.c` exercises parsing,
instrument names and envelopes, track and song cursors, cycle analysis,
the first eight player samples and, on a subset of inputs, stream replay
after seeking to zero. A local ASan/UBSan
run completed 100,000 mutations with generated seeds and three locally
available RMT modules, without sanitizer findings. An earlier parser/voice
only run completed 1,000,000 mutations. This is bounded robustness testing,
not proof of full playback or complete format compatibility; external music
and generated corpus files are not included in the repository.
The extended stream/seek target also completed 1,000,000 runs under
ASan/UBSan with a locally generated seed corpus, without findings.
It also checks, for a subset of successfully analyzed bounded cycles, that
the following 256 scheduler rows agree after one reported loop, including
tempo and channel events. A separate 1,000,000-run ASan/UBSan campaign of
this property found no divergence. It tests scheduler cycles, not whether
instrument envelopes or PCM repeat at the same point.

For a self-contained regression run, use `sh tests/run_atari8_rmt_tests.sh`.
It builds with C99, ASan and UBSan and runs parser, voice, cycle, player,
owned-stream, codec-adapter and custom-registry host tests, plus synthetic
diagnostic and mono/stereo PCM-size checks. Build artifacts go under
`build/rmt-regression`; the suite does not require external music or an
emulator. This is separate from `make test-maktabasauti-rmt`, which tests
the default registry using the full project build. The consolidated run
also corrected stale expectations after the standard bass-C and extended
tuning-flag changes.

Optionally set `RMT_ASAPSCAN=/path/to/asapscan` to run the additional
local reference comparison `tests/probe_atari8_rmt_multispeed.py`. In 96
generated mono fixtures, speeds 1x–4x, four envelope transition positions,
three slide settings and optional volume/note events matched all 7,680
sampled register rows. This checks video-frame snapshots, not intra-frame
timing, PCM, stereo or every effect combination. Reference executables
and generated music remain outside the repository.

For the optional mixed-effect matrix, additionally set
`RMT_ASAP_EFFECTS=1`; `asapconv` must be next to `asapscan`. This runs
2,000 reproducible mono instruments across three seeds and compares six
video-frame register snapshots per instrument. It includes combinations of
table modes, distortion, portamento, vibrato, shifts and envelope commands;
it does not prove longer playback, stereo or PCM equivalence. Longer runs
remain useful diagnostics: some out-of-range-note/portamento combinations
still differ, and the standard driver may read beyond its note tables, so
their resulting values cannot safely be modeled as one constant.
A later wide-parameter probe samples all playable notes, envelope commands,
distortions, filter flags and table modes with unrestricted effect bytes.
One thousand generated mono cases matched 150,000 sampled ASAP register
rows. The optional reference suite repeats 200 of these cases; independent
fixture tests check note, channel, header and coverage invariants. This does
not resolve every out-of-range memory-layout case or establish PCM fidelity.
For standard built-in tuning, frequency-table portamento models observed
overflow into adjacent tuning tables, including their three-byte tails;
for some distortions it then reaches the driver's volume multiplication
table, reproduced arithmetically for all 192 reachable entries. It does
not infer the memory layout for custom tunings. Independent runs of 500
and 1,000 mixed-effect cases each matched 16 frame snapshots per case;
these are not an exhaustive compatibility or PCM test.
Another wide-parameter run used seed 81319 and compared 400 fixtures for
500 frames each; all 200,000 sampled register rows matched ASAP. The optional
effects suite repeats the first 20 cases. This extends the duration of the
mixed-effect check but does not settle custom-driver memory layouts or audio
phase.

On one subsequent local run, `Chicken Valley` (mono), `Why Do You Dance
With Me` and `Aurora` (stereo) each matched all register bytes for 12,000
sampled video-frame boundaries against the local ASAP RMT player. Use
`tests/compare_atari8_rmt_registers.py MODULE ASAPSCAN DUMPER 12000 --strict`
to make any register mismatch fail the command; without `--strict` the
tool retains its diagnostic-only reporting behavior. These external songs
are not included, and frame-boundary agreement does not prove identical
intermediate writes, audio phase or PCM.
After subsequent sequencer changes, the same three local songs again
matched all register bytes for 15,000 sampled frame boundaries each.

The same optional reference suite now also tests 192 generated stereo
fixtures across speeds 1x–4x: independent left/right volumes, volume-only
events, slides and, in half the fixtures, note retriggers on both sides.
All 11,520 video-frame snapshots matched all 18 ASAP register bytes in the
local run, including a rerun with the Sauti register dumper built under
ASan/UBSan. This covers selected pure direct-frequency instruments, not
all stereo effects, intermediate writes or PCM equivalence.

With `RMT_ASAPSCAN` and `RMT_REFERENCE_SAP` set, the optional suite also
replaces the RMT segment of a caller-supplied standard-driver stereo SAP
with generated filter/linked-bass fixtures. For independent channel
placements on each POKEY, steady or alternating filter, and speeds 1x–4x,
72 cases matched all 18 sampled bytes for 1,728 frame rows. The local ASAP
native RMT loader rejected these particular generated files at 3x and 4x,
while the equivalent local SAP wrapper played them; this is a limitation of
the reference path, not evidence that all such modules work elsewhere.
The diagnostic requires a matching local SAP driver, and says nothing
about PCM or register writes between sampled frame boundaries.

    clang -std=c11 -O1 -g -fsanitize=fuzzer,address,undefined \
        -fno-sanitize-recover=undefined tests/fuzz_atari8_rmt.c \
        src/decoders/retro/atari8/atari8_{rmt,rmt_voice,rmt_cycle,rmt_player,rmt_stream,core,pokey,pcm}.c \
        -o build/fuzz_atari8_rmt
    ASAN_OPTIONS=detect_leaks=0 build/fuzz_atari8_rmt -runs=100000 /path/to/local/seed-corpus

Callers may explicitly set `rmt.text_encoding=latin1` to convert ISO-8859-1
title and instrument-name bytes to UTF-8, `atascii` to interpret the
supported ATASCII glyph subset described above, or `utf8` to select the
default validation behavior. ATASCII inverse-video styling is discarded;
unsupported graphics still cause the individual tag request to fail. These
are caller-selected interpretations, not automatic
encoding detection or an assertion that all RMT metadata uses Latin-1.
Buffer lengths include UTF-8 expansion and the terminating NUL; unknown
encoding options are rejected.
The same host test opened three external RMT files, read approximately one
second each, and compared the first 128 PCM frames after seeking back to
zero. This is an integration check, not a comparison with reference audio.

    cc -std=c99 -Wall -Wextra -Werror -pedantic -O2 -Iinclude -Isrc/maktabasauti \
        src/maktabasauti/mks_{alloc,pcm,reader,io,core,nolegacy,registry,decoder}.c \
        src/decoders/retro/atari8/atari8_{rmt,rmt_voice,rmt_player,rmt_stream,rmt_cycle,pokey,core,pcm}.c \
        src/decoders/retro/atari8/maktabasauti_rmt.c \
        tests/test_maktabasauti_rmt_host.c -lm -o build/test_maktabasauti_rmt_host
    build/test_maktabasauti_rmt_host [optional-external-files...]

The full default-registry build and integration test is also available as
`make test-maktabasauti-rmt`.

    cc -std=c99 -Wall -Wextra -Werror -pedantic -O2 \
        src/decoders/retro/atari8/atari8_rmt.c \
        src/decoders/retro/atari8/atari8_rmt_voice.c \
        src/decoders/retro/atari8/atari8_rmt_player.c \
        src/decoders/retro/atari8/atari8_rmt_stream.c \
        src/decoders/retro/atari8/atari8_rmt_cycle.c \
        src/decoders/retro/atari8/atari8_pokey.c \
        src/decoders/retro/atari8/atari8_core.c \
        src/decoders/retro/atari8/atari8_pcm.c tests/test_atari8_rmt_stream.c \
        -o build/test_atari8_rmt_stream
    build/test_atari8_rmt_stream

### RMT AUDCTL transitions and independent voices

Changing an AUDCTL clock or linking bit no longer resets unrelated POKEY
channels. Changing only the selector between the two shared slow clocks
preserves all timer counts and waveform states: it selects a different clock
source without a STIMER reset. This prevents a phase jump in a sounding
voice when an instrument on another channel pair changes its timer mode. For an unlinked
voice, switching between slow and fast clock now preserves the countdown;
an in-flight three-cycle fast borrow completes on the master clock after a
switch to slow. STIMER and two-tone reset cancel that pending borrow. When
both clocks are slow, linking and unlinking converts the existing countdowns
without resetting their phases. Fast linked transitions and pending timer
pipelines still use a simplified restart model; IRQ timing and edge cases
are not cycle-exact. A separate two-counter test exercises repeated link
and AUDF changes at slow-clock boundaries for both pairs and both dividers;
it does not validate borrow propagation between clock edges.

A synthetic `--link-switch` PCM probe exercises the audible low channel
while a slow pair is linked and later unlinked. All 16 register traces match
ASAP, but the phase difference from ASAP increased in 13 cases and decreased
in three compared with the earlier timer-restart implementation (d8dd472).
The newer implementation also preserves waveform latches, so this comparison
does not isolate counter conversion. ASAP is not a hardware measurement;
its different result calls for a targeted independent timer-phase probe, not
an assertion that either model matches the chip. Repeating the current
model's 16 cases with staggered writes did not change their measured phase
differences. Two temporary experiments isolated the state changes: resetting
only the counters reduced the absolute ASAP phase difference in 13 cases and
increased it in three; resetting only the waveform latches reduced it in five,
increased it in three, and left eight unchanged. Average absolute phase errors
were 89.46° for the current model, 69.47° for counter reset only and 83.84°
for latch reset only. Both changes remain approximations; these emulator
comparisons do not justify selecting either as physical behavior. This optional diagnostic
is included when `RMT_REFERENCE_PCM=1` and `RMT_ASAPSCAN` are supplied.

A synthetic RMT probe comparing linked slow/fast/slow clock excursions
against ASAP found that the experimental linked-clock conversion in commit
d554391 increased the absolute phase difference in 10 of 16 cases,
decreased it in five and left one unchanged. Register traces matched in all
cases. That conversion was reverted; linked clock switching retains the
restart approximation while timer and borrow phases are investigated. ASAP
is an emulator, not proof of silicon behavior; waveform generation and
player write timing also affect these phase comparisons. The probe can be
repeated with `--linked-clock` and the optional ASAP tools.
With `--timed-writes`, the same 16 fixtures reduced the absolute phase
difference in ten cases and increased it in six compared with simultaneous
writes. The reverted conversion still increased the difference in nine
cases, decreased it in five and left two unchanged under that schedule.
These observations support keeping both questions separate; they do not
identify hardware-exact timer or driver timing.

`--linked-clock-transition-diagnostic` adds a separate timer-level check
against the optional local C012294 reference. It starts with a linked pair,
selects states away from an in-flight slow edge, and compares both pure-tone
outputs after one clock switch. On the current restart model it finds 8,850
differing cases out of 12,864 fast-to-slow switches and 10,656 out of 10,656
slow-to-fast switches. A phase-preserving prototype matched all 23,520 such
cases when it also delayed the slow high event, but its mean absolute phase
difference from ASAP on the 16 linked-clock RMT fixtures rose from 60.61° to
84.96°; with staggered writes it rose from 58.21° to 87.77°. Preserving only
the slow-to-fast phase matched all 10,656 timer cases and left 14 of the 16
PCM differences unchanged; the mean changed from 60.61° to 60.06° for normal
writes and from 58.21° to 79.70° for staggered writes. These comparisons use
local emulator builds, not a hardware recording, and do not resolve the
conflict. The prototypes are not enabled in the renderer. The phase probe's
optional `--check-write-timing` now verifies the direct-store instruction
entry cycles in the local ASAP CPU trace for control and changed fixtures and
rejects interrupted or incomplete calls. For all 16 linked-clock fixtures,
the first eight calls used entry cycles 34, 38, 50, 54, 66, 70, 82, 86 and
90; the staggered renderer schedules the corresponding writes three cycles
later. This confirms instruction-entry timing for these fixtures, not the
exact bus-write phase, timer initialization, or all drivers.

Six generated RMT cases compare PCM before and after the other voice changes
AUDCTL: both Sauti and a local ASAP build produce identical control and test
PCM for the independent voice. The cases cover both channel pairs, fast-clock
and linking bits, and the shared slow-clock bit while the audible channel
uses its fast clock. The standalone regression runs the Sauti check; supplying
`RMT_ASAPSCAN` also checks the independent reference. The POKEY timing model
is described in [Altirra Hardware Reference Manual](https://www.virtualdub.org/downloads/Altirra%20Hardware%20Reference%20Manual.pdf),
chapter 5, timer clock selection and linking.

An earlier experiment with a shared 9/17-bit generator was compared with the public
[MiSTer POKEY RTL](https://github.com/MiSTer-devel/Arcade-Centipede_MiSTer/blob/master/rtl/pokey/pokey_poly_17_9.v),
whose steady 9-bit RANDOM sequence also agrees with the hardware manual's
scanline example. The models differ immediately after a mode change. The
experimental shared-state version passed the standalone POKEY tests but, in
one five-second `multiecho.rmt` comparison, its 100 ms envelope correlation
with ASAP fell from 0.493 to 0.286. This metric is phase-sensitive and neither
FPGA nor ASAP is a physical-chip measurement. The experiment was not adopted;
its waveform polarity, initialization and transition timing needed independent
validation. No reference implementation or music is bundled.
The local tracker file `axk8.rmt` changes AUDCTL bit 7 at sampled frame 792;
its channel 4 is audibly using the long-noise selection at that boundary.
Over seconds 16–20, the 100 ms envelope correlation with ASAP was 0.953 for
the existing model and 0.957 for the shared-state experiment. This single
emulator comparison does not determine the correct noise waveform or phase.
Among the first 1,000 sampled register rows of 223 songs in the local tracker
corpus, this was the only observed bit-7 transition. Sampling at video-frame
boundaries can miss shorter transitions; the corpus is not exhaustive.

A later model now shares the 9/17-bit generator state for RANDOM and audio,
including the clock-delayed mode switch and initialization. After a long
initialization, its RANDOM byte and noise bit matched the independent
[c012294 reference](https://github.com/tcottrill/AAE/tree/a82a900321ef9d3fe467e57273d233859b4c6d4e/aae/aae/sndhrdwr)
over 900,000 clocks with two randomized switch schedules; the reference
author reports hardware measurements for the selection timing. The 500,000
clock optional check also compares the delayed noise inputs for all four
channels. A second check aligns the slow timer phase explicitly, then matches
761,600 digital output clocks across four channels, four dividers, PAL and
NTSC, and both noise modes. It does not validate the initial timer phase.
Separately, with both experimental timer flags enabled, a diagnostic that
samples noise three clocks after each modeled slow-timer event matched the
reference for 2,432,256 clocks across the same configurations, both slow
clock dividers, and static or repeatedly changing frequency registers. This sampling
delay is not enabled in the player; transitions, fast/linked timers and
startup behavior still need investigation.
For independent slow timers in the normal playback model, AUDF is now
sampled on the clock before the modeled output event. The optional
`--slow-frequency-test` compares randomized AUDF writes across all four
channels and both slow dividers: 15,680,320 output clocks matched after
manually aligning the slow-clock phase. It does not cover subsequent STIMER
writes, linked timers or the separate experimental IRQ timing model.
For a fixed fast-clock divider, a separate diagnostic instead matched the
reference without that extra delay: 32 configurations and 352,032 clocks.
For independent fast timers, AUDF is captured one clock before the modeled
output event. A later write takes effect on the following reload. Directed
tests cover both sides of that boundary for channels 1 and 3; the optional
`--fast-diagnostic` matched 1,960,040 observed reference clocks with random
AUDF writes. Clock changes, joined timers and reset interactions remain
approximate; this comparison does not establish hardware accuracy.
Independent fast/slow clock switches now preserve the remaining timer phase,
including a slow underflow already in flight. The optional
`--clock-switch-test` matches 7,840,160 output clocks with random AUDF writes
and repeated switches across both slow dividers, after manual slow-phase
alignment. The optional `--clock-phase-test` also compares 9,088 directed
cases before borrow across all slow-clock phases and both timer models.
The randomized test uses the normal timer model. Neither check includes
subsequent STIMER writes or linked-mode changes.
For the opt-in STIMER model, `--clock-switch-stimer-test` adds repeated
STIMER writes and matches 39,200,800 output clocks after manual slow-phase
alignment. STIMER reload now masks a slow edge already in flight and uses
the clock selection present at its final reload. The mask is not applied
to the separate experimental slow-IRQ model. The optional
`--clock-switch-stress-test` uses more frequent switches and resets,
including overlapping STIMER writes, and matches another 39,200,800 output
clocks after manual phase alignment. It preserves the distinction between
an event already in flight and one canceled by STIMER when switching to slow.
When AUDCTL changes the join state on STIMER's final clock, the captured
frequency bytes are now converted to the new routing and clock without
sampling later writes. `--stimer-join-mode-test` compares both outputs for
15,360 cases spanning all four write offsets, both channel pairs and clock
changes. Joining into slow linked mode remains outside that passing check:
the existing slow linked propagation approximation still differs there.
A low fast event committed before STIMER is retained across routing changes
until the reset clock, including when it coincides with the latch reset.
A slow high edge already in flight is also retained when a fast pair is
joined during the reset window; repeated routing changes are tracked per
pair to avoid inventing another high event. `--stimer-pending-mode-test`
compares 3,840 cases, and `--stimer-pending-linked-mode-test` compares
1,920 cases starting with a linked pair. A pending slow high event is
retained across a second routing change while its overlapping edge is masked. `--linked-switch-high-full-test` exercises all high frequency byte
values in the long comparison. Repeated STIMER writes now mask slow edges
whose pipelines overlap the earlier reset. `--repeated-stimer-test` checks
14,592 cases, and `--linked-switch-stimer-test` adds randomized STIMER
writes to the long comparison; both outputs match the local reference.
Joining a fast pair away from a slow edge now combines the independent
high count with the remaining fast low count, including an in-flight low
event with two to four clocks remaining. The optional
`--linked-join-phase-test` and `--linked-join-phase-stimer-test` each
compare both outputs over 3,000 clocks in 196,752 cases, with selected
frequency changes and, in the latter, a simultaneous STIMER. These directed
cases cover both pairs and slow dividers; they do not establish general
transition accuracy. Joining with the independent low timer one clock from
its event preserves that event and its captured frequency before the joined
low byte begins wrapping. The optional `--linked-join-last-low-test` and
its STIMER variants compare both outputs across 13,104 directed cases each;
`--linked-join-last-low-default-test` checks 13,072 cases with the default
reset model. These cases include frequency writes immediately after joining,
both pairs and both slow dividers; other transition combinations remain
approximate.
When unlinking while the high event is two to four clocks away, the
low counter also retains its phase and the pending high event samples its
frequency on the penultimate clock. The optional
`--linked-unjoin-high-pending-test` and STIMER and delayed-write variants
compare both outputs in 6,064 directed cases each; the default reset variant
checks 6,080 cases. A high borrow already in flight before a brief join
is also preserved on unlinking. `--rapid-unjoin-test` and its simultaneous
or one-clock-delayed STIMER variants compare both outputs in 7,876 directed
cases each, including immediate frequency writes. If the low timer event
was already committed at the join, its independent captured reload is
retained even while a high borrow is pending. The optional
`--pending-last-low-unjoin-test` and STIMER variants compare both outputs in
648 cases each. `--linked-switch-test` compares 39,200,800 low-channel clocks across 800
deterministic fast join/unjoin sequences; `--linked-switch-both-test`
compares both pure-tone outputs in those sequences. Both checks match the
local reference; they do not establish accuracy for all modes. If a slow
edge is already in flight when joining and the high counter exceeds one,
the edge now consumes one high count. `--high-counter-join-test` and STIMER
variants compare both outputs in 10,448 directed cases each. The
`--high-counter-last-low-test` and STIMER variants cover 688 cases each in
which the low counter has one clock left. The broader
`--linked-switch-high-frequency-test` changes both frequency bytes and
matches both pure-tone outputs for the same 39,200,800 clocks. The pending
high event also captures frequency after unlinking; `--unjoin-capture-test`
and its write-delay variants compare 3,040 directed cases each.
When the low event is
also imminent, `--pending-both-unjoin-test` and its STIMER variants compare
both outputs in 2,540 directed cases each. Rejoining before that high
event completes resumes it in the linked pipeline; the optional
`--pending-rejoin-test`, delayed-write and STIMER variants compare both
outputs in 8,664 cases each. The `--short-low-rejoin-test`, delayed-write
and STIMER variants cover another 8,688 cases each in which the low event
completes before the rejoin. The inverse conversion preserves both phases
on unlinking when the counters permit it, including an imminent slow edge,
which is masked because it began before unlinking. The conversion retains
an in-flight low event through its final fast clock, including the carry
into the high timer and a high event already in flight. The optional
`--linked-unjoin-phase-test`, `--linked-unjoin-phase-stimer-test` and
`--linked-unjoin-phase-stimer-delay1-test` each compare both outputs for
3,000 clocks in 221,120 cases, with selected frequency writes and STIMER
respectively absent, simultaneous or one clock after unlinking. These use the
experimental STIMER model. `--linked-unjoin-default-test` checks 221,096
cases and `--linked-join-default-test` checks 197,072 using the default
reset model: the reference first advances through its four-clock STIMER
reload. All four checks manually align the slow phase. A rapid unlink and
rejoin before a masked slow edge retains the independent timer phase; the
optional `--linked-rejoin-masked-test` and
`--linked-rejoin-masked-stimer-test` each compare both outputs in 6,132
cases for 2,000 clocks after rejoining. Unlinking on the final high-timer
clock now preserves the captured reload and pending high event. The optional
`--linked-unjoin-high-finish-test` and
`--linked-unjoin-high-finish-stimer-test` each compare both outputs in
3,024 directed cases; `--linked-unjoin-high-finish-default-test` checks
3,032 cases with the default reset. These checks manually align slow phase.
Other joined-mode transitions remain approximate.
The optional `--linked-switch-diagnostic` changes only the join bit on a fast pair
while writing random low-channel AUDF values. After manual slow-phase
alignment and a 1,000-clock warmup, the current model matches all 39,200,800
observed low-channel clocks against the local reference. The stronger
`--linked-switch-stimer-test` also varies both frequency bytes and writes
STIMER, comparing both channels; it is run with `--stimer-pending-mode-test`
and `--repeated-stimer-test` by the regression suite when
`RMT_POKEY_REFERENCE_DIR` is set. These checks cover selected deterministic
sequences, not every POKEY mode. A smaller
`--linked-pending-reload-diagnostic` joins three clocks before the modeled
slow edge with a zero high AUDF. Both pairs now match over that case after
preserving the high timer's pending reload. The optional
`--linked-pending-reload-test` compares both outputs for 2,500 clocks in
9,216 cases covering both pairs, both slow dividers, six low frequencies,
four high frequencies, switches one to four clocks before the slow edge,
and frequency writes at the switch. On the final clock, the high timer
captures its previous AUDF and preserves the low timer countdown. When
the two timer borrows overlap, the model also preserves low events with
two or more clocks remaining. When both borrows complete in the same
clock, the joined reload captures the previous frequency values. The optional
`--linked-overlap-diagnostic` also covers a low event due before the high
event: all 576 directed cases now match for 2,500 clocks. A second optional
probe, `--linked-overlap-stimer-diagnostic`, isolates a low event one clock
away, a high event four clocks away and STIMER two clocks after joining; all
168 cases match. These checks cover selected frequencies and write timings,
not every overlapping timer transition.
The optional `--linked-pending-stimer-test` repeats these 9,216 cases
with STIMER written immediately after the join and also matches both
outputs. The corresponding `--linked-pending-stimer-delay1-test`,
`--linked-pending-stimer-delay2-test` and
`--linked-pending-stimer-delay3-test` repeat them with STIMER one, two or
three clocks later. An in-flight low event is retained only when it has
reached the appropriate stage, and STIMER can take precedence over a
coincident waveform transition. Other overlapping timer events, the
experimental slow-IRQ model and other transitions remain approximate.
The high channel of a fast linked pair also captures both frequency bytes
one clock before its modeled output event. In a separate local comparison,
random writes to both bytes without further STIMER writes matched 3,920,080
observed clocks for both channels across both pairs. Mode changes and STIMER
timing remain approximate. The optional reference probe's
`--joined-fast-test` repeats this comparison.
For an in-flight unlinked fast borrow, AUDF is retained from the clock
before the modeled output event even when AUDCTL selects a slow clock or
switches back to fast. The optional `--borrow-switch-test` compares 56
directed cases and 168,000 output clocks with the reference after manually
aligning the slow-clock phase. Reload now masks an already in-flight slow
edge. The optional `--borrow-phase-test` compares 15,904 cases across every
phase of both slow dividers, both timer models, both fast channels and
switch-back choices. These directed checks do not establish general
transition or STIMER accuracy.
In the opt-in STIMER model, waveform latches now reset at T+2, before a
timer event on that clock; a consecutive write does not restart the same
strobe. The optional `--fast-stimer-test` compared 19,600,400 output clocks
across both independent fast channels with randomized AUDF and relatively
infrequent resets, without excluding clocks after STIMER, and matched the
reference. The model now distinguishes an already pending fast event from
one suppressed by an overlapping reset. The optional
`--fast-stimer-frequent-test` matched 19,600,400 independent-channel clocks
with more frequent resets. `--joined-stimer-test` matched the same number of
clocks for both channels of fast joined pairs. At the minimum low period,
the pair reload already starts a low-channel event; retaining that pending
event across STIMER removed the previous 974 differing clocks in that
sequence. The optional `--joined-stimer-low-diagnostic` reports mismatches
separately; a local 1,000-seed expansion matched 98,002,000 low-channel
clocks. This does not cover clock or join changes during STIMER.
The experimental STIMER model is not enabled by default and is not hardware
validated.
Tests also cover both full polynomial periods, the documented 9-bit scanline sequence,
and directed transitions. This is a comparison with an external model, not
an exhaustive hardware or analog-audio validation. The external source is
not included. Set `RMT_POKEY_REFERENCE_DIR` to a directory containing its
`c012294.c` and `c012294.h` to repeat 500,000 clocks in the optional suite.
With the adopted model, the same five-second `multiecho.rmt` envelope
comparison remains 0.286 versus the former model's 0.493; the phase-sensitive
ASAP metric therefore does not show a general improvement. For `axk8.rmt`,
the adopted model scores 0.956 over seconds 16–20, versus the former 0.953.
These are emulator comparisons, not listening scores or proof of chip fidelity.

The poly5 audio gate now includes the extra one-clock stage relative to the
poly4 and poly9/poly17 data paths. The old implementation sampled the gate
one clock too early and retained only four history bits, losing the required
fifth bit for channel 4. A local independent c012294 reference comparison
covers 4,096 combinations of all four gated distortion modes and channels,
both slow dividers, both 9/17-bit modes, two STIMER models, four AUDF values
and eight silent-prelude phases. After explicit slow-divider alignment, the
digital output agrees for 8,999 sampled clocks per case; the former code
fails the first case. This checks gated digital waveform behavior, not
physical power-up phase or analog output. The changed POKEY path is shared
by RMT and SAP. Set `RMT_POKEY_REFERENCE_DIR` to run the optional check.

When a high-pass filter clock and its source voice toggle on the same
modeled cycle, the filter now captures the source value before that toggle.
A local c012294 comparison covers both filter pairs, both slow dividers and
all 256 combinations of AUDF 0–15 for source and filter. After explicit
slow-divider alignment, the old code differed for 17,618,030 of 50,176,000
sampled clocks; the first revision reduced that to 292,410 transient clocks.
The current independent-clock path tracks whether the filter remained enabled
throughout its pulse and samples the filtered voice before coincident waveform
changes. It covers slow timers and an independent fast channel 3. For each of
those two configurations it matches 50,176,000 sampled clocks in the comparison
above and 7,920,000 additional clocks with randomized filter toggles and
frequency writes. The optional reference suite requires exact agreement for
these cases. A directed test covers a pulse interrupted by filter disable.
Linked and two-tone paths and the fast channel 1 path retain the earlier
approximation. After a routing change, independent paths use a four-clock
guard. A committed fast borrow
continues to clock its filter after a switch, while a canceled one does not.
The fallback path also checks that the filter was continuously enabled during
the entire in-flight pulse, so re-enabling does not revive an old pulse. In a
randomized diagnostic switching channel 3 every 1,009 clocks, this reduced
the count of differing clocks from 459 to 90 out of 7,920,000; switching
every 53 clocks gave 3,281 differences, down from 12,117. Avoiding a duplicate
filter sample when the next timer event crosses a routing change reduces the
same comparisons further to 67 and 2,942 differing clocks, with longest
runs of 5 and 232 clocks. Keeping separate routing histories for the two
filter pairs reduces these to 3 and 348 clocks, with longest runs of 3 and 67
clocks: switching channel 3's clock no longer delays the independent channel-4
filter. A filter event on the first stable clock now falls back if its early
sample was not taken; with a four-clock guard, the comparisons at intervals
7, 13, 53 and 1,009 each match all 7,920,000 sampled clocks. An optional strict
reference test repeats those four cases. No previously matching clocks changed
in the local A/B comparisons. Directed tests check independent history, this
guard boundary, and that an early sample is used once and expires if its
event does not arrive. Other routing and clock changes remain unverified.
These checks do not establish physical chip fidelity. This shared behavior
also affects SAP.
Switching between the two shared slow dividers is a separate unresolved
case. A diagnostic aligns both divider phases after initialization, switches
AUDCTL's divider bit every 1,009 clocks, and varies AUDF on each of four
channels. Against the local c012294 model, 7,355,768 of 15,840,000 sampled
waveform clocks differ; the first difference is channel 1, seed 1, clock
2,591, and the longest run is 25,788 clocks. This is a comparison of digital
models, not a physical-chip measurement. A trial that only masked a newly
selected in-flight pulse and retained an old one corrected many clocks but
also introduced 1,368,992 new differences, so it was not adopted. The
optional `RMT_POKEY_REFERENCE_DIR` suite reports this diagnostic rather than
calling it a passing compatibility test.
To estimate relevance, 1,534 local RMT modules extracted from SAP files were
rendered by Sauti's standard register player for 1,000 sampled video-frame
rows each. All were readable; 184 used the 15 kHz selection and 59 changed it
at least once, with 347 observed frame-to-frame switch intervals. These are
Sauti register snapshots of extracted modules, not comparisons with the
original embedded drivers; intermediate writes and later playback are not
covered. Repeat on a locally supplied corpus with:

    python3 tests/probe_atari8_rmt_clock_corpus.py /path/to/rmt-corpus \
        build/rmt-regression/registers --frames 1000 --list

Set `RMT_CLOCK_CORPUS` to run it in the local regression suite; optional
`RMT_CLOCK_CORPUS_FRAMES` changes the sample count.
A local prototype retaining slow-clock selector history was also compared
against the current renderer and ASAP on the 59 modules with sampled divider
changes. Over five seconds per module, all 59 rendered; 11 of 76 output
channels changed PCM. The 100 ms envelope correlation decreased by more than
0.01 for three channels and increased by more than 0.01 for none. This is a
limited phase-sensitive emulator comparison, not a perceptual score; it does
not prove which model matches hardware. The prototype also has unresolved
linked-channel behavior and was not integrated. The reusable A/B tool accepts
two locally built renderers and can repeat the selection and measurement:

    python3 tests/probe_atari8_rmt_pcm_ab.py /path/to/rmt-corpus \
        /path/to/baseline-renderer /path/to/candidate-renderer /path/to/asapconv \
        --clock-dump build/rmt-regression/registers --seconds 5

The particular prototype binaries and music are not bundled.
The optional `--linked-slow-divider-diagnostic` holds each pair joined,
aligns both divider phases as above and varies the low AUDF. Across five
seeds, both pairs and both starting dividers, the fixed-divider case now
matches all 780,000 clocks per voice; before the reload capture correction
it differed on 182,234 low-voice and 182,210 high-voice clocks. The two
AUDF bytes are sampled on the penultimate clock of a committed pair reload.
Strict tests cover 480 waveform cases and 240 cases with the high-pass filter,
including writes before, during and after the reload in all eight AUDC modes;
the same 720 cases also pass when the divider changes at the write. Another
120 pure-tone cases start like the RMT player, without STIMER and with the
reference slow phases aligned, half of them changing dividers at the write.
Switching dividers every 1,009 clocks remains inaccurate: the new counts are
430,652/780,000 and 430,616/780,000, worse than the previous 424,722 and
424,680. The 1,560,000-clock RMT reset/linked-clock switch diagnostic also
changes from 766,742 to 767,126 mismatches. These are digital model
comparisons, not hardware measurements; divider-selection timing remains
unresolved and the switched-divider diagnostic reports rather than asserts.
The reference suite also strictly checks 32 slow-pair unjoin cases after a
high borrow, comparing both waveforms for 3,000 subsequent clocks. This
guards a known-good boundary: an early prototype of the delayed pair reload
failed it. Earlier unjoin timings and fast-clock transitions are not covered
by that strict check and remain under investigation.
The optional early-unjoin comparison measures the two preceding clocks,
with 16 cases for each position and 3,000 clocks per voice and case. The
low timer now retains its wrapped count when separated before the pair reload:
against c012294, the low voice matches all 48,000 clocks at each position,
where it previously differed on 23,092 and 23,100 clocks. The delayed high
event also matches throughout, including when STIMER immediately precedes
unlinking. The mode sweep checks eight AUDC settings, 96,000 clocks each,
with no waveform differences. A separate comparison checks 176,000 IRQ 4
clocks. Following
the settled-Init correction, reference tests use the resulting phase directly
instead of applying the former six-clock manual phase adjustment.
The optional `--rmt-reset-linked-clock-diagnostic` starts from the RMT
player's default reset without issuing STIMER. It aligns the reference's
slow divider phases by 3 and 30 clocks and switches a linked pair's fast
clock every 137 clocks while varying its low AUDF. The current model differs
from c012294 for 767,126 of 1,560,000 waveform clocks; an unmerged local
prototype reports zero for this particular comparison, but introduces new
differences when join mode changes. These are digital model comparisons,
not evidence of physical-chip accuracy.
When a slow joined high borrow is already in flight and the pair is switched
to the fast clock, the high event and its pair reload now complete after their
remaining delay. Both AUDF bytes are sampled on the penultimate clock.
Two strict reference checks cover both pairs, both slow dividers, eight AUDC
settings and two switch timings, comparing each voice for 768,000 clocks per
check; the second changes both AUDF bytes during three successive clocks.
Each check had hundreds of thousands of differing waveform clocks before
the change and now has none. The checks also compare the enabled timer IRQs.
Other switch timings remain incomplete. Channel 4 filtering channel 2 is
also checked after this switch, including successive AUDF writes; the
filter latch matches c012294 throughout those cases.
The optional `--linked-slow-filter-diagnostic` measures channel 2's output
while a slow joined channel 3/4 pair clocks its high-pass filter. For each
divider it tests 64 frequency combinations and 11,000 clocks per case.
Against c012294, both dividers match all 704,000 clocks; previously they
differed on 351,446 and 346,438 clocks. The companion
`--linked-slow-filter-switch-diagnostic` changes filter enable and source
AUDF during the same sweep; it also matches all 704,000 clocks per divider,
where it previously differed on 28,770 and 16,890. A more frequent filter
and source-frequency switching experiment matches as well. In a separate
local experiment triggering STIMER during a pending filter event, the
default immediate-STIMER path still differs on 19,817/128,000 clocks;
the experimental delayed-STIMER path matches. These counts compare
software models, not chips.
For a fast joined channel 3/4 pair, filter 2 samples channel 2 before the
high waveform event. Strict fixed-frequency and changing-filter/AUDF tests
now match c012294 for 704,000 clocks per divider and scenario; before this
change they differed on 27,977/6,819 clocks in fixed mode and 4,590/1,639
when switching. A committed filter pulse also survives the STIMER reset:
strict tests with infrequent and frequent STIMER writes each match 704,000
clocks per divider. A separate local experiment also changes join mode:
differences fall from 122/26 to 24/0 clocks, so those transitions are not
yet fully modeled. A subsequent correction preserves stable independent
slow-filter routing through STIMER and samples a committed pulse on either
side of the waveform reset. In the same local experiment all 24 remaining
differences disappear. Twenty directed reference cases cover both filter
pairs and dividers. A further strict phase sweep covers 7,296,000 waveform
clocks across both pairs, both dividers, 114 prelude phases and varied AUDF
values; it matches the reference throughout and fails against the prior
model. Other reset and mode-change combinations remain incomplete.
Two additional optional diagnostics switch the join bit and vary both AUDF
bytes from the same RMT reset. With aligned initial phases, the current
model differs from c012294 for 308,430/1,560,000 waveform clocks; adding a
two-clock SKCTL Init hold every 997 clocks gives 678,540/1,560,000. The
local join prototype gives zero in the first case but 727,002 differences
with Init. The Init experiment compares the models after their slow-clock
phases are reset and is not a hardware measurement; it exposes an additional
unresolved interaction before the prototype can be integrated.
After at least five clocks of SKCTL Init, the default POKEY model restores
the settled 64 kHz phase on release; the 15 kHz phase requires seven clocks.
A c012294 comparison covers 4,256 cases across four channels, both dividers,
holds of 7/8/16/64/96/128 clocks (also 5/6 for 64 kHz), four AUDF values
and 19 prelude phases, checking each waveform for 1,000 clocks. A separate
15,360-case comparison covers Init entry across 120
prelude phases, including an in-flight pulse, an AUDF write during the
hold and a slow-divider write on the entry clock or one clock later. It checks the waveform
during a 64-clock hold (also 5/6 with 64 kHz selected and no divider switch)
and for 500 clocks after release. These checks cover unlinked pure tones.
A further 19,200 repeated holds of 5–18 clocks at 64 kHz or 7–18 at 15 kHz,
interspersed with 0–39 running clocks, compare the waveform throughout.
Shorter holds and other combinations remain incomplete, including selecting
15 kHz after a five- or six-clock hold.
The opt-in slow IRQ timing model retains its existing calibrated phase.
For context, 228 extracted local modules used joined channels in the first
1,000 Sauti register snapshots. A five-second comparison against ASAP
completed for 227; ASAP rejected one. The prototype changed PCM in 6 of
350 channels. Its 100 ms envelope correlation increased by more than 0.01
for one channel and decreased by more than 0.01 for none; the mean change
was +0.000215. This phase-sensitive score is not a perceptual measurement.
Deferred channel-3 and channel-4 timer events now also capture the filtered
voice (channels 1 and 2, respectively) rather than the filter clock's own
waveform. Directed state-injection tests cover both filter pairs and both
possible source states; they fail against the former implementation. Additional
fixtures reach both deferred paths through join/unjoin register writes. These
tests establish the selected source, not exact event propagation timing.
Disabling a high-pass filter now forces its latch high on the next POKEY
clock, instead of during the register write; switching it off and back on
without a clock also preserves a pending latch update. Directed tests cover
both pairs, and the optional c012294 reference check compares both slow
dividers before and after the disable clock. This is a one-clock digital
behavior, not a claim of complete filter timing accuracy.


### Experimental RMT manual AUDCTL — 2026-11-29

The player now combines the manual AUDCTL bytes of active instruments
per POKEY, together with automatically selected modes. In synthetic mono
tests, every individual AUDCTL bit and FF on each of four channels matched
all nine ASAP registers over four frames (144/144 rows). A separate
two-instrument fixture with different masks matched all registers for ten
frames. Local tests cover the individual bits on both stereo chips and
combining masks. This verifies register selection, not every audible mode,
mode transition, filter interaction or POKEY cycle-level behaviour.

    python3 tests/probe_atari8_rmt_audctl.py /tmp/sauti-rmt-direct-player.rmt \
        /path/to/asapscan build/dump_atari8_rmt_registers

### Experimental RMT portamento — 2026-11-29

Command 5 maintains a target and an independently advancing divider, with
speed/depth encoded in its parameter; the envelope flag selects this divider
for output. An external ASAP comparison covered 72 generated register rows
in both directions, including six speed/depth settings, and matched every
register in those cases. The two test notes were chosen where the independent
pure-frequency approximation matches the reference; tuning remains
approximate generally. Other interactions, invalid notes and full-song
compatibility still require independent validation.

Linked 16-bit bass now ignores the portamento output flag for valid notes,
while command 5 still updates the ordinary 8-bit portamento state. A
12-frame synthetic linked/unlinked switch matched all reference registers
except the linked low-frequency byte, whose tuning remains approximate;
both AUDCTL and the high-frequency byte matched 12/12. The command-5
target also uses approximate bass tuning and may differ from the reference.

Subsequent synthetic tests establish that a note retrigger retains the
portamento state: all nine registers matched ASAP across eight frames of
one two-note fixture. Command 6 leaves the ordinary note unchanged, but
its parameter advances the persistent filter offset (see below). Delayed frequency shift and vibrato probes
including command 6 match 708/708 selected AUDF/AUDC pairs in total. These
are targeted tests, not exhaustive effect-interaction validation.

    python3 tests/probe_atari8_rmt_portamento.py /tmp/sauti-rmt-direct-player.rmt \
        /path/to/asapscan build/dump_atari8_rmt_registers

### Experimental RMT envelope filter — 2026-11-29

An envelope filter flag now uses POKEY high-pass mode on voices 1 and 2,
reserving respectively voice 3 or 4 at the source AUDF plus one, with muted
AUDC. The flag on voices 3 and 4 has no effect. The ordinary voice resumes
when the filter is released. Stereo chips are handled independently.
Four local synthetic PAL fixtures, one per source voice, matched an external
ASAP reference for all nine registers across 20 video frames each, including
alternating enabled and disabled steps. A later synthetic comparison shows
that an active envelope filter takes precedence over automatic linked bass
on that POKEY: the latter falls back to approximate 8-bit bass, and the
filter reserves its target channel. For a 12-frame combined fixture all
registers matched except the deliberately approximate bass AUDF (0/12).
Later multi-voice tests exposed further interactions: a zero effective
AUDC volume disables filtering, command 6 accumulates the filter offset
from its initial value of one, and volume-only output remains audible on
channels borrowed by a filter or 16-bit bass. The optional effects suite
also runs 300 generated eight-voice/two-instrument stereo cases; a second
seed of 1,000 cases passed locally, each compared over 16 frame snapshots.
Two external songs retained exact 12,000-frame register agreement. These
checks do not prove all combinations or sub-frame timing. POKEY filter timing remains approximate; this
is not an audio-fidelity claim.

The polyphonic fixture generator also supports independent note retriggers
on both tracks while the two randomized instruments run on up to eight
voices. Three deterministic seeds covered 1,300 generated cases and
65,000 frame-boundary register rows with exact local ASAP agreement; 100
cases were repeated with ASan/UBSan. The optional reference suite runs that
100-case subset. This still does not verify every retrigger, sample phase,
or hardware behavior.
An unrestricted stereo effect generator now exercises arbitrary manual
AUDCTL, filter flags, instrument switches and effect parameters. With
manual AUDCTL cleared, 300 cases matched 30,000 sampled ASAP register rows.
Manual AUDCTL bits combined with filters and joined bass revealed an
arbitration difference. Sauti now distinguishes filters already selected
by manual AUDCTL from newly selected filters when deciding whether the
first joined pair is available. Filter frequencies are taken before joined
channels overwrite their source dividers. The previously identified
multichannel cases 12 and 41 now match the reference. An isolated
first-voice filter can coexist with a joined 3/4 pair when the second
voice does not enable its own filter. The former cases 89, 196, 264, 298,
360 and 374 now match, as do 1,000 wide multichannel cases over 100,000
sampled reference rows across three seeds. The optional reference suite
repeats 500 of these cases. These tests do not prove every manual
AUDCTL/filter/linked-bass interaction or intermediate hardware timing.
Two further wide-parameter seeds covered 1,000 stereo cases at 150 frames
each with instrument switching. Two multi-entry-table seeds covered 1,000
cases at 120 frames each, half with instrument switching and half with
simultaneous tempo changes and track jumps. All 270,000 sampled register
rows matched the local ASAP driver; a 200-case table subset is part of the
optional reference suite. A separate native stream test now compares PCM
before and after checkpoint seeks with a manual-filter/joined-bass
instrument; it checks deterministic state restoration, not reference PCM.
The stereo generator can additionally randomize every track note across
0–60 without changing the encoded volume or instrument. With this mode,
500 instrument-switch cases and 500 tempo/jump/multi-entry-table cases
matched 100,000 sampled ASAP register rows. Separate generator tests check
all four track layouts and full note coverage. The optional reference suite
repeats 100 cases of each mode.
The same generator's `--switch` mode adds volume-only events followed by
switches between the two instruments on both tracks. Three seeds covered
1,300 stereo cases and 65,000 sampled register rows with exact ASAP
agreement; 100 cases also passed with ASan/UBSan and are in the optional
reference suite. This exercises selected state transitions, not every
possible instrument combination.
Combining `--switch --tables` extends both randomized stereo instruments
to independent two- to five-entry tables, with relocated tracks and song
sequence. Three seeds covered 1,300 cases and 65,000 frame-boundary rows
with exact local ASAP agreement; 100 cases also passed with ASan/UBSan and
are in the optional reference suite. Generator tests independently check
table bounds, loop pointers, envelope placement and relocated addresses.
`tests/probe_atari8_rmt_tables.py` separately generates two- to five-entry
instrument tables with varied loop points, rates, note/frequency modes and
mixed effects. Three local seeds covered 1,300 cases and 65,000 sampled
register rows; 300 additional cases with a note retrigger covered 15,000
rows. All matched ASAP. A 100-case retrigger subset also passed under
ASan/UBSan and is part of the optional reference suite. These are mono
synthetic tests, not proof of all table/instrument interactions.
Its `--long` mode independently varies the table and envelope lengths,
including an instrument occupying the full 256-byte offset range and
relocation of track pointers across a page boundary. The optional effects
suite runs 100 deterministic cases over 150 sampled frames each. Fixture
layout tests check the pointer and loop arithmetic independently. When
the last envelope step starts at offset $fd, advancing by three wraps the
standard driver's 8-bit cursor to zero before the end comparison; Sauti
models that wrap, including its traversal of the instrument header, rather
than prematurely looping the envelope. Steps starting at $fe and $ff also
read subsequent bytes through the wrapped 8-bit index; these cases are
covered separately by the optional `--crossing` reference probe.
This is a reference-player behavior,
not evidence that tracker-produced instruments normally reach this limit.
An initial song-speed byte of zero is treated as 256 video-frame intervals,
matching the standard driver's wrapping countdown. A 20-case comparison,
including note retriggers and all four instrument speeds, matched 20,000
sampled register rows against local ASAP. Cycle-duration analysis uses the
same interpretation. Although the v1 specification defines speed-change
command values as 1–255, the reference driver also interprets zero as 256;
20 generated retrigger cases matched 20,000 sampled rows, and the scheduler
and duration analysis preserve that behavior.
For the other boundary, 10 generated cases each with an initial speed of
255 or a speed command of 255 matched 20,000 sampled ASAP register rows
in total. A native scheduler test also checks the exact row transition for
both 0 and 255, in the header and in a command, at engine speeds 1–4.
An additional early-pattern-end probe checks tempo commands on either side
of a channel ending the pattern, followed by an independent next pattern.
Across four engine speeds, three adjacent channel placements, four tempo
values and both channel orderings, all 7,680 sampled register rows matched
local ASAP. The fixture layout has a separate validation test. This narrows
the historical early-end ordering uncertainty; it does not cover every
possible combination of commands and pattern transitions.
When an early pattern end follows a sounding row, events already decoded
on earlier channels retain their track volume but do not retrigger notes.
The sequencer now preserves that distinction while entering the next
pattern. With a volume-only event or a new note immediately before the
end, 192 additional generated cases matched 28,800 sampled ASAP register
rows. This is frame-boundary evidence, not a sub-frame timing guarantee.
The probe also covers a second consecutive early-ending pattern, where a
later decoded volume supersedes an earlier pending volume: 96 generated
cases matched 14,400 frame-boundary register rows against local ASAP.
Stereo variants place the competing events at each adjacent pair of voices,
including the boundary between POKEYs. Volume changes, note changes and
chained pattern ends covered 672 cases and 67,200 matching frame-boundary
rows; the optional reference suite repeats the chained variant.
The row scheduler also accepts 256 consecutive patterns ending before
their first row, then plays the following pattern. A generated case matched
the classic reference for 100 register rows; the public decoder test covers
playback and seeking. Non-progressing transitions remain bounded.
When the destination pattern immediately replaces a pending change on the
same channel, all four note/volume source-and-destination combinations were
also compared: 896 stereo cases matched 89,600 sampled ASAP register rows.
The optional reference suite repeats the pending-note to volume variant.
An additional chained stereo case replaces a pending note with another note:
224 channel, tempo, and engine-speed combinations matched 44,800 sampled
register rows, and are included in the extended reference suite.
An additional multi-pattern test revealed that a note decoded before a
different channel ends the pattern updates the existing voice's pitch even
when the instrument is not retriggered. Sauti retains that pending note
through subsequent volume-only events, while a later note supersedes it.
The optional reference suite compares 200 generated stereo modules with
three independently populated patterns, variable track lengths and tempo
changes over 30,000 frame-boundary register rows. It does not establish
intermediate-write or PCM equivalence.
Another 300 cases with seed 20261230 also passed over 60,000 rows. Seed
20261229 exposed a linked-bass frequency mismatch at case 275, frame 38:
the pending note also has to update the resolved-note state used by direct
joined playback. After that correction, the isolated case matched all
registers for 200 frames, including a 1x variant. The optional reference
suite repeats the seed through that case.
The generator also supports up to eight independent tracks. For four and
eight tracks, 300 cases each matched 48,000 stereo register snapshots per
configuration. A separate test checks generated addresses, track boundaries
and sequence jumps; the optional reference suite repeats 100 cases per
configuration. These snapshots do not establish sub-frame timing or PCM
equivalence.
With random backward jumps inside the tracks, three additional seeds each
matched 500 eight-track stereo fixtures over 180 sampled frames (270,000
register rows). A fixture test verifies that every generated jump targets
an earlier event boundary; the optional reference suite repeats 100 cases.
The same generator can create eight independently randomized instruments.
Three seeds matched 1,500 eight-track modules over 240,000 sampled rows;
two more seeds with instrument changes within tracks matched 800 modules
over 160,000 rows. Independent fixture tests check instrument pointers and
indices, and the optional reference suite repeats a subset. This does not
cover arbitrary custom drivers, intermediate writes or PCM fidelity.
With independently sized two-to-seven-entry tables on all eight instruments,
three seeds matched 1,200 stereo modules over 288,000 sampled register rows;
each also varied track jumps and instrument switches. Fixture-layout checks
cover every generated table size, and the optional ASAP suite repeats a
subset. These results do not prove all effect interactions or PCM fidelity.
With extended pauses and pattern lengths through 256 rows, two further
seeds matched 600 eight-track cases over 300,000 sampled rows. A separate
combined run at 7a5bea6 used seed 20270101 with eight tracks, eight
independent instruments, switches, backward track jumps, extended pauses
and longer note tables together: all 200 cases matched 40,000 sampled
stereo register rows against local ASAP. This does not establish PCM or
modified-driver equivalence.
Another run using seed `20261203` combined all these features for 100 stereo
modules over 1,000 sampled frames each; all 100,000 register rows matched.
The optional effects suite repeats the first 20 cases.
The separate
256-row fixture with a 255-row pause matched 1,100 frames when every channel
used a track; the cycle analyzer also checks its full 256-row duration.
In an otherwise identical fixture with empty channels, the local reference
driver reads a stale track pointer after its 8-bit empty-track countdown
underflows. If the channel previously had a known track, Sauti retains its
cursor and can follow indexed reads into other bytes in the loaded module,
including 8-bit index wrap. Mono and stereo fixtures with different channel
placements match the local reference for 270 frames. The cycle analyzer
includes retained cursors when deciding whether a 256-row pattern repeats.
When a stale cursor reaches outside the modeled memory, or its event
references an unavailable instrument, Sauti preserves the previous voice
and its track volume rather than interpreting unrelated machine memory.
The same fallback applies when that stale instrument cannot be initialized;
this bounded fallback is not a claim about arbitrary reference-driver memory.
The former divergence at frame 1020 in the fixture with never-used empty
channels no longer appears after modeling the initial zero-filled memory:
4,500 sampled register rows match the classic ASAP player. The optional
reference suite runs this case using `--empty-track`; it does not cover reads
past the modeled zero-page region or establish PCM equivalence.
With locally supplied tracker examples, all 171 RMT v1 files in
`legacy/rmt_128/songs` at RASTER Music Tracker revision `78f89a9` matched
ASAP `466f966` for the first 1,000 sampled register rows each. No v0 files
were present. `tests/probe_atari8_rmt_corpus.py` reproduces this check on a
local corpus; set `RMT_REFERENCE_CORPUS` and `RMT_ASAPSCAN` to include it in
the optional regression. These snapshots are not full-song or PCM comparisons.
An expanded local run at the same tracker revision included 177 files from
`legacy/rmt_128/songs`, `legacy/rmt_128/asm_src` and `asm/Patch-16`: 176
matched ASAP across the first 200 register rows. The remaining `sfx.rmt`
starts with a loop of empty channels; ASAP skips that silent entry and starts
its first reported song at sequence line 2. With `rmt.start_line=2`, all
1,000 checked rows match ASAP. The adapter now recognizes that exact empty
self-loop placeholder followed by a valid track and defaults to line 2;
`rmt.start_line=0` still explicitly selects the placeholder. The
explicit line can be checked with `compare_atari8_rmt_registers.py
... --start-line 2 --strict`. The comparison does not establish PCM fidelity.
With the adapter's default entry selection, all 177 modules match ASAP for
the first 1,000 register rows (177,000 rows total). The optional corpus probe
uses `--auto-start` to reproduce that selection.
Subsong inference omits a repeating sequence when its tracks can be proved
to contain no note or no nonzero track-volume event within its patterns.
It conservatively keeps an entry when both kinds of event occur, even on
different channels. The check handles up
to 256 sequence entries, and conservatively keeps uncertain tracks,
non-progressing jump loops and 256-row patterns, where retained empty-channel
state can matter. If every entry is silent, the first is retained. When a
proved-silent opening loop precedes another entry, automatic playback starts
at the first remaining entry. An explicit
`rmt.start_line` can still select a silent entry. In the same local corpus,
the inferred song counts and start lines now match ASAP for all 177 files;
previously `bomb_jack.rmt` and `cubico.rmt` each included one extra silent
entry. This observation does not resolve general shared-data ambiguity.
All 59 inferred songs in the 13 multi-song modules also matched ASAP over
their first 1,000 sampled register rows. A generated stereo case containing a
two-pattern silent loop agreed with ASAP on the two remaining start lines.
Another generated stereo case begins with a two-pattern silent loop; its
automatic start now agrees with ASAP at line 3, while an explicit line 0
still selects the silence.
An additional local ASMA extraction produced 1,534 RMT files from SAP files;
ASAP rejected one of the extracted files. For the other 1,533 files, the
first 1,000 register rows matched ASAP after automatic start selection. One
initially differed because its opening loop contained a note with zero
track volume; recognizing that silent loop fixed the default entry, and
3,000 rows of that file then matched. Six extracted files were byte-for-byte
duplicates. These comparisons use ASAP's standard RMT replay, not necessarily
the original SAP players, and do not establish PCM fidelity. The corpus probe
offers `--logical` to avoid generating PCM; its register dump is separately
checked against rendered traces in mono and stereo at engine speeds 1–8.
At 8a7d8c7, the same 1,533 extracted modules matched the standard ASAP player
for 5,000 sampled rows each, 7,665,000 rows total, using automatic start
selection. This longer run still checks only the first entry and register
snapshots; it does not compare the original SAP drivers or PCM output.
At 44ad20f, repeating the comparison for 15,000 rows per module matched
all 22,995,000 sampled register rows. This still checks the first selected
entry only and does not establish full-song or sample-exact audio fidelity.
An incomplete trailing sequence entry no longer causes subsong inference to
fail when the complete preceding entries are valid. A short final stereo
jump is still recognized, as is a full entry that shares bytes with data
after the heuristic sequence boundary. In the 1,533-file extraction this
resolved four inference errors. Three files still produce inference errors
where candidate sequences overlap other data, and two have a different
inferred song count from ASAP; the sequence boundaries remain heuristic.
Selecting an individual inferred subsong or reading its `start_line` tag
now stops after validating that entry or a playable first row, so unrelated
malformed later entries do not block it. If the selected entry has an invalid
later sequence line, playback reports the error when it reaches that line.
The `rmt.subsong.count` tag still scans the complete
candidate region and reports an error if it cannot determine the count.
In one previously failing seven-song file this makes the first five entries
selectable; each matched 200 register rows against ASAP. The remaining two
entries start at lines 74 and 138 and can be selected explicitly with
`rmt.start_line`; each matched 1,000 register rows against the corresponding
ASAP song. Automatic numbering and the complete count remain unresolved for
that file. A preceding candidate produces audible output before encountering
an invalid sequence jump, so omitting it automatically would discard a
playable prefix. The register comparison tool accepts `--song` and
`--start-line` to compare these explicit choices.
The audible candidate is now selectable as `rmt.subsong=5`; its first 192
register rows match a local ASAP SAP wrapper explicitly starting at line 71.
Sauti then reports the out-of-segment jump, whose behavior depends on memory
outside the RMT module; later automatic subsong numbering is still unavailable.
In that local wrapper, changing four bytes at the jump target changed the
generated PCM after about 4.81 seconds, confirming that the missing memory
content affects playback rather than being recoverable from the RMT alone.
For all 123 files where both players report multiple songs and their counts
agree, all 522 inferred entries matched ASAP for 100 register rows each.
The comparison now covers 1,000 sampled rows per entry (522,000 rows). Use
`tests/probe_atari8_rmt_all_subsongs.py` with a locally compiled
`tests/list_atari8_rmt_subsongs.c`, ASAP and the register dumper to repeat it.
The probe reports count differences and failed enumeration separately;
`--strict-discovery` also makes either condition fail the run. Set
`RMT_REFERENCE_ALL_SUBSONGS=1` with `RMT_REFERENCE_CORPUS` and `RMT_ASAPSCAN`
to include it in the optional regression. Single-song modules are checked
by the separate corpus probe. External songs and players are not bundled.
The same 177 local modules also opened through the public MaktabaSauti API,
rendered 47,232 frames, and reproduced identical samples after exact seeks
to frame 15,488 and back to frame zero. This verifies seeking and ownership,
not full-song decoding or reference PCM. Set `RMT_HOST_CORPUS` to a local
directory to include that host check in the regression suite.
An independent five-second PCM comparison on the eight `songs/examples`
modules reports 100 ms envelope correlations of 0.493–1.000 and raw sample
correlations of -0.388–0.622 with default writes. `multiecho.rmt` is the
lowest envelope result (0.493); using staggered writes gives 0.130 for that
case. These statistics are not a perceptual score and can be sensitive to
phase or nearly constant amplitude, but they identify an unresolved PCM
comparison. `tests/probe_atari8_rmt_pcm_corpus.py` repeats the measurements
against locally supplied modules and ASAP without bundling audio.
For `multiecho.rmt`, isolating each of its four tracks gives individual
100 ms envelope correlations above 0.9997, while sample correlations range
from -0.538 to 0.594. This is consistent with relative phase and mixing
affecting the combined envelope, but does not prove which emulator models
the physical chip more closely. `tests/probe_atari8_rmt_pcm_isolate.py`
repeats the check for mono modules with one pattern and a self-jump; it
creates modified fixtures only in a temporary directory.
For isolated `multiecho` channel 1, one-second sample correlations change
from -0.711 and -0.524 to +0.577, +0.694 and +0.490, so a single fixed
startup offset does not explain the complete measurement. Changing only the
diagnostic sample timebase by -43 Hz changed the overall correlation from
0.042 to 0.098; +43 Hz changed it to -0.013. This does not isolate a
physical clock error or justify changing playback timing. The isolation
probe accepts `--diagnostic-clock` for repeatable experiments.
For isolated `multiecho` channel 1, the note-phase probe finds 15 stable
pure-tone regions with all 250 sampled register rows matching ASAP. The
relative phase is approximately +146° at frame 5, +147° at frame 64 and
-16° at frame 128. Many intervening pitch and volume changes occur, so this
does not identify a single causative write or establish physical timing.
`tests/probe_atari8_rmt_pcm_note_phase.py` repeats the measurement on a
local isolated mono module and checks the register trace first.
In a further local A/B experiment the isolated module's note at frame 128
was replaced by the preceding note; both variants return to AUDF 91 at frame
192. The measured phase change from that substitution is -165.71° in Sauti
and -163.50° in ASAP; both 250-row register traces match their references.
This particular interval therefore differs by only 2.22°, despite the larger
absolute phase difference. It does not exclude other note or timer cases.
`tests/probe_atari8_rmt_pcm_note_ab.py` can compare two supplied mono modules
at a stable pure-tone frame, checking both reference register traces first.
An independent startup-tone probe measures the same renderers without any
frequency change. At 0.5 seconds the Sauti-versus-ASAP phase is +146.87°
for AUDF 121 and +161.18° for AUDF 217; the `multiecho` measurements above
are about +147° and -16° respectively. The near-180° difference at AUDF
217 is consistent with opposite waveform polarity after the earlier notes,
but it does not identify which startup or timer behavior is physically
correct. The probe checks the first 28 register rows and prints four phase
measurements per tone; it does not verify intermediate register writes.

    python3 tests/probe_atari8_rmt_pcm_startup.py build/rmt-regression/render \
        /path/to/asapconv build/rmt-regression/registers /path/to/asapscan

When sequence bytes are ambiguous, the caller can supply a complete mapping
with `rmt.subsong.lines=0,2,5`. The list contains 1–256 comma-separated
start lines (0–255, no spaces); every line must be within the sequence.
Ordinary opening now first tries checked sequence-path recovery; its
discovery tag is `recovered`. `rmt.subsong.lines=auto` explicitly requires
that recovery to succeed, whereas the default retains legacy prefix
selection if the first path cannot be completely inferred.
`rmt.subsong.lines=legacy` restores the previous structural discovery and
numbering, including partial counts. Policy words are case-insensitive.
See the recovery and default-policy evidence below.
`rmt.subsong=N` selects an entry and the subsong tags report this mapping
without further structural inference during tag lookup. An explicit mapping or `auto`
cannot be combined with `rmt.start_line`; a direct line bypasses implicit
discovery, and may be combined with the `legacy` policy.
For metadata-bearing v2 an explicit map must contain SONGS entries; the
selected song uses its corresponding TIME and defaults to DEFSONG. Opening
without a map uses the v1 structural entry order when that walk finds
exactly SONGS entries, and stays unsupported otherwise.
`rmt.subsong.lines=legacy` keeps the previous refusal. The caller is
responsible for supplying meaningful explicit entries; a valid line may
still produce an invalid or incomplete playback prefix. The structural
order is not a field of RMX1. A later line of the same chain, including
the line a goto loops, is not an additional entry. A song may enter
on the goto line itself. Playback follows the target, and the stored
line stays the goto rather than the first line that carries a track.
A second intro may jump into a loop already covered by an earlier song.
That loop line does not become another entry.
A leading loop of empty lines is not an entry when later songs sound.
On an RMX1 module, `atari8_rmt_default_line` stays at line 0; ordinary
open uses the recovered sounding line.
A silent line that jumps into a loop which already has a note stays
an entry. A self-contained empty loop does not.
A note and a nonzero volume on different channels do not form an entry.
The same events on one channel, including across two patterns, stay an
entry.
Two loops of a volume-only `$3d` at volume 0 are not entries, and the
second does not hide a later sounding song.
`atari8_rmt_song_time` reports one song's length. A speed tick is one
312-line frame. A faster engine shortens that report only when the
envelope ends the song. On 1557 corpus modules the milliseconds and loop
flag match ASAP. Koza Fighter stays one entry; its 22462 ms matches ASAP's
first song. The adapter reports that length as `rmt.subsong.N.time_ms`
and the loop flag as `rmt.subsong.N.time_loop`. A stored `rmt.song.N.time`
string stays the metadata text. This is not a natural end, and open
without TIME still uses the cycle limit.
A track-length byte of 0 means 256 rows. Silence classification is not
applied, so a volume-0 loop stays an entry. The same sequence at length
1 omits that loop.
The module's last
line is an entry even when no goto follows it. The next pattern load
stops instead of reading past the loaded segment, and that error leaves
the sequencer unchanged. A declared TIME can end before that stop.
A generated v2 fixture with two TIME records and DEFSONG 1 verifies that
the default uses the second duration, an explicit song 0 uses the first,
explicit loop counts override TIME, and seeking reproduces the same samples.

A complementary four-channel startup experiment jointly fits one sample lag
and polarity to seven generated pure tones per channel, after checking every
sampled register row against ASAP. At 48 kHz, in a 100–500 ms window, the
best lag/polarity are +17/-1, +17/+1, +18/+1 and +19/+1 samples for channels
1–4, with mean correlations 0.9941, 0.9941, 0.9977 and 0.9983 respectively.
In a 1.0–1.4 s window the best lag is one sample smaller for each channel.
Positive lag compares Sauti sample i with reference sample i+lag. This
suggests a channel-dependent startup phase and a slowly changing relative
sample timebase; it does not identify which model matches hardware and is
not a general PCM correction. Individual periodic signals have ambiguous
lags, so the fit combines frequencies and fixes one polarity per channel.
The output is diagnostic, not a pass/fail PCM equivalence claim:

    python3 tests/probe_atari8_rmt_pcm_alignment.py build/rmt-regression/render \
        /path/to/asapconv build/rmt-regression/registers /path/to/asapscan

Set `RMT_REFERENCE_PCM=1` together with `RMT_ASAPSCAN` to run this probe in
the optional reference suite. Generated fixtures and renderings are temporary.
In the same local setup, ASAP's CPU trace places the first frequency stores
at instruction-entry cycles 34, 50, 66 and 82. Enabling Sauti's staggered
writes changes the fitted polarity of channel 2, showing that write timing
can affect the measured relative phase. The probe also accepts `--preroll N`
to advance only Sauti's initially silent POKEY state by N clocks before the
first audio frame. With staggered writes and 35,586 preroll clocks, AUDF 91 matches the reference
polarity for channels 1, 2 and 4 but is inverted for channel 3. Fitting all
seven frequencies gives the same polarity pattern. This alignment therefore
does not resolve the channel-dependent startup difference and is not a
suitable playback default.
The preroll is a diagnostic initial condition, not an emulation of the
reference player's complete initialization sequence.
A further `--init-trace` diagnostic approximates one observed mono ASAP
RMT initialization: after 3,230 clocks, AUDCTL=0, six clocks later SKCTL=3,
then seven clocks later nine zero writes to registers 8 through 0, spaced
ten clocks apart; the silent timeline reaches 35,568 clocks. The offsets
are estimates derived from instruction-entry traces, not verified bus-cycle
timestamps, and this is not execution of the original player. With
`--timed-writes --init-trace`, the fitted 100 ms window gives lags +17,
+16, +17, +17 and polarities +1, +1, +1, -1 across channels 1–4, with
mean correlations 0.99798–0.99816. This changes which channel is inverted
but does not explain the final startup mismatch or validate hardware phase.
It is a test-only option, mutually exclusive with `--preroll`:

    python3 tests/probe_atari8_rmt_pcm_alignment.py build/rmt-regression/render \
        /path/to/asapconv build/rmt-regression/registers /path/to/asapscan \
        --timed-writes --init-trace

Inspection of local ASAP revision `466f966` limits that experiment: its song
restart temporarily mutes every POKEY channel while running the 6502 Init.
In that implementation, muting sets each channel's scheduled tick to the
sentinel value, and unmuting schedules it at cycle zero. An instrumented
local run on the generated AUDF 91 fixture confirmed that after `PlaySong`
all four channels had AUDF=0, AUDC=0, tick=0, period=28 and output=0.
Therefore `--init-trace`, which continues advancing Sauti's timers during
the silent interval, does not recreate ASAP's internal startup state. This
is a statement about that software reference, not a hardware timing claim.
A separate local experiment set both Sauti slow-divider phases so their next
edge fell on the first clock, without silent preroll. With staggered writes,
the 100 ms fit still had polarity -1 for channel 1 and +1 for channels 2–4;
its common lag was +17 samples. Aligning that edge alone therefore did not
resolve startup PCM. The existing native `test_mute_phase` separately checks
that Sauti's timer continues while AUDC volume is zero; that is not the
same operation as ASAP's external channel-mute control.

At deterministic RMT reset, the long noise chain now retains its reset
state for the first running clock. With both slow prescaler phases explicitly
aligned to c012294, a strict test covers all 256 AUDF values on each channel,
with frequency and pure-tone writes at the observed staggered offsets:
3,072,000 waveform clocks match. Previously channel 1 differed beginning at
clock 24, before its audible write, in all 256 cases. The aligned prescaler
is a test setup, so this does not establish full startup or hardware timing.
The seven-tone ASAP PCM alignment with staggered writes was unchanged by
this correction; its separate startup/polarity differences remain open.
The reference sweep also exercises 2,688 additional startup cases across
all four channels, all eight AUDC distortion selections, both slow dividers,
both polynomial lengths, seven AUDF values, and three AUDCTL write times.
All 10,752,000 waveform clocks match after the same explicit prescaler
alignment. This exercises independent channels only; it does not prove
linked-channel startup, sample-exact audio, or an unaligned power-on state.

At deterministic reset, simultaneously selecting a fast joined pair now
retains the independent counters' initial pending pulse instead of loading
the newly written AUDF values early. With prescaler phases explicitly
aligned, `--rmt-reset-fast-join-test` covers 576 combinations of both pairs,
both slow clock selections, eight AUDC modes and low/high AUDF values; all
11,520,000 compared voice clocks match c012294. This is the simultaneous
write schedule. The opt-in staggered schedule is still unresolved: the
companion diagnostic reports 336/576 differing cases and 3,299,864 of
11,520,000 voice clocks differing. Neither result proves PCM accuracy or
an independently measured power-on state.

When a running independent slow pair is switched to a fast joined pair
away from a pending slow edge, the modeled remaining counts are now carried
over instead of reloading from AUDF at the write. The 576 staggered-start
cases above now match across all 11,520,000 compared voice clocks and are
strict. An additional strict phase sweep covers 12,120 cases and 24,240,000
voice clocks, excluding writes within four clocks of a slow edge. A broader
76,800-case local sweep reduced mismatches from 74,485 to 8,562; those
near-edge transitions and other simultaneous mode changes still require
work. The phase alignment and digital-waveform limitations above still apply.

For a fast join near a slow edge, the independent counters now preserve
both already-pending borrows when each owes its last count; conversion also
handles a write immediately after the edge. Strict reference checks cover
8,640 pending-borrow and 10,368 post-edge cases, with AUDF writes at six
different stages. The broader 76,800-case sweep fell from 8,562 to 5,357
differing cases. A separate filter diagnostic still finds 240 differences
in 4,320 cases, so the change does not establish complete filter or other
near-edge behavior. All comparisons align the slow prescalers explicitly.

When channel 4's slow borrow is already committed at a fast join, its
filter pulse now samples channel 2 on the following clock before timer
transitions. The former filter diagnostic is strict: all 4,320 cases and
17,280,000 compared waveform/latch clocks match c012294, versus 240
previously differing cases. This covers the selected pending-borrow path,
not every possible filter-routing transition or unaligned startup state.

Fast joining now also retains an already-pending borrow when only one of
the previously independent slow timers has underflowed. Strict reference
checks cover 16,704 cases for both pairs and 8,352 cases with filter 2,
including AUDF writes at six stages: each compares 33,408,000 digital
waveform/latch clocks with no differences. In the broader 76,800-case local
phase sweep, mismatching cases fell from 5,444 to 2,663. Writes one clock
before the slow output edge and other transition combinations remain open;
the prescalers in these comparisons are explicitly aligned.

When the slow pulse has already reached both independent counters but
neither has borrowed, a fast join now preserves both decremented counts.
Strict tests cover 5,760 cases without filter and 2,880 with filter 2,
including AUDF writes at six stages; each compares 11,520,000 digital
waveform/latch clocks against c012294 after explicit phase alignment.
These tests do not cover the separate write one clock before the edge.
A separate controlled excursion probe starts on one frequency, switches to
another for 1, 2 or 4 video frames, and returns to the first. For four initial
AUDF values and two intermediate values, all 24 cases matched the reference
register rows and their measured phase-change difference stayed within 0.24°
with staggered writes in the local setup. It removes the initial phase by
comparing each excursion with a constant-tone control; it does not verify
startup, other POKEY modes or real-song PCM. The optional PCM reference
suite now fails if this phase-change difference exceeds 2° in any case:

    python3 tests/probe_atari8_rmt_pcm_transition.py build/rmt-regression/render \
        /path/to/asapconv --dump build/rmt-regression/registers \
        --asapscan /path/to/asapscan --timed-writes --max-phase-error 2


The native adapter also offers `rmt.subsong=N`. For v1 and metadata-free v2
modules, it scans sequence lines in order, follows absolute jump addresses,
and starts a new inferred entry at each line not reached by earlier entries.
Selecting subsong 0 uses line 0, except for the bounded placeholder check
above, without scanning later entries, so a
malformed later sequence does not prevent playing a valid first prefix.
`rmt.subsong.count` and `rmt.subsong.N.start_line` expose that inference.
For inference, the first track or instrument address after the sequence
limits the candidate lines; this allows selecting subsongs when those data
follow a sequence loop. Addresses may intentionally share bytes with the
sequence, so this boundary is heuristic and can omit later entries.
Explicit jumps are followed across that boundary so that a reachable line
returning to the candidate region is not counted as another subsong. A
synthetic three-jump case exercises this path; the bound still limits the
discovery of independent entries.
When a track or instrument starts inside a sequence line, the containing
line remains a candidate if its complete encoded entry is available. A
stereo track beginning one byte into its first sequence line matched ASAP
for 300 sampled register rows; the public decoder test selects its inferred
subsong and checks an exact seek. This does not resolve ambiguous later
entry points in shared data.
This is a structural heuristic: an unused but well-formed line can appear
as an entry, and entries can share subsequent lines. It is separate from
v2 metadata SONGS, whose automatic multiple-song selection remains unsupported. For
the supported metadata-bearing v2 subset, the adapter exposes song 0 at
line 0, consistent with its single-song metadata constraint.
For a generated stereo module with three separate looping entries, local
ASAP also identifies three songs; selecting each song matched 100 sampled
register frames. Three locally supplied real RMT files each yielded one
inferred entry at line zero. The generated reference check is included in
the optional ASAP suite; external files and players are not bundled.
The generator's `--tempo` mode adds simultaneous conflicting speed changes
and track jumps on both tracks. In 300 stereo cases, 30,000 sampled rows
matched ASAP; 100 cases were repeated under ASan/UBSan and added to the
optional reference suite. A native scheduler test checks that the later
channel's speed wins when two channels change it in the same row. These
tests do not cover all jump graphs or audio timing.

### Experimental RMT linked bass — 2026-11-29

The internal RMT player can now approximate distortion 6 using a 16-bit
POKEY channel pair, including stereo and returning to unlinked operation.
For generated mono fixtures using distortion 6, all POKEY registers matched
locally built ASAP revision `466f966` over 32 sampled frames for all 61 notes
and each of the eight commands (15,616 register rows), using parameter 17.
The optional ASAP regression repeats this comparison; it does not establish
accuracy for other effect parameters or drivers.
The independently calculated tuning is approximate, not the original RMT
frequency table. Linked-channel command and effect coverage remains partial;
unsupported combinations must not be interpreted as complete RMT support.
Synthetic ASAP probes also show that commands 1 and 2 leave linked-bass
pitch unchanged, command 4 retains its accumulated shift for a later
unlinked step, and frequency shift and vibrato do not affect linked pitch.
Command 7 can select a note or enable DAC while retaining the linked pair.
Synthetic tests cover all 61 note divisors, pair arbitration and stereo.
An external 4x stereo module ran for 130 seconds without stopping. In the
first 300 video frames, comparison with an external ASAP reference matched
all control and AUDCTL bytes but neither low-frequency byte; high-frequency
bytes matched 196/300 and 213/300. This does not establish audio fidelity,
and custom tuning in the module may also affect the comparison. Reference
tools and music are not distributed with Sauti.

### SAP functional completion — 2026-11-29

Final local validation at 99b522f: seven strict C99 builds with
ASan/UBSan and leak detection passed (core, CPU, machine, PCM,
POKEY, SAP-B/C/D/S, SAP-R). ThreadSanitizer: 200 independent
playback/seek/repeat sessions across ten threads passed. Shared
streams and shared mode caches still require caller synchronization.
Targeted final review of all production source/header changes since
be80f83 (18 commits, 13 changed paths overall) confirms that timing
experiments remain opt-in; atari8_sapb_open_mode passes zero flags.
New files in that comparison are diagnostics only; no new vendored
source, ROM, audio or executable binaries. Pending slow IRQ/STIMER
interactions with mode changes remain research limitations, not a
validated hardware pipeline. No new default-path blocker identified
in this incremental review. This is not an exhaustive security audit.

Status: SAP B/C/D/S/R internal functional implementation complete
within its documented profile, frozen at legacy default timing.
Historical corpus evidence: 8,349 executable SAP subsongs, including
12 requiring explicit compatibility scheduling; 8,339 positive TIME
runs plus 10 unknown/zero TIME bounded runs. SAP-R independently
tested. Not a fresh full-corpus run at this revision. No cycle-exact
or bit-exact hardware fidelity claim. No integration in MaktabaSauti
or merge to main yet: retain feature/atari8 until Atari8 family work
is ready. Next planned format: RMT, in a separate work session.

### SAP MaktabaSauti integration — 2026-12-04

SAP B/C/D/S/R is registered in the default MaktabaSauti registry as
`atari-sap-experimental`. The adapter uses the host allocator, owns the
mapped input, and exposes PCM, exact seek, title/artist/date and SAP type
and song tags. `sap.subsong` selects a zero-based song; `sap.scheduler`
accepts `standard` (default) or `frame-restart`. `sample_rate` and
`sap.sample_rate` accept 8000–192000 Hz. `loop=on` repeats a finite,
nonempty selected song; LOOP metadata alone does not enable repetition.
Seek defaults to 600 seconds from the start, overridable with
`sap.seek_limit_seconds`.
Unknown-length streams cannot be put into repeat mode.

On the local ASMA set, 3,823/3,824 SAP-B, 1,755/1,755 SAP-C,
746/751 SAP-D and 7/7 SAP-S rendered their first second with the standard
scheduler. One B and five D files required explicit frame-restart; all six
rendered with it. These are execution checks, including silent starts, not
PCM accuracy comparisons. Separate SAP-R and SAP-B/C/D/S synthetic tests
pass under ASan/UBSan. `make test-maktabasauti-sap` checks the default
registry, host allocator, metadata and seek. External files are not bundled.
Historical notes above that say SAP is not registered predate this section.

### RMT POKEY: single slow-divider switch diagnostic

The optional c012294 reference probe now sweeps every combination of the
28- and 114-clock phases across their 1,596-clock joint period, in both
directions, for AUDF 0–3. Each of the 12,768 cases starts after settled Init
and STIMER, switches AUDCTL once, and compares channel 1 for 500 CPU clocks.
It excludes subsequent STIMER, Init, frequency and routing changes. At
6385d1a, 2,712 cases and 677,287 of 6,384,000 waveform clocks differ. Run
`build/rmt-regression/pokey-poly-reference --slow-divider-single-diagnostic`
after building the optional reference suite; `--slow-divider-single-test`
instead returns failure while any difference remains. The diagnostic is
included in the reference suite without treating these known differences as a
pass for full POKEY accuracy.

A local selector-pipeline prototype reduced that particular sweep to zero
differences, but still diverged under some concurrent STIMER and Init changes.
It has not been integrated; the sweep is a necessary check for a subsequent
fix, not evidence that those other combinations are correct.

The companion `--slow-divider-stimer-diagnostic` adds a STIMER write zero
through eight clocks after the selector write and compares the subsequent
300 clocks: 114,912 cases across the same phase and AUDF sweep. At 4020b6e,
11,882 cases and 839,262 of 34,473,600 observed clocks differ. The strict
variant `--slow-divider-stimer-test` fails on any difference. A local
prototype with STIMER-aware pending-pulse handling reduces this sweep to
seven mismatching cases; it remains unmerged because those and other Init
and routing interactions still need investigation. This probe uses only
channel 1 and does not compare the interval before the STIMER write.

The selector pipeline is now modeled in the default slow-timer path. Both
single-switch sweeps above have zero reference differences and are run in
strict mode. The periodic independent-channel switch diagnostic also has
zero differences across 15,840,000 clocks at period 1009; joined low and
high voices each have zero across 780,000 clocks in the existing switching
diagnostic. These checks cover a limited set of routing and waveform modes.

The change preserves queued old-source pulses and masks close pulses during
independent reload. It is an approximation: a local rapid-switch/STIMER
probe still differs at periods 1 and 3 (53,288 and 53,156 of 1,160,000
clocks respectively), though it has zero differences at periods 7, 28 and
1009. A separate local single-switch/Init sweep has 190 mismatching cases
out of 134,400, all with selector and Init writes on the same clock. Other
Init lengths, routing changes, IRQ interactions and hardware fidelity remain
to be verified. Earlier notes describing this pipeline as unmerged predate
this integration.

For settled Init, the independent slow counters now retain a non-borrowing
edge when the selector and Init are written on the same clock. A later
STIMER during the hold cancels this pending counter adjustment. The strict
`--slow-divider-init-test` checks 157,440 cases across all four channels,
both slow sources, holds of seven and eight clocks, and writes during the
hold; `--slow-divider-init-stimer-test` adds 25,200 cases with STIMER during
the hold. The previous 190 mismatches in the local 134,400-case settled
Init sweep are gone. The separate short-Init sweep is unchanged (41,871 of
57,600 cases still differ), so this is not a general Init timing fix.

For Init holds of five or six clocks, the 15 kHz phase now uses compact
phase classes measured against the locally supplied c012294 reference; the
entry phase is saved before Init resets the modeled divider. The masks are
an empirical digital approximation, not an independent hardware result.
The strict reference suite checks 102,144 single-hold cases across all four
channels and 64,000 repeated-hold cases. In a separate selector/Init sweep
over all 1,596 phase positions, the number of differing cases fell from
30,792 to 8 of 76,608 (543,265 to 1,132 differing waveform clocks). The
remaining eight and the one- to four-clock holds are not solved by this
change. Older short-Init counts above describe the previous revision.

A same-clock switch back to the original slow source at Init entry now
cancels the two adjacent in-flight edges while retaining the non-borrowing
counter effect. The former eight selector/Init differences are gone:
`--short-selector-init-test` strictly compares 76,608 cases and 15,742,944
clocks. This covers one initial switch and at most one switch during Init;
additional same-clock switches and Init holds of one to four clocks remain
separate unresolved cases.

RMT scope note: the current high-level player initializes POKEY in running
state and its optional command-7 two-tone writes select SKCTL `03` or `8B`;
both keep Init disabled. The mono and stereo player tests check this while
alternating the commands. Thus the outstanding one- to four-clock Init
cases concern the shared POKEY/SAP emulation and are not exercised by these
RMT player writes. This does not establish sample-exact RMT playback:
the PCM phase discrepancies and player/tuning limitations documented above
remain separate open work.

A slow-to-fast joined switch one clock before the slow output edge now
retains the already counted pulse and its pending output events. With slow
phases aligned to the optional reference, strict waveform comparisons cover
10,368 cases with subsequent AUDF writes, 5,184 with a high-pass filter, and
10,368 with AUDF writes immediately before the switch. These checks do not
establish hardware or PCM equivalence, and rapid mode reversals remain under
investigation.

A fast low-channel borrow can also survive an immediate return from the
joined fast configuration to independent slow timers. The strict rapid-return
check compares 108 aligned cases for both pairs and slow sources, with a
one-to-three-clock fast interval. Broader rapid reversals still have known
reference differences; this test does not establish their complete behavior.

The rapid return also preserves a low-byte wrap and the high event already
in flight when the switch occurs on the next clock. The reference checks
include 144 aligned return cases and 216 additional cases with AUDF writes
up to five clocks after separation. Other rapid transitions remain unresolved.

When the joined fast countdown has an unambiguous high-byte phase, a rapid
return now retains that phase away from an in-flight slow edge. Reference
checks cover 108 additional returns with a nonzero high frequency and 648
cases with subsequent AUDF writes. Other routing and timing cases remain
unresolved.

A slow-to-fast join followed by an immediate return before any POKEY clock
now restores the original independent timer counts for the covered edge.
Reference comparisons include 10,368 cases with subsequent AUDF writes and
5,184 cases with a high-pass filter. This same-clock interface case does not
establish the behavior of all rapid changes made by a 6502 player.

When the joined fast countdown has an unambiguous low and high phase, both
are now preserved when returning to independent slow timers away from a
pending slow edge. Reference checks include a four-clock fast interval and
subsequent AUDF writes. Other configurations still need verification.

When the fast low byte wraps at separation without a simultaneous high
borrow, its pending waveform event and the high-byte slow phase are now
retained. A local sweep covering the aligned edge reports no waveform
differences across 8,640 rapid-return cases; other phase patterns still
produce differences and require further work.

For the minimum-period high timer, a pending fast-pair reload now masks the
nearby slow edge after separation when the modeled countdowns identify that
case. The optional reference test covers 109 aligned cases, including a four-clock
excursion. Frequency writes
during the excursion and other edge phases remain incompletely modeled.

When an AUDF write occurs during that fast excursion, the high timer now
retains its countdown rather than reloading the newly written frequency at
separation. The reference check covers 432 such cases; other timing and
frequency combinations remain to be verified.

Longer rapid-separation comparisons revealed that the wrapped low timer had
already advanced by three fast clocks before its event. Its remaining slow
count now reflects that advancement. Four strict reference checks compare
35,000 clocks per case, covering a complete wrapped period on both slow
clock sources, both channel pairs and later AUDF writes.

When a fast pair separates one clock before a slow edge, its pending low
wrap and high event survive without a duplicate high transition. The strict
reference checks include a four-clock fast interval and compare 35,000
clocks, including later AUDF writes. Other edge combinations remain open.
A separate local 35,000-clock filter diagnostic for this transition reduced
18 mismatching cases to five, each differing for three clocks. This was a diagnostic rather than a strict passing filter test;
the subsequent correction and strict checks are described below.

The already committed fast high event now samples the active filter before
its waveform event after separation, and does not sample a second time.
Strict reference checks cover all eight AUDC modes for 35,000 clocks per
case, with and without subsequent AUDF writes. Filter enable transitions
and other routing histories remain separately constrained.

Enabling the high-pass filter after the fast high event has passed its
sampling clock no longer causes a late sample when the event reaches its
output. Strict reference checks cover enabling it before and after the
separation across eight AUDC modes and 35,000 clocks per case; unrelated
filter toggling sequences still require broader verification.

For a committed high event, a filter disabled at separation and immediately
re-enabled retains its pending sample; if it remains disabled through the
next clock, that sample is suppressed. A strict 35,000-clock reference check
covers re-enable delays of zero to seven clocks across all AUDC modes.

A local real-song diagnostic now isolates each channel at the DAC sampling
point, leaving timers and filter routing active, and compares each voice and
the full mix against ASAP. For one ASMA module, the first 250 register rows
matched while the 5-second mix envelope correlation was -0.581; individual
voice envelope correlations were 0.998–1.000. The correlation between voices
1 and 3 was -0.333 in Sauti and +0.327 in ASAP. The estimated `--init-trace`
changed those to +0.335 and +0.327 and the mix envelope correlation to
+0.986. This is evidence of a startup-phase difference, not a hardware
measurement or justification for changing production initialization. Repeat
with a locally supplied mono module and locally built reference tools:

    python3 tests/probe_atari8_rmt_pcm_voices.py /path/to/song.rmt \
        /path/to/asapscan /path/to/asapconv build/rmt-regression/registers \
        --seconds 5 --timed-writes

Add `--init-trace` only for the estimated-initialization diagnostic. The
script validates the corresponding initial register rows first and does not
bundle music, reference binaries or rendered audio.

The local ASAP revision used above disables muted channel timer scheduling
during its 6502 initialization, then resumes channels at cycle zero. Sauti's
deterministic reset keeps its timers running; matching ASAP startup phase by
adding preroll alone therefore does not prove a hardware correction. On the
real-song example, the estimated `--init-trace` and a 35,568-clock silent
preroll produced identical PCM in this setup. Three strict digital POKEY
startup sweeps at this revision match the independent c012294 reference over
25,344,000 waveform clocks after manually aligning the slow-divider phases;
that alignment and the sampled cases limit the conclusion.

The optional real-module POKEY probe captures every register write performed
by the native RMT player and applies it in order to the separately supplied
c012294 model. It compares all four waveform latches and two filter latches
at every PAL clock, for mono or stereo, under the default or experimental
staggered write schedule. `--align` manually aligns the initial slow-divider
phases; without it the diagnostic uses Sauti's native reset. `--strict`
fails on any digital mismatch. The optional regression runs generated mono
and stereo modules with both schedules:

    build/rmt-regression/rmt-pokey-reference /path/to/song.rmt 8867235 \
        --align --timed-writes --strict

On the current code, three local mono modules and one stereo module each
matched the reference for five seconds with manual alignment and staggered
writes, including their captured player writes. This is a comparison of the
same Sauti-produced writes, not a proof of the reference player's timing,
physical power-up phase or PCM equivalence. With native reset and no manual
alignment, the real mono example produces digital mismatches; it must not be
reported as passing the aligned test.

A single AUDCTL write that changes the shared slow divider and selects an
independent fast channel now retains an old-divider pulse already in flight.
Strict reference sweeps cover both fast channels, both old dividers, all eight
AUDC modes, prior AUDF writes and a high-pass filter. In 59 local ASMA modules
with sampled divider changes, this removed the digital waveform mismatches in
three songs after manual phase alignment; one retains a separate filter
difference. No other compared latch worsened in that five-second sample.
With native reset and default writes, a 59-module PCM A/B changed 67.7% of
one song's samples; the 100-ms envelope correlations against ASAP changed
from 0.9992009 to 0.9992044. This does not establish hardware or PCM parity.

### RMT POKEY: independent channel 1 clock and filter 2 — 2026-12-07

The independent fast clock of channel 1 no longer disables early sampling
of filter 2, whose source and clock are channels 2 and 4. Routing stability
is checked per filter; changing channel 1's clock invalidates filter 1's
history only. Linked-pair and experimental slow-IRQ restrictions remain.

The optional `--fast-source-filter-test` compares 1,536 configurations with
the separately supplied c012294 reference: both slow dividers, both channel
3 clock modes, all eight source AUDC modes, four source/clock AUDF values,
steady clocks, a channel 1 clock round-trip and delayed experimental STIMER.
After a 1,000-clock warm-up, 4,608,000 filter clocks agree exactly; the prior
code differed on 31,364 clocks. Source and clock waveforms are also checked.
The ordinary POKEY unit test checks the same wiring independence without
reference software over 144 configurations and 288,000 paired clocks.

In four local ASMA modules compared for five seconds with manually aligned
divider phases and staggered writes, no compared latch worsened. A mono
module's 942 filter-2 differences became zero, leaving all six digital
outputs equal; a stereo module's second-chip filter-2 differences fell from
3,339 to zero. That stereo module retains its separate filter-1 differences
(66,216 and 60,810 clocks). The other two modules retain zero differences.
These checks compare identical Sauti-produced writes; they do not establish
physical startup phase, original-player write timing or PCM equivalence.

Leak-enabled host regression also exposed a missing input close in the
`late_sequence_error` test after an expected failed decoder open. The test
now releases that caller-owned memory input; decoder ownership rules and
production allocation code are unchanged.

Validation: the full self-contained RMT suite passes with ASan/UBSan and
`ASAN_OPTIONS=detect_leaks=1`, including the new independent-clock unit test
and the corrected host test. The new optional reference test and selected
existing filter, STIMER and divider-switch checks also pass with sanitizers;
linked-fast filter diagnostics retain zero differences in their sampled
cases. Strict C99, shell syntax and whitespace checks pass.

### RMT POKEY: fast source sampling for filter 1 — 2026-12-07

Early sampling now also covers filter 1 when its independent source,
channel 1, uses the fast clock. A source clock change does not invalidate
the filter clock's pending sample. When source and filter clock both run
fast, their committed sample also survives delayed experimental STIMER;
the previous guard remains for a slow source with a fast filter clock.
Linked-pair, two-tone and experimental slow-IRQ restrictions remain.

The optional `--fast-first-filter-test` covers 1,536 configurations and
4,608,000 compared filter clocks after warm-up: the previous code differed
on 529,066 clocks, the new code on zero. The separate
`--fast-first-filter-stimer-phase-test` sweeps 114 reset offsets, both slow
dividers, both channel 3 clock selections, eight source AUDC modes and
source/clock AUDF values 0/1: 14,592 cases and 7,296,000 compared clocks
agree exactly with the separately supplied c012294 reference. Source and
clock waveforms are checked independently of the filter latch.

The self-contained unit test includes two 64-clock synthetic oracle traces
(AUDC $4f/$af, AUDF1=0, AUDF3=1, AUDCTL=$64), following a 1,000-clock warm-up
with STIMER at observation clock 17. They pack source, clock and filter
outputs; no external music or reference code is bundled. Divider phases are
manually aligned in the reference checks, and these results do not prove
physical reset behavior, original-player write timing or PCM equivalence.

A paired before/after comparison of the 59 local ASMA modules selected for
slow-divider changes found seven improved modules and no worsened latch.
All 59 now have zero differences in all four waveform and both filter
latches on each active chip over their first five seconds (8,867,235 PAL
clocks per module), with manual divider alignment and staggered writes.
Before this step 52 had zero differences. The comparison replays the same
native player's writes into c012294, not a separately executed original
player; longer playback, other modules, native reset and PCM remain separate
validation tasks.

Validation for this step: the full self-contained RMT regression passes with
ASan/UBSan and leak detection. New first-filter tests, the previous
second-filter test and selected existing slow/fast filter, divider, STIMER
and linked-pair checks pass with sanitizers; the sampled linked-fast STIMER
diagnostics retain zero differences. Strict C99, shell syntax and whitespace
checks also pass.

### RMT PCM: separate sample/envelope metrics — 2026-12-07

`probe_atari8_rmt_pcm_ab.py` now reports per-channel PCM sample correlation,
100-ms RMS-envelope correlation, RMS levels of both Sauti outputs and the
reference, and the fraction of samples changed by a candidate. `--json`
saves these metrics with explicit compared/skipped/error states; silence has
undefined correlation (`null`), not a perfect score. `--list` also prints the
sample correlations and RMS. No module or PCM data are stored in the report.

`--timed-writes` applies the staggered write schedule to BOTH Sauti renderers;
the default applies neither. The report records requested write timing and
`renderer-default` startup, not independently verified initialization inside
an arbitrary supplied executable. Reference conversion is unchanged. For
example, using local executables and music:

    python3 tests/probe_atari8_rmt_pcm_ab.py /path/to/corpus \
        /path/to/baseline-renderer /path/to/candidate-renderer /path/to/asapconv \
        --seconds 5 --jobs 2 --timed-writes --json /tmp/rmt-pcm-metrics.json

A five-second comparison of the 59 local slow-divider modules (76 output
channels), using baseline `fd39268` versus the local first-filter correction,
with the standard renderer's native startup and no phase alignment, yielded:

| Sauti write schedule | Compared modules | Channels with changed PCM | Envelope correlation delta > +0.01 | Delta < -0.01 | Mean envelope correlation delta |
| --- | ---: | ---: | ---: | ---: | ---: |
| Simultaneous | 59 | 11 / 76 | 0 | 0 | -0.000160244 |
| Staggered | 59 | 11 / 76 | 0 | 2 | -0.000519011 |

Mean deltas exclude channels with undefined envelope correlations.

The staggered cases with decreases were the second output channels of local
modules 01906 (-0.010017) and 01918 (-0.017116). They remain open PCM
comparisons, not successful fidelity tests. Digital c012294 latch agreement
with manually aligned phases does not establish ASAP PCM equivalence under
native reset: initial phase, write timing, sampling timebase and analog/mix
models still need separate controls. These measurements do not identify a
single cause and do not justify adjusting production reset to maximize an
envelope correlation. The next comparison needs equivalent initial state,
register-write timestamps and sample timing before attributing PCM errors.

Seven A/B diagnostic tests cover inversion (unchanged envelope but negative
sample correlation), silence/stereo, both requested schedules, JSON output,
reference errors and skipped modules. Existing PCM metric/alignment/voice
diagnostic tests also pass (15 tests total), as do Python compilation and
whitespace checks. No production decoder or startup behavior changed in
this measurement step.

### Shared RMT/SAP regression gate — 2026-12-07

RMT and SAP are developed together. A shared POKEY/PCM/reset/clock change
needs both the native RMT-player checks and SAP checks; neither path alone
establishes compatibility of the other. The format-specific work remains
separate: RMT instruments/sequencing and SAP guest CPU/interrupt scheduling.

    make test-atari8-rmt-sap
    make test-atari8-sap

The first command runs both self-contained suites; the second runs SAP only.
Both use ASan/UBSan, with leak detection enabled by default in the combined
gate. The SAP suite uses synthetic programs and register streams, covering
B/C/D/S execution, R playback, seek/repeat, 200 independent concurrent sessions
in ten threads, and the MaktabaSauti adapter/host with an explicit registry.
It is not a ThreadSanitizer run or real-song PCM conformance measurement.
Default-registry integration has its separate existing target,
`make test-maktabasauti-sap`.

The SAP suite passed on the pending first-filter POKEY correction, whose
RMT and optional digital-reference regressions also passed. Future shared
changes should retain this paired gate and record PCM/reference results
separately for the two formats.

### Paired native RMT / executable SAP PCM diagnostic — 2026-12-07

`probe_atari8_rmt_sap_pcm.py` converts a local RMT to SAP with a separately
supplied ASAP build. Before running Sauti, it renders both inputs through
ASAP and requires byte-identical PCM with equal channel count, sample rate
and duration. A failed conversion check is an error, not a comparison or
an implied Sauti regression. Only then does it compare native RMT and
executable SAP against the common reference at 48 kHz.

    python3 tests/probe_atari8_rmt_sap_pcm.py /path/to/song.rmt \
        /path/to/rmt-raw-renderer /path/to/sap-wav-renderer /path/to/asapconv \
        --seconds 5 --json /tmp/rmt-sap-paired.json

The renderers are built from `render_atari8_rmt_pcm.c` and
`render_atari8_sapb.c`. Defaults are preserved. Optional `--timed-writes`
affects native RMT only; SAP executes the converted guest player and keeps
its renderer's default scheduler. JSON distinguishes the routes and records
sample/envelope correlations, RMS, direct RMT/SAP sample correlation and
the fraction of samples differing between routes. It contains no music,
player code or audio. These are measurements, not pass thresholds for PCM
fidelity, initialization or hardware timing.

With core revision `1466622`, four local modules (06321, 00799, 01953 and
02494, mono and stereo) passed the conversion check for five-second clips,
with both native-RMT write schedules. The SAP result stayed identical across
those schedule requests, as required. The difficult mono module 06321 had
RMS-envelope correlations against ASAP of -0.650272 (native RMT default),
-0.581366 (native RMT staggered) and -0.562372 (SAP). The RMT/SAP default
sample correlation was -0.818814. Thus the remaining PCM issue is visible
through both playback routes; these tests do not isolate its cause to the
native sequencer, guest CPU, initialization, timebase or mixer.

Five synthetic paired-diagnostic tests cover reference-conversion equality,
WAV shape rejection, route labels, silence, schedule separation, conversion
failure before Sauti runs and malformed native PCM. They are part of the
SAP regression gate. External reference binaries, converted players and
music remain local and are not linked into the library.

Validation: the full self-contained SAP suite passes with ASan/UBSan and
leak detection, including B/C/D/S/R, adapter/host and concurrent sessions.
All 20 paired/A-B/PCM metric, alignment and voice diagnostic tests pass;
Python compilation, shell syntax and whitespace checks also pass. No
production RMT/SAP decoder behavior changed in this diagnostic step.

### Playback write capture / same-INIT replay control — 2026-12-07

`trace_atari8_rmt_writes.c` captures successful native-player POKEY writes
after normal open, with either simultaneous or experimental staggered writes:

    /path/to/rmt-trace /path/to/song.rmt 250 --timed-writes > /tmp/native-events.txt

Rows contain `elapsed_master_clocks hex_address hex_value`. A write at N
occurs after N clocks and before the next POKEY tick. INIT/reset is excluded;
the trace is not a hardware-state checkpoint. The tool bounds file size,
duration (120 seconds) and event count, and reports errors on stderr.

For SAP, use `trace_atari8_sapb.c` with `--writes` and extract the cycle,
address and value columns from W rows into the same three-column format.
`render_atari8_sapb.c --frame-restart --replay-writes=PATH` reuses normal
SAP INIT but bypasses subsequent CPU execution. This existing replay mode
supports mono SAP-B and D200–D208 writes only; stereo, other registers and
other timing experiments are rejected. Native captures are therefore not
universally replayable by this renderer. The frame-restart control is
distinct from default SAP playback.

The SAP trace snapshot previously read `poly[2]` and `poly[3]` outside the
two-element array. Trace version 2 reports the actual poly4, poly5 and shared
poly9/17 state. A synthetic mono/stereo regression checks the snapshot shape;
another requires bit-identical PCM between guest execution and captured-write
replay with the same INIT. A native-RMT control checks logical-write equality
and timestamp ordering for both schedules. All three are in the sanitizer SAP
gate; they require no external music or emulator. Omitting playback writes
must change PCM in the synthetic replay control. The full SAP suite and all
three capture/replay tests pass under ASan/UBSan with leak detection; the
24 existing RMT PCM diagnostic tests also pass.

Local five-second control for mono module 06321: SAP capture/replay produces
identical PCM (240000 frames). Native staggered RMT and SAP each emit 2250
writes with identical address/value order, but their first nine timestamps
are respectively `37,41,53,57,69,73,85,89,93` and
`34,39,54,58,70,74,86,90,94`. This is not a uniform phase offset.
Replaying the native timestamps from the same SAP INIT changes 7.3704% of
PCM samples, while envelope correlation against ASAP stays approximately
-0.7113 for both controls. These measurements do not establish hardware
initialization or general player timing; they provide no basis for changing
production reset or fitting a global timing offset.

### LZSS POKEY: initial explicit LZSS16 profile — 2026-12-07

RMT, executable SAP, SAP-R, LZSS POKEY, VGM POKEY and the initial MPT family
layout/bank/control layer share a regression gate:

    make test-atari8-pokey-formats

The old `test-atari8-rmt-sap` name aliases this gate. To run only LZSS:

    make test-atari8-lzss

`atari8_lzss16.h/.c` implements an independent streaming decoder for the
current mono nine-register `-6` profile of
[dmsc/lzss-sap](https://github.com/dmsc/lzss-sap). Each successful `next`
returns AUDF1,AUDC1,...,AUDCTL bytes. Input is borrowed; history is fixed-size,
with no allocation. The caller must impose a nonzero register-frame limit.
Flag-byte interleaving, constant streams, initial literals, overlapping
copies, 256-byte matches and history wrap are covered. Invalid history
references, incomplete tokens and EOF with pending copies fail without
exposing a partially decoded frame. EOF/errors are sticky; failed open
leaves the previous state unchanged. A deterministic 4096-input malformed
stream exercise checks bounded completion and stable error outputs.

This profile has no signature, clock, duration or compression-parameter
header. Selection is explicit; successful decoding cannot identify a file
or prove it belongs to this profile. Old `-x`, 8/12-bit/custom profiles,
stereo and ambiguous `-e` termination are outside the current API. Some
truncations can look exactly like a valid shorter stream and cannot be
detected without external length/integrity information.

Synthetic tests reconstruct register frames, wrap them in SAP-R with an
explicit PAL/NTSC/frame-rate policy, and require sample-for-sample PCM
equality with the original uncompressed frames. Tests cover 48 kHz PAL,
22.05 kHz NTSC/FASTPLAY and both mixer settings. The clock, reset and sound
model are the existing shared implementation. Equality here verifies the
compression/playback connection, not fidelity against hardware. The public
adapter described below now reuses this playback path; compressed audio
streaming and the other wire profiles remain future work.

Optional independent compatibility test (synthetic data only):

    LZSS_SAP_ENCODER=/path/to/lzss make test-atari8-lzss

This generates 20 constant, periodic, long-run, random and mixed register
sequences (2–800 frames), compresses them with the supplied `-6` encoder,
and checks every decoded byte and EOF. AUDC inputs are already canonical;
the reference compressor otherwise rewrites some values. No reference
source/binary is distributed or linked. Reference source snapshots used
locally: `src/lzss.c` SHA-256
`4a5cb226a4510f690f737691276d4686a969b37c5a394d2506ed6499aaf7c6c1`,
`asm/playlzs16.asm` SHA-256
`63bb85869b8c0c8cac9607990252fca69bbd6efcbd393d9dfa0031038027a2ad`.

Validation: the full RMT + SAP + LZSS gate passes with ASan/UBSan and leak
detection, including all 20 optional compressor comparisons. Strict C99,
Python/shell syntax and whitespace checks pass as well.

### Explicit public LZSS POKEY playback — 2026-12-07

`maktabasauti_lzss_pokey.c` registers `lzss-pokey-experimental` in the default
MaktabaSauti registry. Its probe always returns zero, including with a
`.lz16` hint: callers must force the codec and provide the profile and clock.

```c
maktabasauti_option_t options[] = {
    {"lzss.profile", "lzss16"},
    {"lzss.clock", "pal"}
};
/* Set params.io, struct_size and abi_version as for other decoders. */
params.codec = "lzss-pokey-experimental";
params.options = options;
params.option_count = sizeof options / sizeof options[0];
```

Optional `lzss.fastplay` selects 1–32767 scanlines per register frame
(default 312 PAL / 262 NTSC). `sample_rate` takes precedence over
`lzss.sample_rate`; both support 8000–192000 Hz. `lzss.frame_limit` is
1–1000000 register frames, default 30000; it is not a PCM-frame limit.
Compressed input is limited to 8 MiB. A count/validation pass precedes exact
allocation and decompression into a temporary SAP-R image. The existing
SAP adapter then owns a copy; temporary memory is released before open
returns. This is bounded full-buffer opening, not compressed streaming
audio. Metadata is unavailable. Unsupported profiles and resource limits
return UNSUPPORTED_FEATURE, invalid options INVALID_ARGUMENT and malformed
compressed data CORRUPT_DATA.

PCM reads, sample-exact seek, reset, EOF and `loop=on|off` delegate to the
same SAP backend. SAP scheduler/subsong options are not forwarded. Seek
retains the SAP work budget (600 seconds of PCM from the beginning).
Tests compare full PCM against uncompressed SAP-R for PAL/NTSC and default
and custom FASTPLAY, including destruction of the original compressed
input after open. They cover seek after EOF, out-of-range seek preserving
position, reset, whole-song repeat, zero-size read, option validation,
corrupt data, frame caps and required-allocation failure cleanup.

The self-contained LZSS gate includes the explicit-registry host test;
`make test-maktabasauti-lzss` additionally builds the full default registry
and checks forced opening and rejection of automatic detection.

Validation: the full three-format gate (RMT + SAP + LZSS), including repeat
and the 20 external-compressor comparisons, and the full default-registry
test pass with ASan/UBSan and leak detection. Strict C99, shell/Python
syntax and whitespace checks pass.

### VGM POKEY: initial single-chip playback — 2026-12-07

`atari8_vgm.h/.c` and `maktabasauti_vgm_pokey.c` add a fourth family to the
shared POKEY/PCM work. The registered experimental codec
`vgm-pokey-experimental` recognizes uncompressed `Vgm ` headers with a POKEY
clock. This is a POKEY-only subset, not a general VGM renderer.
Wire reference: [VGM 1.71 specification](https://github.com/vgmrips/vgmplay-legacy/blob/master/VGMPlay/vgmspec171.txt).

Supported versions are 1.61, 1.70 and 1.71. The parser bounds relative data
and EOF offsets and scans the complete command stream before opening.
Supported commands are `BB` register writes, `61`, `62`, `63`, `70..7F`
waits and `66` end. Header total samples, when nonzero, must agree with the
parsed waits. Each write must be supported by the existing POKEY model.
Other declared chip clocks, dual-POKEY flags/writes, extra headers, volume
modifiers, unknown commands, wait overrides, DAC and data blocks are rejected.
VGZ/gzip is unsupported. GD3 tags and loop metadata tags are not exposed.
Playback defaults to one pass; `vgm.loops=N` enables finite native loops
as described below. `loop=on` still returns UNSUPPORTED_FEATURE.

Waits use a cumulative 44100 Hz timeline. Each event is applied at the first
integer POKEY clock boundary at or after its timestamp (less than one master
clock of quantization), avoiding drift from separately rounding short waits.
The header's integer clock is preserved, including 1789772 Hz. Output length
is floor(total VGM ticks * output rate / 44100); the final partial output
sample is discarded. `atari8_pcm_init_clock` adds explicit-clock integration;
the existing PAL/NTSC API keeps its original clock restrictions and output.

The adapter owns its input, reports mono S16, and supports exact replay seek
and reset. `sample_rate` takes precedence over `vgm.sample_rate`; supported
rates are 8000–192000 Hz, default 48000. Limits are 8 MiB input, two million
commands, one hour of waits, integer clocks 192000–20000000 Hz and seek
targets up to 600 seconds from the beginning. Limits and unimplemented
features return UNSUPPORTED_FEATURE; malformed streams return CORRUPT_DATA.
Invalid options return INVALID_ARGUMENT. EOF follows the normal valid-prefix
contract. No reference emulator code or music is bundled.

    make test-atari8-vgm
    make test-maktabasauti-vgm
    make test-atari8-pokey-formats

Synthetic tests cover four clocks and four output rates, PCM against direct
per-cycle execution of known writes, 1000 one-tick waits versus one long
wait, all supported wait encodings, EOF, exact seek/reset, truncations,
4096 generated malformed streams, duration/seek limits, required-allocation
failures, input ownership and public automatic opening. They measure shared
model consistency and timing, not agreement with a physical POKEY or an
independent VGM player. Real-file/reference validation remains outstanding.

Validation: the full four-format RMT/SAP/LZSS/VGM gate, including 20 optional
LZSS compressor comparisons, and the full default-registry VGM test pass
under ASan/UBSan with leak detection. Strict C99, shell syntax and whitespace
checks pass. No RMT/SAP/LZSS reset or clock defaults were changed.

### Finite native VGM loops — 2026-12-07

`vgm.loops=0..1000000` selects additional passes from the native loop point,
default zero. The intro runs once. The relative loop offset must identify
a command boundary before the sound-data end. Nonzero declared loop length
must match parsed waits; zero means calculate it. A loop without elapsed
time can be inspected/played once but cannot be repeated. Files without
a loop cannot enable repeats. Invalid loop offsets/count metadata are
CORRUPT_DATA; missing/zero-time loops and expanded-work limits are
UNSUPPORTED_FEATURE. Invalid option values are INVALID_ARGUMENT.

Loop jumps preserve POKEY timers, noise, filter history, PCM integration
and DC-block state. Cumulative 44100 Hz time and master-clock fractions
continue across jumps. Length is floor((first-pass ticks + extra passes *
loop ticks) * rate / 44100). Reset and sample-exact seek retain the requested
repeat count. Infinite `loop=on` and advisory loop-base/multiplier behavior
remain unsupported; the explicit count determines finite playback.

The one-hour and two-million-executed-command budgets apply after expanding
the requested repetitions, not only to the source file. Native
`atari8_vgm_set_loops` can configure a freshly opened/reset state before
playback; failed configuration leaves state unchanged.

Sixteen synthetic configurations (two clocks, two rates, 0/1/3/17 additional
passes) require byte-identical PCM and EOF versus manually unrolled command
streams. Tests also cover seek into a later pass, reset, invalid offsets
inside operands, wrong loop duration, zero-time loops, duration and command
budgets, public option errors and default-registry propagation of the count.
No shared RMT/SAP/LZSS core or clock/reset behavior changes in this step.

A further control repeats a one-tick loop 1000 additional times at 8,
44.1 and 192 kHz and compares all samples/EOF with the unrolled stream.
This verifies fractional timing when an individual pass is shorter than a
PCM sample. Full VGM native/adapter tests and the full default-registry
test pass under ASan/UBSan with leak detection; C99, shell syntax and
whitespace checks pass. The four-format gate remains available for shared
changes; only VGM-specific code changed after baseline commit `704a469`.

### Fifth family: Music ProTracker layout and sample banks — 2026-12-07

The active scope is fixed at five families: RMT, SAP, LZSS POKEY, VGM POKEY
and MPT. No additional replay families are planned now at the user's request.
MPT includes standard `.mpt`, DoublePlay `.mpd`, sampled `.md1` (D8/D15)
and `.md2` (D8), with banks treated as components rather than extra families.
See the [MPT variant matrix and remaining work](../../../../docs/MPT_COMPLETENESS_PLAN.md).

`atari8_mpt.h/.c` provides allocation-free, borrowed layout views, bounded
track-entry reads, compact and historical padded-track storage, D8/D15 bank
tables and explicit pair binding. Variant selection is required; the parser
does not guess playback mode from shared binary structure. A missing bank
for MD1/MD2 returns NEEDS_SAMPLES. MD2+D15 and banks attached to ordinary
MPT/MPD are rejected. Raw pattern/instrument spans are not proof that their
commands are playable. No MPT PCM renderer or public codec is registered yet.

    make test-atari8-mpt
    make test-atari8-pokey-formats

Synthetic checks cover all declared variants, both save layouts and markers,
shared pointers, bank pairing, bounds, truncation and 4096 mutations each of
music and bank data. Local tests also parsed two ordinary MPT modules
(including the six-byte padded save), an MD1+D15 pair and an MD2+D8 pair.
These are layout checks only. The control and envelope components have their
own validation below; frequency effects, sample timing and the POKEY/PCM
connection remain separate work.

Validation: the full five-family gate passes under ASan/UBSan with leak
detection, including the existing 20 LZSS compressor comparisons. MPT's
contribution is explicitly layout/bank validation only; MPD and MD1+D8
pairing currently have synthetic coverage. The four local music modules
and two associated banks also pass layout/pair checks under sanitizers.
Strict C99, shell syntax and whitespace checks pass.

### MPT 2.4 control sequencing — 2026-12-07

`atari8_mpt_sequence.h/.c` adds one-call-at-a-time control state and channel
events: pattern/order loading, raw notes and wrapping transposition,
instrument selection, spacing, attenuation, tempo, early pattern break,
explicit stop and track jumps. Pattern loading and row decoding are distinct
calls; rows decode channel 3 through 0. Byte timers and pattern cursors
retain the original signed/unsigned branching behavior. Missing patterns
hold existing instrument state. Pattern FE means no new note, not silence.
Instrument selection clears prior attenuation within the same command group.

The engine borrows a parsed module, requires a finite call cap, and bounds
zero-time jump cycles and control-prefix chains. Failed steps leave state
and output unchanged. Pattern entry points may overlap/share tails; the
next entry pointer is not a pattern-length delimiter. Reads remain within
the module image. Logical track lengths are separate from physical padded
saves; historical missing logical bytes are treated as FF. Reads past
logical track bounds are rejected rather than reading unrelated memory.

This layer emits final snapshots/flags; it performs no instrument synthesis,
sample triggering, POKEY writes or PCM rendering. MD1/MD2 still need banks
for eventual audio playback. EOF follows an explicit stop or the opt-in
finite-end policy below; automatic lengths/subsongs, instrument effects,
DAC timing and playback remain open.

Optional original-code comparison, with externally supplied source:

    mkdir -p /tmp/mpt-reference
    xasm /path/to/original/mpt.asx -q \
        -o /tmp/mpt-reference/mpt.obx -t /tmp/mpt-reference/mpt.labels
    MPT_REFERENCE_DIR=/tmp/mpt-reference make test-atari8-mpt

The probe loads the assembled original into Sauti's SAP machine and compares
timer, row, next position, active state and per-channel pattern, transpose,
cursor, spacing, skip counter, instrument, pitch, attenuation and instrument
address after each call. It disables sampling and PCM calculation. This
compares native music control with original guest code, not independent CPU
accuracy, bus timing, instrument output or PCM fidelity. External player
bytes, assembler output, sample banks and music are not bundled.

47 deterministic synthetic cases match for 46091 calls, 5126 decoded rows
and 3652 pattern loads. They cover shared tails, cross-channel jumps, padded
saves and unusual zero/signed-byte timers. Two local MPT modules and an MD1
module each match for 10000 calls; an MD2 module matches for 3456 calls,
after which its next order exceeds the bounded logical track in strict mode.
The explicit finite policy below can end before that read; automatic length
selection still needs work before public audio integration.

The self-contained MPT layout/bank/sequence tests, the optional 47-case
original-code comparison, and all four bounded local comparisons pass
under ASan/UBSan with leak detection. Strict C99, Python/shell syntax and
whitespace checks pass. No shared POKEY/PCM or RMT/SAP/LZSS/VGM changes
were made; the existing five-family gate includes these new MPT tests.

### Finite MPT track end and module tuning banks — 2026-12-07

`atari8_mpt_sequence_set_end_policy` selects STRICT (default) or TRACK0 in
a fresh sequence. TRACK0 recognizes normal fallthrough after the last entry
of track 0, waits through the final row timer, then returns EOF before the
next order load. It does not execute another player call, clear channels,
advance counters or publish another frame. Only playing/end_reason change.
EOF wins over a call cap reached exactly at the valid endpoint. Explicit
driver stop remains a separate reason and retains its clearing semantics.

Pending fallthrough is recorded before the byte index wraps, so 128-entry
tracks work even though next_position is zero. Larger primary tracks cannot
select TRACK0. Explicit jumps outside tracks and shorter secondary tracks
remain errors, while a backward jump remains a time-progressing loop. This
is a finite playback policy, not evidence that the guest driver stops at
the boundary. The original code is compared only through the last valid
call; it is deliberately not executed beyond that boundary. In this mode
the local MD2 completes after 3456 matched calls. Strict behavior is unchanged.

The parser's earlier `instrument_names` field was incorrectly named. The
256 bytes at file offset C6 are four 64-byte frequency banks read by the
original CZEST routine, not names. The field is now `frequency_tables`;
`atari8_mpt_frequency` selects a bank and masks pitch to six bits, returning
the module's raw byte. It preserves custom tuning data but does not yet
implement instrument effects, bass pairing or PCM.

The optional oracle now compares each bank against original CZEST for all
256 pitch bytes before resetting control state. 54 synthetic cases match
for 51274 control calls, 6175 rows, 3677 order loads and 55296 frequency
lookups. Four local examples additionally match control and 1024 lookups
each (MD2 stops at the explicit finite boundary). Sampler and PCM calculation
remain disabled. Native/parser/optional-reference tests pass under ASan/UBSan
with leak detection, including exact-cap EOF, state retention, malformed
jumps, shortened channels and byte-index wrap. This step changes only MPT;
no shared POKEY/PCM or other format behavior changes.

### MPT instrument envelope execution — 2026-12-07

After pushed baseline `dcd08be`, `atari8_mpt_envelope.h/.c` adds per-call
volume/control envelope execution. It consumes the sequence channel snapshot
and note/stop flags, traverses sixteen two-byte steps, preserves byte-wide
attenuation and original SPRVOL=0x10 masking, and applies cached-period tail
fade after the envelope. New notes retrigger; instrument selection without
a note retains cursor and cached fade, while reading the newly selected
instrument. Missing instrument data produces zero contribution without
inventing a retrigger. Zero fade period disables fade; low volume stops at
zero without decrementing the distortion bits.

Actions 1..7 and their selected parameter bytes are emitted as descriptors.
They are not executed yet: frequency/modulation, RANDOM-dependent effects,
cross-channel controls, sample playback and PCM remain outstanding. The
envelope output is not a complete register renderer. Reads are bounded by
the module image rather than inferred span boundaries, and failed ticks
preserve state/output. Stop outputs zeros while retaining the original
zero-page cursor/AUDZER semantics internally. Finite EOF adds no tick.

The optional original-code probe now compares envelope volume, cursor,
fade period/counter and AUDZER for each channel after each call. An
instruction observer records the original action and A-register parameter
before AKJMPZ, independently checking native descriptors. Tests include all
seven actions and eight slots, attenuation/borrow cases, fade periods
0/1/2/255, note retrigger, selection without a note, absent instruments,
stop, unused/truncated parameter bytes and image bounds. The sampler is
disabled; this is not sampled MD1/MD2 validation or audio fidelity.

452 deterministic cases match 121805 player calls, 17951 rows, 4197 order
loads, 462848 tuning lookups and 487220 per-channel envelope ticks. The
standard gate remains `make test-atari8-mpt`; an externally assembled player
enables these comparisons with `MPT_REFERENCE_DIR`. No reference player or
music is bundled, and the active scope remains five POKEY families.

The full MPT gate and the 452-case comparison pass under ASan/UBSan with
leak detection. Three local modules match 10000 calls each, and a fourth
MD2 matches through its finite boundary at 3456 calls: 133824 additional
per-channel envelope ticks with sampling disabled. Strict C99, Python/shell
syntax and whitespace checks pass. No shared POKEY/PCM or other format
behavior changes in this component step.

### MPT instrument frequency/register values — 2026-12-07

After pushed baseline `cb2d6ef`, `atari8_mpt_instrument.h/.c` combines four
envelopes with frequency state. It executes all eight modulation modes,
transpose steps/delay, seven envelope actions, AUDCTL contributions,
reverse-order filter coupling and explicit paired-bass lookup. Note events
reload cached parameters; instrument selection without a note retains them.
Byte arithmetic and the regular transpose path's unmasked CZEST+2 lookup
match the original profile. Stop clears register output/frequency state;
finite EOF adds no tick. Failed ticks preserve all four channels and output.
A future renderer must stage the sequence step as part of the same transaction.

RANDOM bytes are explicit per-channel inputs representing the actual read
times. Paired bass requires borrowed low/high tables for the chosen driver,
with an explicit index range; absent/short inputs return UNSUPPORTED rather
than inventing table or RANDOM values. No original driver tables are embedded
in production code. Output is final AUDF/AUDC/AUDCTL only: bus-write timing,
sample triggers/engine, PCM and the public MPT adapter remain outstanding.

The optional oracle now compares nine frequency-state bytes per channel,
the global call counter and final registers after every callback. An
instruction observer captures RANDOM immediately after the original AND
read, and the original driver image supplies bass tables including raw
out-of-note-range indices. This validates computation with supplied inputs,
not an independent native RANDOM-read or register-write schedule.

602 deterministic cases match 275405 calls, 43601 rows, 4647 order loads,
616448 tuning lookups and 1101620 channel ticks. Added coverage exercises
every modulation mode with amounts 0/1/7/15 and all banks, delays, wrapping
transpose, filter/bass combinations and selection without notes. Unit tests
cover external-input failures, dynamic bounds, stop and atomic rollback.
The full MPT gate, optional oracle and four local modules (10000 calls each
for three, 3456 at the explicit finite boundary for MD2) pass ASan/UBSan
with leak detection. The local modules add 133824 matching channel ticks.
Sampling is disabled; CPU/hardware accuracy and PCM are not independently
validated. No shared POKEY/PCM or other format code changes in this step.

### Combined MPT/MPD engine and native NASM kernels — 2026-12-07

`atari8_mpt_engine` stages sequence, envelopes, frequency state and the
ordered write list as one transaction. A missing RANDOM/bass input,
malformed read or limit leaves the whole call unconsumed and output
unchanged; supplying inputs allows an exact retry. Finite EOF commits only
sequence end metadata, without an extra instrument tick or output frame.
This engine accepts MPT/MPD; it rejects MD1/MD2 pending sample-aware replay.
Their existing sampler-disabled component checks are not complete playback.

Normal calls preserve all ten writes, including repeats: SKCTL=3, four
AUDF, four AUDC and AUDCTL. Explicit stop instead produces nine zero writes
in descending address order D208..D200 without SKCTL. These are ordered
values, not timestamps: native bus-cycle timing, RANDOM-read scheduling,
core/PCM rendering and sample playback remain to be implemented.

The eight modulation modes and seven frequency actions now run in NASM
x86-64, SysV ABI (`sauti_mpt_modulate.asm`). Production arithmetic uses
byte operations and borrowed module tables; no original driver code or
tables are linked. The C equivalents under `src/portable` are differential
test references and the PORTABLE=1 fallback. Default x86-64 tests require
NASM; other architectures use C. Compile-time layout checks assert all nine
state offsets and size; the assembly preserves callee-saved registers and
declares a non-executable stack. Input validation and transaction glue
remain C; no overall assembly percentage is claimed.

524288 modulation cases plus 458752 action cases match the C reference,
including wrapped state bytes and surrounding write canaries. Native and
PORTABLE=1 self-contained gates pass ASan/UBSan with leak detection (the
assembly itself is not sanitizer-instrumented). The 602-case original-code
comparison passes with native NASM: 275405 calls overall and, for the
MPT/MPD combined engine, 138236 calls with 1382359 matching ordered writes.
MD1/MD2 retain component-only comparisons with sampling disabled. Unit tests
also check whole-call retries, stop writes, finite EOF and limits.
No shared core or other format code changes in this step.

Four local modules also pass the native NASM path under ASan/UBSan with
leak detection: three runs of 10000 calls and MD2 through its explicit
3456-call boundary, with sampling disabled. The two MPT modules additionally
match 200000 combined-engine writes in order.

### MPT note, transpose and filter arithmetic in NASM — 2026-12-07

Three further x86-64 SysV kernels in `sauti_mpt_modulate.asm` now execute
note-parameter initialization, regular transpose with delay/modulation,
and cross-channel filter frequency calculation. C checks module bounds and
passes validated scalar bytes, not an unchecked instrument pointer. The
kernels borrow the 256-byte module tuning area. Note/filter lookups mask
pitch; regular transpose preserves the raw wrapped CZEST+2 index. Filter
includes the original SEC ADC carry-in and leaves source state unchanged.
The existing combined engine retains whole-call rollback semantics.

Added differential cases: 393216 note initializations (all two-byte headers
with six pitch boundaries), 1048576 transpose steps (all pitch/transpose
pairs, four banks, delay 0/1/63/255) and 1048576 filter computations (all
pitch/parameter pairs, four banks and offsets 0/1/127/255). Together with
modulation/actions there are 3473408 kernel/reference comparisons. Full
state and write canaries are checked; filter state must remain unchanged.

All five kernels also run with state/tables at either edge of a page
surrounded by PROT_NONE pages. Tables are read-only; filter source state
is read-only too. This POSIX mmap/mprotect host test supplements the lack
of ASan instrumentation inside assembly, including last-byte indices and
unaligned byte-state placement. It is not an exhaustive memory-safety proof.
Portable C equivalents remain available through PORTABLE=1; this step
adds no new decoder family, PCM or native bus timing.

Native and PORTABLE=1 gates pass ASan/UBSan with leak detection. The updated
NASM path preserves the 602-case original-code comparison (275405 calls,
including 138236 MPT/MPD engine calls and 1382359 ordered writes). Four local
modules pass again: three at 10000 calls and MD2 at its explicit 3456-call
boundary, with sampling disabled. The two MPT modules additionally match
200000 ordered writes. No shared POKEY/PCM or other format code changes.

### Checked MPT envelope execution in NASM — 2026-12-07

The default x86-64 envelope path now calls `sauti_mpt_envelope_step` in
`sauti_mpt_envelope.asm` (SysV ABI). It executes all sixteen volume/control
pairs, byte attenuation/SPRVOL masking, note retrigger, action parameter
selection, AUDCTL contribution, tail hold/fade, missing instruments and
original stop semantics. C validates the outer arguments and commits staged
state/output; the kernel validates the fixed header and used parameter
before modifying either structure. Missing unused parameters are allowed.
Failed kernel calls leave state/output unchanged even without the wrapper.

Compile-time checks cover five state-byte offsets after the module pointer
and all six frame bytes. Assembly preserves the module pointer/padding and
callee-saved registers, allocates nothing and has a non-executable stack.
The portable implementation is both a test reference and PORTABLE=1 fallback.
It does not execute frequency actions, sample triggers or timed POKEY writes.

1704448 differential cases cover attenuation bytes, all control bytes,
all valid cursors, truncations 0..48, note restart, fade period/counter byte
wrap, missing instruments and stop. Whole structures and surrounding
canaries are compared; failures must preserve both original structures.
13328 additional page-edge cases place state, output and read-only input
at protected page boundaries, including dynamically missing parameters.
Together with frequency kernels there are 5177856 differential cases,
excluding protected-page checks. The assembly itself is not instrumented
by ASan; the page protections supplement the sanitizer-enabled C tests.

Native and PORTABLE=1 MPT gates pass ASan/UBSan with leak detection. The
602-case original-code comparison retains 275405 calls, 1101620 envelope
channel ticks and 1382359 ordered MPT/MPD engine writes. Four local modules
also pass (three at 10000 calls, MD2 at its explicit 3456-call boundary),
with sampling disabled. The two MPT modules additionally match 200000
writes. This step changes no shared POKEY/PCM or other format code; native
bus timing, sample playback and PCM integration remain outstanding.

### Transactional MPT pattern row parser in NASM — 2026-12-07

The sequence layer now uses `sauti_mpt_pattern.asm` (x86-64 SysV) for row
command decoding. It handles notes, five-bit instrument selection, spacing,
attenuation, tempo, break and FE/no-note, retaining command order, byte-wide
transpose/cursor wrap and pre-existing flags. C still handles reverse channel
order, order loading, skip timers, global scheduling and end policy. Shared
pattern suffixes remain bounded by module image end, not the next pointer.

All eleven channel bytes, {row,timer,tempo} and the flag byte are staged on
the stack. Only a terminating note/FE commits them; an out-of-image read or
256 nonterminating commands returns BAD_FORMAT/LIMIT with no partial state.
A terminator on token 256 is valid. An absent pattern returns OK without any
state access/write. Compile-time checks cover channel layout, event masks
and result codes. The kernel uses no allocation, external code or callee-saved
registers. Portable C is the fallback/reference, not the default x86-64 path.

1049600 differential cases cover every two-byte prefix at cursor 0/254/255
and transpose 0/127/255, all termination lengths/cursors, four prefix types
with every truncation 0..256, and absence with every flag byte. Tests compare
whole state and canaries and independently require rollback on error/absence.
6168 additional page-edge cases protect channel/globals/flags/input bounds;
patterns are read-only and absent-pattern state is read-only too. Total
frequency/envelope/pattern differential coverage is 6227456 cases, excluding
protected-page checks. ASM is not ASan-instrumented; these protections
supplement the sanitizer-enabled C tests. No PCM or native bus timing is
introduced by this migration.

Native and PORTABLE=1 gates pass ASan/UBSan with leak detection. The updated
pattern path retains all 602 original-code cases: 275405 calls, 43601 rows,
4647 order loads and 1382359 ordered MPT/MPD writes. Four local modules
pass again (three at 10000 calls, MD2 at its explicit 3456-call boundary),
with sampling disabled; two MPT modules add 200000 matching writes. This
step changes no shared core or other format code. Sample playback and
native cycle scheduling remain separate outstanding work.

### Bounded MPT order/jump resolution in NASM — 2026-12-07

The sequence layer now calls `sauti_mpt_order.asm` (x86-64 SysV) for each
track in channel order 0..3. The resolved position carries to later channels,
without reloading earlier ones. It handles pattern numbers 0..63, FF jumps,
FE stops and FF targets >=128 as stop. Logical and physical byte extents
are distinct: only a padded save's entry starting beyond physical bytes
is repaired as FF/FF; an incomplete physical pair is not repaired. No reads
cross into another track. A 128-bit stack bitmap rejects zero-time cycles.

Normal resolution commits pattern/transpose/order_position and clears skip
and cursor. Stop only sets an output marker, leaving whole-sequence clearing
to the wrapper. Errors change neither channel nor position/result bytes.
Four-channel and combined-engine transaction semantics remain intact. The
kernel preserves callee-saved registers, allocates nothing and uses no
external player code. Shared voice layout and result codes are compile-time
checked. Portable C remains the fallback/reference.

979976 differential cases cover every pattern/argument byte pair at positions
0/63/127 in both save modes, all chain lengths 1..128 from all positions,
cycles/stops, logical/physical lengths 0..256, invalid positions, absent data
and 4096 deterministic mutations. Whole state/canaries and failure/stop
retention are checked. 61680 further page-edge cases protect channel, result
and read-only track bounds; stop/error paths also use read-only caller state.
The frequency/envelope/pattern/order total is 7207432 differential cases,
excluding page protections. This is native code migration, not sample replay,
bus timing or PCM integration. Assembly is not ASan-instrumented; guard pages
supplement the sanitizer-enabled C tests.

Native and PORTABLE=1 gates pass ASan/UBSan with leak detection. The updated
order path retains all 602 original-code cases: 275405 calls, 4647 order
loads and 1382359 ordered MPT/MPD writes. Four local modules pass again
(three at 10000 calls, MD2 at its explicit 3456-call boundary), with sampling
disabled. The two MPT modules additionally match 200000 writes. No shared
core or other format code changes; sample playback and native bus timing
remain outstanding.

### New MD1 packed sample stream — 2026-12-07

`atari8_mpt_md1.h/.c` adds functional one-voice MD1 sample reading.
Open requires a compatible parsed
MD1 module and D8/D15 bank, borrowing all immutable inputs. Missing banks
return NEEDS_SAMPLES; MD2 and unsampled modules are unsupported.

An explicit trigger accepts raw note 0..63 and channel 0..3, selects
(note-1)&15 (no track transpose), replaces the old voice and starts at the
upper nibble. A valid bank's unused slot stops the stream while retaining
channel ownership. Next emits one AUDC write at D201+2*channel and a separate
0..15 level. Upper nibble comes first; the lower step preserves the entire
packed byte OR 10, matching original volume-only register writes. Cursor
advances after the lower nibble, including across page boundaries. The last
step marks `last`; subsequent EOF preserves output/state. EOF/cancel emits
no implicit zero write. EOF retains ownership. Errors are transactional.

This component requires caller-triggered instrument-31 events. Automatic
sequence integration, physical instrument-pointer clearing, cancellation
by conventional notes, driver startup state, D8/D15 timing, core/PCM mixing
and MD2's distinct pitch/two-voice engine remain outstanding. The combined
MPT engine still rejects MD1/MD2. Shared core and existing NASM are unchanged.

Self-contained tests check 393216 writes with own one-/two-page samples,
every packed byte, all raw notes/channels, replacement mid-byte, empty slots,
cancel and atomic error/EOF handling. The new optional original-code probe
calls external N6 and J7, comparing each DAC write and sampler end state.
Synthetic D8/D15 banks match 1024 triggers and 442368 DAC writes; a local
barymag.d15 bank adds 64 triggers and 65536 matching writes. It is not a
native timing or PCM-fidelity comparison. No external bytes are bundled.
`MPT_MD1_REFERENCE_DIR` enables this probe without rerunning the older
sequence oracle; `MPT_REFERENCE_DIR` enables both.

The native self-contained gate, PORTABLE=1 gate and the new synthetic/real-bank
oracle comparisons pass ASan/UBSan with leak detection. Existing native
kernels and shared core are unchanged, so the older optional 602-case music
oracle was not rerun in this component step. The current sampler probe
expects sample addresses >=4000 and outside the I/O window, to avoid
clobbering its external guest code/header; the native reader does not map
bank data into guest RAM and has no such placement restriction.

### MD1 sequence/instrument/sample controller — 2026-12-07

`atari8_mpt_md1_player` now combines music sequencing, instruments and the
sample stream for MD1 with a required D8/D15 bank. Notes run in channel
order 3..0. Instrument 31 triggers the raw-note sample and clears the live
instrument pointer. This clearing persists across callbacks; selection
without a note restores a present pointer without retriggering. A normal
note releases sample ownership only on its channel and with a live pointer.
Missing instruments do not cancel. Initial owner is channel 0, matching
INIT's KANSMP clearing. EOF and empty sample slots retain ownership.

Music writes omit the owner's AUDC even while sampling is inactive. The
frame exposes trigger/cancel/live-pointer/suppression masks. Its control
snapshot is sequence intent; the live mask is actual pointer availability.
The register frame's AUDC contribution for a suppressed channel is not the
held hardware latch; only the write list should be applied. Explicit stop
clears live pointers, disables sampling and emits nine descending zero writes.
Finite music EOF does not add a tick or discard a pending sample.

A step stages sequence, controller and instruments together. Failure after
a sample trigger rolls everything back, preserving even a half-read old
sample for retry. `next_sample` is scheduled separately by the caller;
native read/write timing, automatic sample clock, PCM and MD2 remain pending.
No existing assembly kernels or shared core change in this step.

Unit coverage includes simultaneous notes, selection without notes, absent
instruments, ended/empty samples, conventional cancellation, stop, finite
EOF and missing RANDOM after a pending trigger, with whole-call retries.
The optional MD1 oracle now executes full PLAY, checks every ordered write,
active/owner state and instrument pointers, then drains a sample through
original J7 while comparing DAC writes. Draining is at callback boundaries,
not an interrupt-accurate sample clock. Guest-only bank relocation avoids
module/sample overlap; native input bytes remain untouched.
Four D8/D15 synthetic music scenarios match 68 calls, 626 ordered writes
and 8192 DAC writes; the earlier 1024 direct triggers and 442368 sample
writes also remain matched. Real module+bank comparison accepts:

    build/mpt-regression/md1-reference PLAYER.obx LABELS md1 SONG.md1 d15 BANK.d15

Native and PORTABLE=1 gates pass ASan/UBSan with leak detection. The native
oracle also matches the complete local barymag.md1+barymag.d15 pair for
1000 PLAY calls, 9336 ordered music writes and 82432 DAC writes, with the
sampler enabled. Samples are drained between callbacks, so this is not a
clock/interrupt placement or PCM-fidelity claim. The combined music probe
currently requires compact module storage and room to relocate its guest
bank; the native controller imposes no guest-RAM placement requirement.
Shared core, existing NASM kernels and other format code remain unchanged.

### Continuous MD1 sample-loop clock — after pushed 8de63ec

`atari8_mpt_md1_clock` adds master-cycle timestamps for an uninterrupted
original MPT 2.4 J7 sample loop after a fresh trigger. D8 retains two WSYNC
stores per nibble; D15 replaces the first with three NOPs. AUDC writes land
five cycles after the scanline boundary, 228/114 cycles apart. First-write
phase includes loop setup and WSYNC's strictly next boundary; nominal
8/15 kHz constants are not substituted. `finish_cycle` includes final
pointer update/RTS or the inactive loop's return without writes.

Open receives the boundary before J7's first instruction, without host JSR
bookkeeping cycles. Active input must be freshly triggered. Next commits
the clock and the supplied sample stream together, returning a write's
bus-completion cycle. Outside changes to the stream are rejected. Restart
after trigger/cancel/music intervention; interrupted-loop continuation is
not modeled. Entire-burst timestamp overflow is checked before open, and
errors/EOF preserve state/output.

This scope excludes interrupts, DMA/refresh stalls, PLAY execution timing,
POKEY application and PCM. It is not yet a full MD1 playback scheduler.
The unit test checks 1400832 timed writes across all 114 entry phases,
both modes/channels, page boundaries, EOF, interruption guards and overflow.
The external-player oracle now sweeps entry phases and compares every DAC
write cycle plus J7 return time: 1024 bursts and 442368 writes, with all
114 phases covered in D8 and D15. This uses Sauti's CPU/WSYNC profile, not
an independent hardware-accuracy proof. Existing assembly/core are unchanged.

Native and PORTABLE=1 gates pass ASan/UBSan with leak detection. Native
oracle timing also matches 64 bursts/65536 DAC writes from barymag.d15,
including multi-page samples and final return times. The 68 synthetic music
callbacks still match with boundary-drained samples; no music-interrupt
clock model is claimed. Connecting timed sample events to music/PCM is
still outstanding. No existing NASM or shared sound code changes here.

### Native PCM audition of one MD1 sample — 2026-12-07

`atari8_mpt_md1_pcm` connects the continuous J7 sample clock to the shared
mono POKEY and PCM integrator. It requires MD1+D8/D15, accepts raw note and
DAC channel, and executes no CPU or music callbacks. Clean startup at cycle
0 makes this a sample audition, not full-song playback. The other channels
remain silent. Output supports 8000..192000 Hz, PAL/exact 1789772.5 Hz NTSC,
linear digital sum and optional shared DC blocking, with no added gain or
analog curve. Inputs are borrowed; there is no allocation or file I/O.

Each cycle integrates the previous level, advances the chip, then applies
a due DAC write at the end of its bus cycle. Length counts only complete
PCM frames through J7 return. The last read drains the fractional tail
without zero/fade writes; a zero-frame inactive burst is drained at open.
EOF preserves state/output. Open/read/seek errors are transactional, and
seek replays exactly from clean startup, including backward and after EOF.
The internal stream cursor is prefetched; it is not the applied hardware
write position. `cycle` and the pending event define that boundary.

96 self-contained cases cover D8/D15, PAL/exact NTSC, 8/44.1/48/192 kHz,
DC on/off, channels, one-/two-page samples, empty slots, event-queue rollback,
tails and seek/reset. Active cases compare 344564 frames with a scalar
volume-only trace. The external-player probe additionally compares every
PCM frame and final core/integrator state after executing original J7 from
the same clean sound state: 96 cases/344572 matched frames including short
empty bursts. Both sides use Sauti's sound model, so this validates native
event integration, not independent analog/hardware fidelity.
No shared core or existing NASM changes. Full-song MD1 still needs music
callback/interrupt scheduling and continuous instrument mixing; the public
decoder registry is unchanged.

Native and PORTABLE=1 gates pass ASan/UBSan with leak detection. The native
PCM oracle also matches 4740 frames from the first barymag.d15 sample at
PAL/48 kHz with DC blocking, including final sound state. Previous MD1
sample/clock/music checks still pass. The unchanged older 602-case music
oracle was not rerun in this component step.

### MD1 J7 checkpoints and music interventions — 2026-12-07

The sample clock now reports the J7 entry after a complete byte: five cycles
after the low-nibble write normally, eighteen at a nonfinal page boundary.
There is no checkpoint after the final byte or an upper nibble. A caller
can reach this point, run music while preserving CPU registers, then resume
at a supplied absolute cycle. Resume keeps a continuing byte position or
accepts a retriggered/cancelled stream, rephases WSYNC and validates the whole
new tail before commit. Continuing J7 takes its shorter path rather than
repeating note initialization. Fresh open retains its original restrictions.

912 unit cases cover all 114 resumed entry phases, D8/D15, byte positions
1/255/256/511, 467400 tail writes, retrigger/cancel, EOF and error/overflow
retention. The optional oracle steps original J7 to a checkpoint, executes
full PLAY, restores registers while retaining RAM changes, and checks each
following DAC byte/address/cycle against native control+clock. Synthetic
cases match 68 intervening music calls, 30 J7 checkpoints and 2100 timed DAC
writes. With older continuous-drain cases, totals are 136 calls/1252 music
writes/10292 DAC writes. The original uninterrupted clock's 442368 timed
writes remain a separate passing check.

Real barymag.md1+d15 additionally matches 1000 intervening music calls,
663 checkpoints and 5902 timed DAC writes; its older 1000-call continuous
comparison still passes. Native/PORTABLE=1 gates pass ASan/UBSan with leak
detection, and all 96 uninterrupted sample-PCM comparisons remain matched
(344572 frames). No existing NASM or shared sound code changes.

Scope remains explicit: only full-byte J7 checkpoints, with externally
supplied PLAY elapsed time. Host register saving/restoring has no simulated
hardware ISR cost. Arbitrary instruction/half-byte interrupt phases, native
callback-duration modeling and continuous song PCM are still outstanding.
The API does not move real interrupt deadlines to convenient checkpoints.

### MD1 resume immediately after upper-nibble STA — 2026-12-07

The clock now exposes a second precise checkpoint: after upper STA, before
the lower-byte LDA. `resume_half` takes the final keep/trigger/cancel action,
preserves interrupted X/Y and rephases WSYNC. A transient lower write always
targets the old channel, even after cancellation/stop. A trigger reads the
new sample at old Y before J7 restarts it. At Y=255, pointer advancement can
finish a newly triggered one-page sample or skip the first page of a longer
one. The clock preserves pending fresh initialization across another J7
intervention; sensitive WSYNC entry phases explicitly test this path.

The transient is emitted by next even if the logical sampler is inactive.
The clock's remaining count, not sampler.active, governs pending events.
Clock/stream/output updates remain transactional. For an empty-slot trigger,
the original lower-byte read is guest zero-page RAM. A supplied unmapped_byte
is required; missing input returns UNSUPPORTED rather than inventing zero.
The oracle reads actual guest RAM. Native integration will need that memory
state or a read callback for this case.

5700 unit cases check 1989300 writes across all entry phases, both modes,
old positions 0/1/254/255/511, keep/cancel/retrigger/empty, old/new channels,
page skips, a subsequent fresh J7 and time/overflow failures. Original-code
scenarios preserve A/X/Y/P, run full PLAY and resume the exact interrupted
PC. They force retriggers/empty/cancel at Y=255 and explicit stop. Synthetic
totals: 356 music calls, 3276 music writes, 20628 DAC writes; interventions
account for 288 calls/12436 timed DAC writes, including 68 half resumes and
68 transient writes. Continuous-clock and 96 sample-PCM cases still match.

Real barymag.md1+d15 passes 1000 calls in each continuous/J7/upper-STA/mixed
scenario. Interventions include 3000 calls, 986 half resumes/transient writes
and 17044 timed DAC writes. Native and PORTABLE=1 gates pass ASan/UBSan with
leak detection. Existing NASM/shared core remain unchanged.
At that stage, other instruction checkpoints, native PLAY/ISR duration
and full-song PCM were still outstanding. This is not a
model of arbitrary IRQ placement or analog hardware fidelity.

MD1 also supports a post-lower-LDA checkpoint (`clock_loaded_boundary` /
`clock_resume_loaded`), five cycles after the upper STA. A/X/Y survive the
callback: the pending write keeps the old packed byte and old channel even
when music triggers another or empty sample. No guest-memory byte is needed
for an empty trigger here, since LDA has already completed. Bank bytes must
remain immutable. Pointer/page/fresh-J7 transitions share the post-STA logic;
the pre-WSYNC prefix is five cycles shorter (6 D8 / 12 D15).
The half-byte gate now covers both checkpoints: 11400 cases / 3978600 writes.
The original-code oracle resumes at the exact post-LDA PC with preserved A.
Arbitrary IRQ placement, native PLAY/ISR duration and full-song PCM remain
outstanding; existing ASM kernels and shared sound code are unchanged.

Post-LDA validation: synthetic oracle totals are 466 music calls / 4288
music writes / 25808 DAC writes, including 40 post-LDA resumes; 17616 DAC
writes in intervention runs match both value and cycle. Real barymag passes
five 1000-call runs, including 657 post-LDA resumes; the four intervention
runs match 22936 timed DAC writes. Native and PORTABLE=1 ASan/UBSan/leak checks pass,
including the existing isolated-sample PCM comparisons.

MD1's fourth checkpoint is after the lower `ORA #$10`, before K15H2Z
(D8 WSYNC store / D15 three-NOP patch): `clock_prepared_boundary` and
`clock_resume_prepared`. Seven cycles have elapsed since the upper STA.
A already holds the DAC byte; preserve A/X/Y/P and immutable bank bytes.
Pointer/page/fresh-J7 transitions share the post-LDA model, but the remaining
pre-WSYNC prefix is 4 D8 / 10 D15 cycles. The clock does not repeat ORA.
The half-byte gate now covers three instruction sites, all 114 phases and
both modes: 17100 cases / 5967900 writes. The original-player oracle also
resumes at K15H2Z. Arbitrary instruction/IRQ timing, native PLAY/ISR cost
and full-song PCM remain outstanding.

Post-ORA validation passes native and PORTABLE=1 ASan/UBSan/leak gates.
Synthetic oracle: 576 music calls / 5300 music writes / 30988 DAC writes,
including 40 post-ORA resumes and 22796 timed DAC writes in intervention
runs. Real barymag passes six 1000-call runs, including 657 post-ORA resumes
and 28828 matching timed DAC writes across five intervention runs. Existing
continuous-clock and 96 isolated-sample PCM comparisons still pass.

MD1 adds `clock_sync_boundary` / `clock_resume_sync` with AFTER_PATCH
(after the first D8 WSYNC / D15 three NOPs) and BEFORE_DAC (after the second
WSYNC, before STA AUDC,X). AFTER_PATCH keeps one remaining WSYNC; BEFORE_DAC
writes at the supplied return time +5, without repeating a completed stall.
Preserve A/X/Y/P and immutable bank bytes. That one write can be off the
scanline grid. The clock separately computes the following upper nibble
from J7, accounting for page updates and fresh-trigger setup, before future
writes resume their normal WSYNC grid. Whole-tail overflow checks remain
transactional. Five half-byte checkpoints now cover 28500 cases / 9946500
writes. This does not model IRQs during a WSYNC stall, other instruction
sites, native PLAY/ISR cost or full-song PCM. Shared core/ASM are unchanged.

WSYNC validation passes native and PORTABLE=1 ASan/UBSan/leak gates.
Synthetic oracle: 796 music calls / 7324 music writes / 41348 DAC writes;
33156 timed DAC writes match across intervention runs, with 40 resumes at
each new site. Real barymag passes eight 1000-call runs, with 657 resumes
at each new site and 40612 matching timed DAC writes in seven intervention
runs. Continuous-clock and 96 isolated-sample PCM comparisons still pass.
The oracle runs original code on Sauti's CPU/POKEY model, not analog hardware.

MD1 also supports a real lower-STA checkpoint, before INY/pointer updates:
`clock_byte_boundary` / `clock_resume_byte`. Resume atomically commits both
clock and stream after modeling that pending tail, with no extra DAC write.
Preserve A/X/Y/P and supply the final controller action. Old Y=255 advances
the NEW pointer after a retrigger, potentially ending a one-page sample or
skipping the first page of a two-page one; fresh J7 setup remains pending.
Cancellation/empty triggers emit no in-flight DAC here. The checkpoint also
accepts the final byte: logical EOF precedes physical CZYSMP clearing until
the tail runs. Controller actions depend on ownership, and the original-code
oracle checks this exact flag difference. A transient lower write created by
half/sync resume is deliberately unsupported by this new checkpoint.
4560 unit cases / 1400832 subsequent writes cover both modes, all 114 phases,
positions 1/255/256/512, keep/cancel/retrigger/empty and transactional failures.
Other instruction/IRQ phases, native PLAY/ISR cost and full-song PCM remain
outstanding; shared core and existing ASM kernels are unchanged.

Post-lower-STA validation passes native and PORTABLE=1 ASan/UBSan/leak gates.
Synthetic oracle: 906 music calls / 8336 music writes / 46528 DAC writes,
including 40 new-site resumes; 38336 timed DAC writes match in intervention
runs. Real barymag passes nine 1000-call runs with 657 new-site resumes;
eight intervention runs match 46504 timed DAC writes. Existing clock,
half-byte and isolated-sample PCM checks still pass. This uses original
code on Sauti's CPU/POKEY model, without an analog hardware fidelity claim.

SAP and RMT now expose absolute seek target ceilings through
`sap.seek_limit_seconds` / `rmt.seek_limit_seconds` (decimal 0..4294967295).
The selected PCM rate converts seconds to frames using 64-bit arithmetic.
Zero allows reset only; normal playback and reported length are unchanged.
SAP retains its existing default of 600 seconds, now overridable through
its public codec. RMT adds `stream_set_seek_limit`, defaulting to UINT64_MAX
to preserve existing behavior. Cached/current states do not bypass the
ceiling. Targets past known EOF take precedence; otherwise limit rejection
maps to OUT_OF_RANGE (non-sticky in the public host) and preserves playback, output actual position
and last successful seek diagnostics. Tests compare subsequent PCM against
an unrestricted stream for SAP B/R mono/stereo and RMT4/8, cover reset-only,
inclusive boundaries, UINT32_MAX and malformed/overflowing option values.
The internal RMT test also checks a cached target and known-length precedence.
No synthesis, scheduler, NASM or shared POKEY changes are involved.

Both full self-contained SAP and RMT gates pass ASan/UBSan with leak
checking. SAP covers all five types, host integration and 200 sessions in
10 threads; RMT covers stream/codec/host checks and 120 control cycles with
122880 subsequent register rows, plus its existing synthetic regressions.
These are API/own-PCM regression results, not new independent hardware or
real-song audio conformance evidence.

The SAP/RMT seek ceiling now has full public-host recovery coverage.
Previously the adapter preserved its stream after LIMIT but returned
UNSUPPORTED_FEATURE, which the host made sticky and blocked later reads.
Both codecs now reject an over-ceiling target as OUT_OF_RANGE before replay
or changing diagnostics, preserving the host's read/EOF state. Internal
LIMIT and real decoder-error mappings are unchanged. Six host scenarios
(SAP B/R mono/stereo and RMT4/8) failed before the fix and pass afterward:
subsequent PCM, tell/actual, EOF, reset and EXACT/APPROX seeks are checked.
Direct adapter and public-host tests pass ASan/UBSan with leak detection.
No synthesis/shared-core changes or hardware-conformance claims are involved.

RMT seek(0) now always rebuilds a pristine player. A zero PCM-frame count
can hide completed tracker ticks/chip clocks: at 8 kHz / FASTPLAY=1 a valid
first tick followed by an unsupported instrument fails before the first
sample. Reusing the current frame-zero state made reset retain that progress.
The new synthetic two-row fixture fails before the fix; after reset and
FASTPLAY=312, eight mono/stereo, PAL/NTSC, write-timing combinations compare
PCM with a fresh stream. Configured timing/tuning are reapplied by the
existing reopen path; positive seeks keep checkpoint acceleration.
Public-host tests repeat early RMT faults/reset. Parallel SAP tests use a
player that writes RTS into its own entry before JAM: three resets must
reload the original guest code and reproduce the fault without output.
SAP mono/stereo and both scheduler modes are covered; its existing fresh
machine reset already satisfies this test, so no SAP player change is needed.
No shared POKEY/PCM or ASM kernels changed.

Validation passes the full RMT stream test and SAP/RMT public-host suites
with ASan/UBSan/leak detection. The pre-fix RMT regression failed its PCM
comparison after reset; all eight variants now match a fresh stream.
Host tests check unchanged output/tell for zero-frame faults, unchanged
actual after failed replay, and three repeated reset/fault cycles.

SAP loop=on now supports seeking on the complete repeated timeline. The
adapter previously advertised unknown length and restarted playback at EOF
but rejected seek targets after the first cycle. Since each cycle resets
the entire selected song/machine/integrator, seek maps the target modulo its
finite nonzero length while actual/tell retain the absolute target. The
seek ceiling is checked against that absolute target, not its remainder.
Finite non-repeat behavior is unchanged. The public-host regression failed
before the fix and checks 1-/8-frame cycles, partial reads, boundary/interior
seeks, EXACT/APPROX, rejected-limit recovery and reset in mono/stereo.
Parallel RMT host coverage checks its finite one-frame tail and untouched
buffer suffix, plus seek across several loop boundaries against continuous
PCM. RMT keeps evolving its player/POKEY rather than restarting each cycle.
No common synthesis or ASM kernels changed.

Public SAP adapter/host and RMT host suites pass ASan/UBSan/leak checks.
Ten SAP combinations cover B/C/D/S/R in mono/stereo: R has a single PCM
frame per cycle, the executable types eight. Two RMT4/8 cases verify several
loop crossings, the exact finite tail sample, untouched output suffix and
continued PCM after a rejected seek. These compare API behavior and Sauti's
own PCM, without adding an independent analog hardware claim.

SAP now returns an explicit internal NO_MEMORY for required allocation
failures, independently of guest RUNTIME errors. The former adapter-wide
allocator flag let an optional ten-second checkpoint failure misclassify a
later JAM in the same read as NO_MEMORY. A synthetic program JAMming on call
500 reproduced that error with 126 valid prefix frames. Required source,
state, PCM-buffer and seek-clone allocation failures now propagate their own
status; optional checkpoints remain ignorable, and buffer caps remain
RUNTIME. The public ABI error values are unchanged.
SAP failure injection covers new-state seek and both clone/unread-buffer
allocations, compares subsequent PCM against an untouched stream, and tests
PCM-buffer OOM, sticky read status and reset recovery. The public host still
uses its documented sticky-error handling for NO_MEMORY; internal rollback
is not an exception to that policy. RMT tests inject required open failures
in mono/stereo and compare PCM and seek after optional checkpoint OOM.
No common POKEY/PCM or ASM kernel changes.

Validation passes the full SAP and LZSS POKEY gates, RMT adapter allocation
injection, and the complete RMT stream test with checkpoint-loss PCM/seek
comparisons, all under ASan/UBSan with leak detection. The SAP reproducer
returned the wrong NO_MEMORY before the fix and now preserves CORRUPT_DATA
for JAM and its valid output prefix. Real required-allocation OOM still
reports NO_MEMORY and all counted allocations are released.

Selected-song metadata is now visible without inferring playback state.
SAP exposes sap.time.status (valid/invalid/absent), sap.time.duration_ms and
sap.time.loop. The latter two require valid TIME; valid zero is distinct
from missing/invalid declarations. LOOP is declared metadata, independent
of the repeat option, and SAP R still derives PCM length from payload.
Eighteen mono/stereo contexts cover per-song TIME, DEFSONG/explicit selection,
source ownership, small-buffer guards and stability through read/reset.
RMT exposes rmt.subsong.selected and rmt.subsong.start_line. A raw start_line
without a song binding has no known song number (OUT_OF_RANGE), while the
actual line stays available. Ten v1 contexts plus v2 defaults/bindings and
silent-intro skipping cover selection semantics. Public-host queries are
also tested. No player, shared synthesis or ASM kernel changes.

RMT adapter and SAP/RMT public-host suites pass ASan/UBSan/leak detection.
Small buffers remain untouched; unavailable fields preserve needed/output.
This adds metadata visibility, without expanding playback or hardware
conformance claims.

MD2 now has a private melodic K6 core, `atari8_mpt_md2_melody`. It accepts
an explicit instrument (slot &15), 8.8-byte address increment and 16-entry
DAC map. It advances before reading; fraction bit 7 selects the nibble.
Crossing the end page clears the increment and returns that raw page byte,
without a sample read/map lookup. Later calls read the frozen address,
possibly in the next bank sample. Unmapped guest memory needs an explicit
external_byte; no invented silence/EOF. Empty slots freeze at address zero.
Open is neutral and requires a trigger; original driver INIT is not modeled.
589824 unit phase cases cover all increments, page ends, frozen/next-sample
reads and atomic failures. The optional K6 oracle compares A, cursor,
fraction and increment using original code kept outside the repository.
Set MPT_MD2_REFERENCE_DIR to a directory with mpt.obx/mpt.labels to run it
alongside the MPT gate. It covers the 60 original pitch increments plus
eight extra values, 32 instruments and three caller-provided DAC maps.
Percussion, native pitch/volume derivation, automatic note control, K2..K5
timing, song PCM and public registration remain outstanding. This core
returns values for the melodic $D205 path, not timed hardware writes.
No existing ASM kernel or common POKEY/PCM changes.

MD2 validation passes native and PORTABLE=1 ASan/UBSan/leak gates. Original
K6 oracle: two synthetic banks each cover 6528 cases, respectively 944472
calls/792 stops and 6093504 calls/6336 stops. Real spirit1.md2+d8 gives 6528
cases/7503570 matching calls/2106 stops. This manually triggers the core on
the real pair's bank, not the song sequence. Each case caps at 8192 calls;
slow increments on long samples may not reach the end in that window. The
separate exhaustive phase test checks end-page transitions directly.
This verifies output/state against original code on Sauti's CPU model, not
song timing, full MD2 decoding or analog PCM fidelity.

Five-family follow-up: RMT/SAP/VGM adapters now zero produced-frame counts
on rejected read arguments; LZSS inherits SAP's contract. One shared test
covers null state/destination/count, oversized capacity and zero-sized reads
before checking unchanged normal PCM. LZSS and VGM expose their own
seek_limit_seconds options (0..UINT32_MAX), default 600 seconds. Zero permits
reset only; rejection is non-sticky OUT_OF_RANGE, preserves subsequent PCM
and does not cap normal playback. VGM's internal configurable frame ceiling
survives reset/loop setup; LZSS forwards only its policy to the SAP backend.
The five-family Makefile gate now has independent prerequisites, so
make -j5 test-atari8-pokey-formats actually runs the five suites concurrently.
Each suite owns its build directory; make test-atari8-rmt is also available.

MD2's new private drum byte-pair core models K2/K4 without intervening music:
nonempty instrument&15 resets cursor/pages and enables D207 stores; empty
slots clear only the address high byte and disable stores. Upper writes use
packed>>4|10, lower writes preserve packed|10. On the final byte, the original
patches the lower STA into LDA before execution, so no final lower write is
emitted. Explicit write flags retain that distinction. Disabled cursor/page
counters still wrap; inactive guest RAM/POKEY reads are not emulated.
Open is neutral, without the original INIT write. Sixty-four unit triggers
check 27612 writes and disabled 64-KiB cursor wrap. The optional original-code
oracle now calls ND and K2..K5 with neutral melody, checking D207 events,
cursor/pages and opcode patches. --drum-only (MPT_MD2_DRUM_ONLY=1 in the gate)
skips the existing melodic matrix. Combined control, VCOUNT/IRQ timing and
song PCM remain outstanding. No common POKEY/PCM or existing ASM changes.

The complete make -j5 five-family gate passes ASan/UBSan with leak checks;
MPT also passes PORTABLE=1. Original ND/K2/K4 drum comparisons match 27612
synthetic DAC writes and 38900 writes on spirit1.md2+d8 (19552 real-bank
pairs / 12 ends). These manually trigger percussion with neutral melody,
without song sequencing/timing or analog hardware conformance claims.

MD2 now has an untimed combined sampler pair, atari8_mpt_md2_sampler.
It orders optional upper D207, first K6 D205, optional lower D207, second K6
D205. Both fractional steps are retained. The whole pair stages both voices
and up to four writes: missing guest RAM on the second K6 rolls back the
first step, end-page freeze and percussion tail as well as output. Supply
one DAC table and two optional actual guest bytes; INIT, music callbacks,
VCOUNT/IRQ timing and song PCM remain outside this component.
The oracle now exercises live melody and drums together using original
NB/ND triggers and K2..K5, recording both K6 returns at K3/K5. Each case
runs at least 520 pairs or through the drum end +3; slow long melodic
samples may not end within the trace. No neutral-melody shortcut is used
for this new combined comparison.
The shared RMT/SAP/LZSS/VGM codec contract also tests rejected seek flags,
null state/actual and actual preservation. LZSS/VGM public-host tests verify
reset-only policy rejection without sticky read failure, tell preservation,
continued playback and identical reset PCM. This supplements their direct
adapter tests and the existing SAP/RMT public-host checks.

The complete parallel five-family gate passes ASan/UBSan/leak checks; MPT
also passes PORTABLE=1. Combined MD2 oracle traces match 99280 and 115648
ordered writes on two synthetic banks (64 cases / 33280 pairs each), plus
311792 writes on spirit1.md2+d8 (64 cases / 82192 pairs / 25 melodic stops).
Both K6 returns and final voice states are checked. These are manually
triggered paired traces without song sequencing, cycle or analog PCM claims.

MD2 now also has a private note/volume controller, atari8_mpt_md2_control.
It stages sequence, both voices and DAC together, triggers channel 3 before
2, uses transposed melody pitch and instrument-only drum selection, and
retains cursors on instrument-only rows. Every processed channel-2 row,
including FE, selects attenuation^15; skipped rows retain the map. Driver
pitch bytes and the full DAC table are explicit inputs. Missing tables roll
back the whole call. STOP retains sample/DAC state for the future scheduler;
finite EOF commits only sequence end metadata. Normal channel-0/1 instruments,
full INIT/idle melody, timing, song PCM and public registration remain pending.
Original PLAY comparisons match two synthetic traces (8 calls each) and
1000 spirit1.md2 calls: 82 melody triggers, 49 drum triggers, 83 DAC updates.
This control-only oracle loads the bank header without overlapping sample
payload and never runs K2; separate pair traces cover sample data. It does
not compare normal instrument writes or timed song execution. The parallel
five-family ASan/UBSan/leak gate and PORTABLE=1 MPT gate both pass.

The private atari8_mpt_md2_player now combines note/DAC control with normal
POKEY instruments 1 then 0. Existing ASM kernels compute their envelopes,
modulation and actions. Sample-channel envelopes/actions/RANDOM are skipped;
filter coupling may still update auxiliary frequencies 2/3. Explicit bass
lookup remains supported. Missing normal-instrument inputs roll back the
whole PLAY call, including both staged sample triggers and the DAC map.
Normal writes are SKCTL, four AUDF, AUDC0/1, AUDCTL. A drum trigger, even an
empty slot, adds D207=18 before that list. STOP emits nine descending zero
writes, while sample cursors are retained for the future scheduler. Finite
EOF preserves instruments/sample state and output. Full INIT/idle melody,
mid-pair interventions, bus timing and song PCM remain outstanding.
The PLAY oracle now checks normal writes too: six synthetic traces each
match 69 writes over 8 calls, and spirit1.md2 matches all 8049 ordered writes
across 1000 calls. Actual original RANDOM read sites supply native inputs;
bass/pitch/DAC bytes come from guest RAM. Sampler execution remains separate
from these PLAY traces. The Makefile now has a single RMT test recipe,
removing the duplicate recipe warning without changing the five-family gate.

Validation for this PLAY integration: all five family gates pass in parallel
with ASan/UBSan/leak checks, MPT also passes PORTABLE=1, and the real PLAY
oracle passes. make -n confirms five separate scripts without RMT override
warnings after removing the duplicate recipe.

MD2 now exposes explicit sampler entry through player_init_sampler, modeling
INIC8 up to K2. It returns D207=18, selects the caller's actual RESSMP+1 guest
address with zero increment and disables drum stores. Fraction/end page,
drum cursor/pages and an existing DAC map survive re-entry; a fresh state
requires the explicit DAC table and selects row 0. Sequence/instruments do
not advance. Idle pairs before the first note use actual external guest
bytes, without an invented silent sample. Missing fresh DAC or idle RAM
preserves state/output transactionally. This is sampler entry, not full
module INIT, song reset, cycle scheduling or PCM.
Original INIC8 and its following K2..K5 idle pairs match 144 variants / 432
pairs / 864 D205 writes per bank, plus each initial D207. Tested on two
synthetic banks and spirit1.d8 across phase, cursor wrap, page count and DAC
row combinations. PLAY's separate 1000-call spirit1 trace still matches
8049 writes after explicit native sampler entry. Combined timed music and
sampler execution remains to be implemented.

Public SAP scheduler selection is now available through sap.scheduler=auto
(default remains standard). It uses the existing full-declared-TIME offline
selector, with sap.preflight_limit_ms (0..UINT32_MAX, default 600000) as a
per-pass song-duration ceiling, not a wall-clock timeout. Missing/invalid
TIME or an over-limit duration returns UNSUPPORTED; valid zero is allowed.
SAP-R bypasses preflight. Only B/D PLAYER playback budget exhaustion retries
from INIT in frame-restart mode; INIT/JAM/I/O errors do not. At most two
preflight passes publish no PCM. The selected mode then stays fixed through
read/seek/reset/repeat; there is no adaptive switch or global decision cache.
sap.scheduler.selected reports standard/frame-restart/none (R), also for
explicit modes. New allocator-aware selection/auto-open APIs keep the
required disposable emulator and stream allocations under the caller's
allocator. Failures retain NO_MEMORY classification and release partial
state. Existing non-allocator APIs retain their signatures and semantics.
Adapter tests cover mono/stereo auto vs explicit PCM, late PLAYER stalls,
seek/reset/repeat, source ownership, selected-mode tags, C/D/S, R bypass,
zero/invalid/absent TIME, limit boundaries and allocation failures. Public
host tests exercise auto through decoder_open; optional real-file checks
accept --files-only --auto --subsong N INPUT.sap. These validate execution
policy and integration, not independent hardware/analog fidelity. No CPU,
POKEY, PCM, native RMT scheduling or ASM kernels changed in this step.

Public auto validation: the SAP sanitizer/leak gate and final host tests pass.
Real Microx.sap song 3 selects frame-restart; Fruity_Pete_Ingame_4.sap song 0
selects standard. Both complete their declared-TIME preflight, then pass PCM
read/reset-prefix checks through the public host. This is not a new whole-
corpus scan or a comparison of complete recordings against physical hardware.

The parallel five-family sanitizer/leak gate also passes after this public
SAP integration: RMT, SAP, LZSS POKEY, VGM POKEY and MPT. The final host test,
including source overwrite/repeat and the optional real-file interface,
was checked separately after its last changes. Whitespace checks pass.

RMT extended-sequence subsong inference now distinguishes the 8-bit INIT
entry index from the live 16-bit sequence pointer. Previously a sequence
longer than 256 lines returned BAD_FORMAT during song enumeration even
though explicit playback could follow it. Candidate starts remain 0..255;
reachable patterns/jumps are followed through the full loaded sequence.
Two-entry (0,255) and 256-independent-entry mono/stereo fixtures cover tails
beyond that window, including a short final stereo jump. Adapter/public-host
tests cover count/start-line tags, subsong selection, PCM and seek/reset;
adapter PCM matches explicit start_line=255. Existing playback and the
strict sequence_line inspection API are unchanged, as are ambiguities of
shared sequence/instrument/track bytes.
The optional probe_atari8_rmt_extended_subsongs.py uses the actual external
RMT player in SAP because ASAP's RMT metadata scanner rejects long layouts.
It replaces the module segment with own fixtures and verifies the single-
song INIT wrapper before changing its entry immediate; player code is not
modified or bundled. It compares starts 0/255 for two-entry and 256-entry
layouts, plus the short stereo tail, over 1100 frames per trace. It runs
in the optional RMT_ASAPSCAN gate or directly with mono/stereo fixture,
register dumper and asapscan paths. Metadata correctness is tested separately;
this oracle does not assert cycle timing, analog PCM or modified-driver
coverage.

The extended-sequence oracle passes all 10 traces / 11000 complete register
rows. Parser, adapter and public-host regressions for the new entry layouts
also pass with ASan/UBSan. Before the fix, the two-entry reproducer returned
BAD_FORMAT from subsong enumeration; after it, both starts are selectable.

The complete parallel five-family gate passes with sanitizer/leak checks
for this correction; the extended external oracle was run separately with
the current sanitized register dumper. Shell/Python syntax and whitespace
checks pass. No other Atari-family decoder or common POKEY/PCM code changed.

VGM now supports two POKEYs using clock bit 30 and BB register bit 7, as
specified in [VGM 1.71, Dual Chip Support](https://raw.githubusercontent.com/vgmrips/vgmplay-legacy/master/VGMPlay/vgmspec171.txt).
The low clock bits drive both chips. Sauti routes chip 1 left and chip 2
right; this is its Atari rendering policy, not panning metadata mandated by
VGM. Single-chip files retain mono output. Bit 31, extra-header clocks and
other chips remain unsupported. A second-chip write without the header flag
is unsupported; out-of-range register indices are malformed. Both chips are
validated at open and retain their state through native loop repetitions.
Public output is interleaved stereo S16 with frame counts independent of
channel count. Buffer overflow guards now account for two samples/frame.
Native tests compare each stereo lane bit-for-bit with its independently
scheduled mono lane at four clocks and four PCM rates, through an intro and
three loop passes, EOF and exact seek/reset. They also cover all supported
VGM versions, flag-only/invalid clock and malformed register selection.
Adapter/public-host tests cover stereo info/layout, interleaving, source
ownership, looped length, EOF, seek/reset, a second-chip-only stream and all
required allocation failures. Mono regressions remain in the same gate.
No common POKEY/PCM or ASM kernels changed. These are synthetic model checks,
not physical hardware, external VGMPlay mixing or real dual-POKEY corpus
conformance claims.

The complete parallel five-family gate passes ASan/UBSan/leak checks after
this dual-POKEY change, including the new native/adapter/public-host stereo
cases and all existing mono checks. Whitespace validation passes.

### Infinite VGM POKEY loops — 2026-12-08

`loop=on` and `vgm.loops=infinite` repeat the native loop indefinitely,
while the intro plays once and POKEY and PCM state continue across the loop.
An explicit `vgm.loops` takes precedence over the shared loop option. The
loop must have positive duration; files without one reject infinite mode.
Length is unknown and the configured seek limit remains in force. Source
validation retains the original input and duration bounds. Tests compare
several loops with an expanded finite file, exercise seek/reset, and check
the public host's unknown-length and ongoing-read behavior.

### LZSS register frames on demand — 2026-12-10

The public LZSS adapter no longer expands all register frames into a SAP-R
image and a second owned copy. Open still maps the entire compressed source
and runs one bounded validation/count pass for early errors and exact length.
Playback keeps its own compressed bytes, LZSS history and the common SAP-R
renderer. The new external-frame renderer handshake queues exactly one
9/18-byte interval without retaining the caller buffer; ordinary SAP-R
playback uses the same apply/mix/cycle path.

Current/legacy 8/12/16-bit profiles, explicit -e frame counts, PAL/NTSC,
FASTPLAY, repeat and exact seek retain their behavior. Forward seeks continue
current state; backward seeks replay from zero without the former SAP bridge's
optional checkpoints. No playback/seek/reset allocation is needed. The input
is still fully buffered, so NEEDS_FULL_BUFFER remains accurate; this is not
yet incremental network input. A 100000-frame fixture uses 842 compressed
bytes and two allocations, largest request 3936 bytes on this build. Adapter
PCM is compared to SAP R and the renderer handshake is tested separately in
24 mono/stereo/clock/rate/interval combinations.

Validation: the full five-family gate passes ASan/UBSan with leak detection,
including ordinary SAP B/C/D/S/R, RMT, LZSS, VGM and MPT. The separate
LZSS/SAP gate also passes. Whitespace validation is clean; no POKEY or PCM
integrator algorithms changed.

### VGZ wrapper for VGM POKEY — 2026-12-10

The public VGM adapter accepts gzip-wrapped VGM (VGZ), reports container
`vgz`, and retains ordinary VGM PCM, GD3, loops, seek and reset behavior.
The private VGM API still requires an expanded image. The independent
bounded decoder implements [DEFLATE](https://www.rfc-editor.org/rfc/rfc1951)
and [gzip](https://www.rfc-editor.org/rfc/rfc1952), with no production zlib
dependency. It checks header/trailer checksums and member sizes, supports
stored/fixed/dynamic blocks, optional headers and concatenated members,
and rejects trailing junk. Compressed input and combined expansion each
have an 8 MiB bound. Open validates twice using a 32 KiB window and retains
the entire expanded image; incremental input is still unsupported.

A new NASM overlap-copy kernel has a portable counterpart. The tests cover
21504 ring-copy cases, 122 valid vectors from Python gzip/zlib and explicit
RFC edge alphabets, plus 13 invalid/over-limit inputs. Six mono/stereo VGZ
fixtures compare PCM and metadata with their expanded VGM in three loop
modes, including ownership, seek/reset and allocation failures. These are
independent decompression checks and shared-model PCM checks, not hardware
or VGMPlay audio conformance. Other VGM command/chip restrictions remain.

Validation passes for the native and PORTABLE=1 VGM gates, the default
registry host (including the generated VGZ fixtures), and the complete
five-family gate under ASan/UBSan with leak detection. Script syntax and
whitespace checks pass. No shared CPU/POKEY/PCM algorithms changed.

### SAP WSYNC and native MD1 timing correction — 2026-12-10

The shared machine now retains RDY windows instead of advancing to a line
boundary inside the WSYNC store. A 458-case phase matrix covers STA/RMW
and refresh. The optional external AcidSAP measurement section matches all
six RANDOM results at 228 PAL/NTSC entry phases. Set ACIDSAP_WSYNC_FILE when
running the SAP gate; the external binary is not bundled.

The native MD1 clock now ends DAC writes at phase 109, with unchanged
228/114-cycle spacing. Its store checkpoints preserve pending RDY, including
zero/one-cycle interventions. All original-player checks were renewed:
1024 bursts / 442368 timed writes, 96 PCM cases, plus J7/half/LDA/ORA/WSYNC
and lower-STA interventions. The base-player run compares 344542 identical
PCM samples. This supersedes historical claims of phase 5 and a strictly
next-line WSYNC boundary. See docs/MPT_COMPLETENESS_PLAN.md for reproduction
and remaining DMA/IRQ/full-song limitations.

Validation: the five-family gate with AcidSAP passes ASan/UBSan/leak checks.
After porting MD1, both native/base-player and portable/$05EB-player MPT
gates pass, including the new short-RDY resumes. Script and whitespace
checks pass. No POKEY oscillator or PCM integration algorithms changed.

### Hardware VCOUNT phase in SAP and MD2 — 2026-12-10

The shared headless ANTIC helper now exposes the next scanline value from
physical slot 111, including the one-slot 156 PAL / 131 NTSC at frame end
and reset on slot 112. Both machine bus reads and native MD2 polling use
this rule, converting ending-edge timestamps to physical bus slots.
The reference is [Altirra Hardware Reference 4.10](https://www.atari800xl.eu/docs/reference/altirra-hardware-reference-manual.pdf).

Machine tests cover 130872 bus reads, all mirrors, two complete PAL/NTSC
frames and large timestamps. The external AcidSAP VCOUNT measurement
matches six hardware expectations at 228 entry phases; the same oracle
fails the previous code with d2=02 instead of 03. Set ACIDSAP_VCOUNT_FILE
to the separately obtained antic_vcount.sap when running the SAP gate.
No external binary is bundled; only its measurement sections are run.

MD2 phase tests now include 1904 native cases, and the relocated original
pair oracle samples both sides of the early transition and frame rollover.
The native PCM matrix now covers 311012 frames across 32 configurations.
Whole-song INIT/IRQ scheduling and independent analog PCM remain open.
This supersedes historical descriptions of VCOUNT as simple line division.

Validation passes under ASan/UBSan/leak checks: the five-family gate with
both AcidSAP probes, 40960 original relocated MD2 pair cases on native and
portable builds, and exact PCM within each layout (272413 native / 272405
portable-$05C2 frames at 8 kHz). Split/PLAY/resume also matches 16704 frames
at 192 kHz; PLAY event times still come from the CPU observer. Script and
whitespace checks pass. This remains a partial execution/PCM oracle.

### Native MPT/MPD engine to timed PCM — 2026-12-10

The private engine_pcm bridge atomically advances the native music engine
and queues its writes to the shared timed renderer. Relative write timing
is native; first-write time, end of interval, original code/table layout
and RANDOM bytes are explicit caller inputs. This is not a full native
PLAY/INIT/IRQ predictor or public song decoder. STOP and finite-container
EOF retain their distinct semantics. Queue errors roll back the music step.

Tests cover 24 format/clock/rate/mixer configurations, single-frame reads,
STOP/EOF, missing input, queue refusal and overflow. The external original
MPT oracle now compares exact PCM and final POKEY/integrator state after
native MPT/MPD calls, using observed first-write and RANDOM inputs. It
supports optional 312/156-line grid spacing, exact NTSC and 8..192 kHz.
Set MPT_SEQUENCE_REFERENCE_DIR for this oracle alone. Full scheduling,
hardware/analog conformance and a public adapter remain future work.

Validation passes for native and PORTABLE=1 MPT gates with ASan/UBSan/leak
checks. The broad original-player oracle compares 715972 PCM frames in
304 MPT/MPD cases (within 606 control/instrument cases); the grid oracle
matches 935677 frames in 12 configurations. The portable engine with the
original player relocated to $05EB passes the same grid matrix. Script and
whitespace checks pass; no shared sound or other-family code changed.

### Original AcidSAP CPU timing assertions — 2026-12-10

The optional AcidSAP probe accepts `cpu` with an external cpu_timing.sap.
It skips screen/OS setup, executes all 16 original loop assertions from
$200D, and stops before pass/failure reporting. Reaching either failure
entry or the bounded cycle limit fails the check. All 228 PAL/NTSC entry
phases pass: 3648 assertions covering DEX/BNE, NOP, loads, stores, INC,
indexed/indirect/zero-page addressing and page crossings. This exercises
WSYNC, refresh and VCOUNT together; it is not an analog PCM check or proof
of every individual bus write phase. No emulation algorithm changed.

A diagnostic-only machine copy without refresh fails the original NOP loop
with X=06 instead of 07. HALT-based ANTIC DMA must not be conflated with
WSYNC RDY. The result supports retaining the current refresh model for
these cases, while finer DMA/interrupt validation remains open.

Set ACIDSAP_CPU_TIMING_FILE=/path/to/AcidSAP/standalone/cpu_timing.sap for
the SAP gate. The source and binary are not bundled. The tested layout's
SHA-256 and exact entry addresses are recorded in docs/RMT_COMPLETENESS_PLAN.md;
other AcidSAP releases need address verification. Existing WSYNC and VCOUNT
modes remain available and were checked again after this extension.

Validation passes with ASan/UBSan for the CPU timing oracle, both earlier
AcidSAP modes and the ordinary SAP gate with leak detection (including
seek/reset/repeat, public host and 200 concurrent sessions). Script and
whitespace checks pass. The production edit only clarifies a comment;
shared CPU/POKEY/PCM behavior and other families are unchanged.

### Native MPT INIT sound plan — 2026-12-10

The private init planner predicts all nine descending POKEY clears and
complete call time for original MPT 2.4 commands 0/1/2, including dispatch
lookup crossings, module-pointer carries, track reads and clear-loop branch
pages. No first-write timestamp is imported. Queueing is transactional.
This initializes the sound timeline, not player RAM or sample-bank commands
3..7. Fresh MPT/MPD control/instrument state still uses engine_open.

The sequence PCM oracle now starts clean and renders INIT 0/2 natively,
checking original CPU write times and final sound state instead of importing
that state. PLAY first-write timing and RANDOM still come from observations.
The separate INIT oracle covers 6912 relocated code/module/command cases,
36 PCM configurations starting with a tone (1994 exact frames), and final
sound state. Native arithmetic/overflow tests cover 196608 cases. Set
MPT_INIT_REFERENCE_DIR for the INIT oracle alone; MPT_SEQUENCE_REFERENCE_DIR
also exercises its use before MPT/MPD playback. See the MPT plan for full
scope, reproduction and remaining INIT/IRQ/public-adapter limitations.

Validation passes for native and PORTABLE=1 MPT gates with ASan/UBSan/leak
checks, including INIT with the original player at $05EB. From a clean
start, the broad oracle matches 715895 PCM frames; the 12-case grid matches
935675 frames in native/base-player and portable/relocated-player builds.
This replaces the diagnostic CPU-seeded initial phase, explaining changed
frame totals from the earlier milestone. Script and whitespace checks pass.

### RMT silent-entry channel association — 2026-12-10

Silent-loop inference now associates note and nonzero track-volume evidence
within a channel. It previously combined a zero-volume note in one channel
with a volume-only event in another, retaining a silent candidate. Per-channel
masks persist across patterns, preserving audible same-channel continuations.
The 80-pair mono/stereo regression fails on the previous implementation.

An optional original-player oracle checks all 80 channel pairs: 68 silent
entries omitted, 12 continuations retained, 9472 identical register rows.
It renders explicit entries through a verified single-song SAP INIT wrapper,
not ASAP's own song-count heuristic (which can also count the silent entry).
All AUDC volume bits are zero in the omitted loops. External player code
is not bundled. Set RMT_DISCOVERY_ASAPSCAN to enable this oracle alone.
The ordinary RMT_ASAPSCAN also enables it.

Public-host tests cover automatic/explicit entry PCM, count/start-line tags,
seek/reset, and continued access to the silent entry via explicit start_line.
No oscillator, mixer or timing algorithm changed. Full entry lists on 1534
local ASMA modules are unchanged; four enumeration failures remain, including
04759 (already excluded from the comparable corpus). The two known padding/
trailing-data count differences 03151/03527 remain unresolved. These list
checks do not add full-song or hardware PCM conformance evidence.

Validation passes for the complete RMT gate with the original-player
channel oracle under ASan/UBSan/leak checks, including new public-host
PCM/seek/reset/explicit-entry cases and existing loop/EOF, v0/v1 and tuning
regressions. Corpus list comparison and script/whitespace checks pass.
Shared CPU/POKEY/PCM and the other four families are unchanged.

### Native MPT/MPD PLAY control-prefix timing — 2026-12-10

The private control_clock advances the existing sequencer and predicts
cycles from PLAY entry to R5 or INIC2 STOP. It includes order loads/jumps,
byte timers, row commands, instrument selection and note/CZEST setup,
indexed page penalties and branch crossings. KANSMP is retained because
its first-note branch affects time even with samples disabled. Value
updates still use the existing NASM/portable kernels. Failures are
transactional; finite EOF publishes only existing sequence-end metadata.

This is not first-POKEY-write or full PLAY timing: cyclic instrument
processing, RANDOM timing, return and IRQ/DMA remain to be predicted.
MD1/MD2 are explicitly outside this API. The PCM bridge still takes an
explicit first-write time. No 6502 driver bytes are bundled or executed
by the native predictor.

The original-player oracle checks R5/STOP arrival and KANSMP. A separate
xasm-based probe changes only ORG over all 256 code phases: 1024 cases,
13312 calls and 3518763 exact control-prefix cycles, covering STOP,
instrument switching, order jumps and padded tracks. See the MPT plan
for commands and limits; this does not establish hardware PCM conformance.

Validation passes under ASan/UBSan/leak checks for native and PORTABLE=1
MPT gates. The broad oracle checks 140284 predicted control-prefix arrivals;
a shorter portable/$05EB run checks 9820 arrivals / 1600648 cycles. Both
kernel sets pass the all-ORG-phase matrix, and the portable grid oracle
still matches 935675 PCM frames in 12 configurations. Script/whitespace
checks pass. No shared CPU/POKEY/PCM or other-family code changed.

### Native MPT/MPD instrument clock — 2026-12-10

Private `atari8_mpt_instrument_clock` predicts R5-to-first-SKCTL-write
cycles and the end of each channel's AND RANDOM read. It uses pre-call
instrument state plus the decoded control frame, without RANDOM values,
CPU execution or mutation. It includes envelopes/fade, all seven actions,
eight modulation modes, delay, transpose, filter coupling and relocated
indexed/branch page penalties. Existing NASM/portable value kernels remain
in use. STOP and MD1/MD2 are explicitly outside this component.

The original-player oracle compares first-write and RANDOM timestamps
separately, alongside existing state/write/PCM checks. Native validation:
606 cases including 140284 MPT/MPD calls (instrument timing on non-STOP
calls), 715895 exact PCM frames; all 256 ORG phases (1024 cases / 13312
calls); and 12 PAL/NTSC/rate/grid configurations / 935675 exact PCM frames.
The contract test checks the empty-channel timing anchor, ordered RANDOM
reads across 256 phases, invalid/unsupported inputs and state preservation.

The PCM bridge still takes explicit first-write/end times and the oracle
supplies RANDOM values from the original-program execution. Autonomous
PLAY scheduling, STOP/return integration, native timed RANDOM sampling,
refresh/DMA/IRQ and the public song decoder remain unfinished. See the
[MPT plan](../../../../docs/MPT_COMPLETENESS_PLAN.md) for reproduction and
scope. No shared CPU/POKEY/PCM or other-family implementation changes.

Both NASM and PORTABLE=1 MPT gates pass ASan/UBSan/leak checks. The
portable broad oracle at relocated PLAY also checks 606 cases / 140284
MPT/MPD calls and 717716 exact PCM frames (different page penalties change
call durations). Both kernel sets pass the all-ORG-phase and 935675-frame
PCM-grid matrices. Script syntax and whitespace checks pass.

### Native MPT/MPD PLAY-to-PCM scheduling — 2026-12-10

Private `atari8_mpt_play_pcm_step` joins control/instrument clocks, the
native engine and PCM queue. Only entry time, original layout, bass tables
and an optional interval end are supplied. It predicts first/remaining
writes, STOP clear and RTS; timed RANDOM bytes come from a copy of its own
POKEY state, without advancing live PCM. All reads precede this call's
first POKEY write. Engine, retained control clock, audio queue and result
commit together. Errors preserve them; finite EOF may only publish sequence
end metadata. Read PCM before the next step. A zero interval end selects
predicted RTS; explicit intervals must cover it and may include idle gaps.

The original-player oracle now uses native timing and RANDOM, checking
observations only as assertions. Native checks pass: 606 cases / 140284
MPT/MPD calls / 715895 exact PCM frames, all 256 ORG phases (1024 cases /
13312 calls), and 12 PAL/NTSC/rate/grid configurations / 935675 exact frames.
The contract gate checks 24 configurations / 204764 frames / 480 scalar
RANDOM reads, chunking, reopen, gaps, STOP/EOF, limits and transaction errors.
The explicit-timing bridge remains available for diagnostics.

This is a private call scheduler for original MPT 2.4 without DMA/refresh,
IRQ or host JSR. Whole-song INIT/PLAY scheduling, sampler integration,
seek/subsong/public adapter work remain. No shared CPU/POKEY/PCM changes.
See the [MPT plan](../../../../docs/MPT_COMPLETENESS_PLAN.md) for reproduction.

Final validation passes ASan/UBSan/leak checks on NASM and PORTABLE=1.
The portable broad oracle at relocated PLAY checks 606 cases / 140284
MPT/MPD calls / 717716 exact PCM frames and finite EOF through the new API.
Both kernel sets pass the all-ORG-phase matrix, 935675-frame PCM grid and
final transactional contract test, including a late too-short interval.
Script syntax and whitespace checks pass.

### RMT numbered null tracks versus empty channels — 2026-12-10

Playback now distinguishes a numbered track pointing at $0000 from $FF.
Original GetSongLine resets the former's pointer/index and decodes it
immediately; $FF retains the pointer and waits for countdown wrap. Skipping
the zero pointer could leave a previous audible note/volume running.
Playback uses the existing known startup-RAM view, without the stale flag
or initial $FF delay. It fails at unknown RAM instead of fabricating silence.
Track inspection still reports the absent file object; arbitrary host RAM
and mutable workspace are not modeled.

New tests cover all mono/stereo channels, initial and replacement cases:
24 fixtures / 3072 exact original-player register rows, a surviving second
voice, known-RAM boundary refusal and the load-at-one control event. The
optional host check verifies PCM and exact backward/start seek on all 24
inputs. Actual ASMA 03151 entry 26 and 03527 entry 38 now match 200 original
register rows each; this does not resolve their inferred song counts or
prove complete songs at those trailing-data entries. See the
[RMT plan](../../../../docs/RMT_COMPLETENESS_PLAN.md) for reproduction and
limits. No common CPU/POKEY/PCM or other-family implementation changes.

The full RMT gate passes ASan/UBSan/leak checks, including original-player
null-track and silent-channel oracles. Final host PCM/seek checks and the
low-load-address parser test pass separately. Full discovery lists are
unchanged across 1534 local ASMA modules, retaining the four known refusals.
Script syntax and whitespace checks pass.

### SAP original timer IRQ and granularity assertions — 2026-12-10

Optional `probe_atari8_pokey_irq_acid.c` runs separately supplied AcidSAP
`pokey_timerirq.sap` and `pokey_timergranularity.sap`. It bypasses screen/OS
setup, preserving measurement instructions, original assertions, handler
and CLD/JMP(VIMIRQ) dispatch. Only the IRQ vector normally installed by the
skipped test initialization is seeded. No upstream code/binaries are bundled.

Timer flag tests pass all three assertions in 228 PAL/NTSC entry phases.
Granularity gives 44 handler entries in each phase (10032 total), within
the original 39..48 acceptance range; handler entries also equal final X.
A temporary machine copy suppressing CPU IRQ delivery correctly fails
with X=0 / no handler entries. Production CPU/POKEY/PCM are unchanged.
Use `ACIDSAP_TIMER_IRQ_FILE` and `ACIDSAP_TIMER_GRANULARITY_FILE` with
`make test-atari8-sap` to enable these external oracles.

A finer known failure is preserved as a diagnostic: run the probe with
original Acid800 `pokey_timertiming.xex firstirqst`. The legacy default
fails its first assertion: IRQST is already asserted at STIMER+23 clocks
for AUDF1=16/AUDCTL=$40, when the original expects it inactive. This mode
runs only that assertion after skipping screen/OS initialization. It is
not a passing gate or complete timertiming/serial/two-tone verification.
The coarse IRQ oracles do not establish cycle-exact IRQST/STIMER, CPU
CLI/SEI/PLP polling, or hardware PCM. See the [five-family plan](../../../../docs/RMT_COMPLETENESS_PLAN.md)
for commands, evidence and remaining work.

The full SAP gate with timer/WSYNC/VCOUNT/CPU oracles passes ASan/UBSan/leak
checks, including 200 concurrent playback/seek sessions and public adapter
tests. Suppressed IRQ delivery and the diagnostic firstirqst fail as
expected above. Script syntax and whitespace checks pass. This milestone
changes tests/documentation only and leaves the five-family goal open.

### Delayed STIMER fast IRQ cancellation — 2026-12-10

The existing opt-in delayed STIMER model now gives the counter reset
priority over IRQST on its T+4 reload clock. A committed waveform event
still clocks; waveform and IRQ cancellation are distinct. Original
Acid800 AUDF1=8 preemption at +12/+13 clocks now passes.

`probe_atari8_pokey_irq_acid ... fastirqst` executes all 28 original
non-serial timing assertions in order, enabling delayed STIMER: 228
PAL/NTSC phases / 6384 passes. The old core fails assertion 25 with the
same probe. Set `ACIDSAP_FAST_IRQST_FILE` to separately obtained
`pokey_timertiming.xex` when running the five-family gate. No reference
instructions or binaries are bundled. Unit tests cover 36 timer/phase
configurations, including the surviving waveform and IRQEN acknowledgement.
Independent C012294 comparisons pass 14592 repeated-STIMER and 3840/1920
pending-event mode-change waveform cases.

The legacy playback default is unchanged and still fails `firstirqst`.
Delayed STIMER remains explicit (`ATARI8_TIMING_STIMER`); promotion needs
remaining slow/mode/serial/CPU IRQ validation and full-song PCM checks.
These 28 assertions stop before serial/two-tone preparation. See the
[five-family plan](../../../../docs/RMT_COMPLETENESS_PLAN.md) for scope.

The parallel five-family gate with the original fastirqst/timer IRQ/
granularity oracles passes ASan/UBSan/leak checks, including adapter PCM,
seek/reset and EOF tests. The three independent waveform comparisons also
pass under sanitizers. Old-core assertion 25 and legacy assertion 1 remain
verified negative controls. Script syntax and whitespace checks pass.

### NMOS IRQ polling and original slow-timer init checks — 2026-12-10

The CPU now latches unmasked IRQ at the instruction poll instead of
checking the current line/I only at the next boundary. It handles old I
for CLI/SEI/PLP, restored I for RTI and the earlier same-page taken-branch
poll. A sampled request survives a later falling edge. Timed bus edges
use this default CPU behavior; untimed external boundary requests retain
the documented API. Full pin-level NMI sampling remains outside the model;
the later NMI vector-selection update below adds BRK/IRQ redirection.
Semantics were checked against MAME's original NMOS opcode definitions and
interrupt-sampling generator; no reference code is bundled.

The default SAP gate includes the existing all-opcode CPU suite and new
1044 timed-edge cases over 243 non-BRK/non-JAM encodings, plus flag, branch,
pulse and reset cases. New external `slowinit` mode executes original
AcidSAP `pokey_inittiming.sap` runway/handler/IRQST assertions with delayed
STIMER/slow IRQ enabled: 228 phases / 1824 assertions / 912 IRQ dispatches.
The old CPU fails original assertion 2 ($1E instead of $1F). Only screen/OS
setup is skipped; original dispatch, measurement and acceptance values run.
Use `ACIDSAP_SLOW_INIT_FILE` in the SAP/five-family gate to enable it.

POKEY timing defaults are unchanged. Remaining mode-change, serial,
NMI/pin-level and whole-song PCM work is explicit in the
[five-family plan](../../../../docs/RMT_COMPLETENESS_PLAN.md).

Final validation passes ASan/UBSan/leak checks for the parallel five-family
gate with original CPU/timer/fastirqst/slowinit assertions, concurrent SAP
sessions and adapter PCM/seek/reset/EOF. The original MD1/MD2 sampler gate
also passes, including 136832 exact MD2 PCM frames. Final PLP/RTI/reset
edge tests pass separately; old-CPU assertion 2 remains a verified negative
control. Script syntax and whitespace checks pass.

### Native MPT/MPD headless refresh timing — 2026-12-10

New NASM `sauti_atari8_cpu_clocks` and portable C kernels map CPU cycles to
master time, skipping the machine's nine refresh slots per 114 clocks.
They select the final consumed CPU slot, without trailing stalls. Private
PLAY `schedule.refresh` maps writes, RANDOM reads, STOP and RTS from one
entry time; `atari8_mpt_init_queue_refresh` does the same for INIT 0/1/2.
Raw-clock APIs remain for diagnostics. Core/PCM scheduling still commits
transactionally; native RANDOM values are sampled at the mapped times.

The kernel passes 7671104 scalar/differential/rank/composition cases,
including every entry phase and large uint32 counts. PLAY's two-mode
contract covers 48 configurations / 409528 PCM frames / 960 scalar RANDOM
reads, chunking, reopen, gaps, STOP/EOF and failures. The refreshed original
player oracle checks 606 cases / 140284 MPT/MPD calls / 777161 exact PCM
frames on NASM, or 779304 with portable kernels and relocated code. INIT
passes 6912 relocated and 684 additional PAL/NTSC entry-phase cases plus
2162 PCM frames. Both kernel sets pass all 256 ORG phases (1024 cases /
13312 calls) and a 12-configuration / 935672-frame PCM grid. A 574-case raw
clock regression also passes.

Set `MPT_ENGINE_PCM_REFRESH=1` with the existing MPT reference/grid/ORG
commands; scripts require the refresh oracle marker. This verifies the
shared headless machine model, not physical video-DMA arbitration or IRQ/
WSYNC. MD1/MD2 sample scheduling, automatic whole-song/API/seek work remain.
See the [MPT plan](../../../../docs/MPT_COMPLETENESS_PLAN.md) for reproduction.

Both native and PORTABLE=1 MPT gates pass ASan/UBSan/leak checks. Final
INIT/PLAY probes assert actual machine refresh stalls, not only oracle
mode selection; final NASM tests cover UINT32_MAX at every entry phase.
Script syntax and whitespace checks pass. Shared CPU/POKEY/PCM code is
unchanged in this milestone.

### Native MPT/MPD whole-song player (2026-12-10)

Private `atari8_mpt_player` now joins INIT 0/2, timed PLAY with its own
RANDOM, PCM reads, STOP/explicit finite EOF, reset and exact replay seek.
It borrows module/bass data and requires the original MPT 2.4 address profile;
no driver bytes, CPU or allocation. Initial silent INIT retains hardware and
resampler phase. The first PLAY follows INIT; subsequent calls use an explicit
scanline grid (module default 312/156, also with NTSC). Overlong calls skip
expired entries without reentrancy. Late errors retain a valid PCM prefix and
remain sticky; failed seeks preserve the previous player. Seek is linear.
Existing NASM kernels remain in use; the new C code coordinates their work.

The mandatory test covers 96 configurations / 315647 frames, chunk invariance,
start positions, STOP/finite EOF, exact seek/reset, call limits and overflow.
An optional external-original-player oracle compares independently scheduled
whole-player PCM/state, including seek/reset, regular/overrun grids,
PAL/NTSC, raw/refreshed clocks and 8/44.1/192 kHz. It shares Sauti's hardware
renderer, so it is not an analog hardware oracle. Public registration,
automatic subsong/loop/length discovery, real full-song conformance and
MD1/MD2 sample/IRQ integration remain open. See the MPT plan for commands.

### Public native MPT/MPD adapter (2026-12-10)

`mpt-experimental` is now registered in the default MaktabaSauti registry.
It requires an explicit codec, `mpt.profile=mpt24`, `mpt.variant=mpt|mpd`
and `mpt.clock=pal|ntsc`; there is no content-based profile guessing.
It owns the module and optional paired bass tables (hex host options), uses
native INIT/PLAY/RANDOM/PCM with headless refresh, and exposes mono S16,
STOP/explicit track0 EOF, reset and exact replay seek. Missing actually used
bass data and call-budget exhaustion are errors, never fake EOF or silence.
Length is still unknown; automatic subsong/loop/length discovery, full driver
profile management and MD1/MD2 song integration remain open. No player bytes
or tables are bundled. The standard build links the five existing NASM
kernels; PORTABLE uses their C counterparts.

The adapter test covers 24 PCM/clock/variant/end-policy configurations,
owned input/profile data, allocation refusal, errors/limits, seek/reset/EOF,
and the public host/default registry. Separate real-file oracles compare
Komar.mpt and the historically padded lifetime.mpt for 20000 PLAY calls each:
3208937 exact PCM frames and 200000 ordered writes per file at PAL/8 kHz.
Neither window reaches STOP/track0 EOF; this is not a song-length proof.
The external-file script reports bounded windows explicitly. Reproduction
commands and the detailed public options are in the MPT plan and API docs.

### Sampler INIT boundaries for MD1/MD2 (2026-12-10)

Private `atari8_mpt_sampler_init_plan/queue` predicts original INIT commands
3 (bank pointer), 5 (MD1 entry), 6 (MD2 entry), 7 (disable). It distinguishes
RTS from blocking-loop entry: command 5 ends before J7, after K1's JSR;
command 6 ends before K2. Only command 6 emits a POKEY write (D207=$18).
Other commands retain hardware latches while PCM advances. Relocated branch/
dispatch timing and optional NASM headless refresh are included. Errors do
not partially publish audio or output. This is a timed sound-side prefix,
not guest RAM mutation, bank binding, controller transition, sample-loop
execution or full MD1/MD2 song playback; audition command 4 is unsupported.

Mandatory timing/overflow/queue tests cover 262144 cases. An external-original
CPU oracle verifies 7768 initialization cases / 6523 exact PCM frames, warm
state retention, D8/D15 patches and the real RTS/J7/K2 boundaries. Whole-player
relocation through xasm checks all 256 code phases: 14336 cases / 19968 exact
PCM frames. These tests cover PAL/NTSC and raw/refreshed clocks; hardware PCM
is shared with the oracle, so analog fidelity is outside the claim. See the
MPT completeness plan for reproduction and remaining controller/IRQ work.

### MD2 controller INIT/pair PCM bridge (2026-12-10)

Private `atari8_mpt_md2_pcm` atomically joins native controller INIC8 state
with the timed INIT-6 sound prefix, then joins uninterrupted K2/K6 pairs with
PCM queues. Sequence/instruments are not advanced. A copied DAC row and
explicit original INIT/current DAC address profile are used; known resident
idle $18 is resolved only at RESSMP+1. Other unmapped reads require exact
external guest bytes. Failed controller/PCM publication rolls back the entire
operation, including late frame-counter overflow. No allocation or imported
CPU hardware state. This is RAW pair timing: refresh/DMA/IRQ, automatic
PLAY scheduling and whole-song MD2 reset/seek/EOF/public registration remain
open. Refreshed INIT prefixes alone cannot make this raw loop refreshed.

Mandatory tests cover 24 configurations / 259916 frames, fresh/warm entry,
idle then both mapped samples, end cursors, exact external reads, chunking
and transactional errors. An original-player oracle starts hardware clean,
executes INIT 0/3/2/6 and 260 idle pairs per case without seeding native
hardware from CPU. It compares all writes, PCM and final hardware/sample
state: 96 cases / 24960 pairs / 531084 exact frames at the standard layout;
two relocated layouts also pass (531084 / 531094 frames). PAL/NTSC, three
rates, both mixes, four start phases and warm DAC/fraction/cursor retention
are included. Hardware renderer is shared; analog fidelity is not claimed.

### MD2 refreshed pair clock (2026-12-10)

Private pair timing and PCM profiles now accept `refresh`. The existing NASM
CPU-clock kernel maps each executed CPU segment onto the headless machine's
nine refresh stalls per line; each VCOUNT read is sampled at its physical
edge before deciding whether to loop. A completed raw pair is never simply
stretched. The mandatory matrix contains 1904 counterexamples to that method.
Raw mode remains available. A split-pair boundary remembers refresh mode;
resume rejects a switch without consuming state. The PCM bridge applies the
same mode to INIT and subsequent pairs. No video DMA/arbitrary IRQ or whole
song scheduler/public MD2 adapter is claimed.

Mandatory coverage: 3808 raw/refreshed phase/path cases, 768 split interventions,
and 48 PCM configurations / 519832 frames. The original clean-start oracle
now checks both modes: 192 configurations / 49920 pairs / 1063176 exact frames.
`MPT_MD2_REFRESH=1` enables original-machine refresh in the optional pair and
split/PLAY/resume oracles, asserting actual stalls in every pair/half. Sampled
pairs pass 133120 cases plus 40960 relocated timing cases; 272396 exact PCM
frames at 8 kHz retain identical hardware/integrator state. These compare
original execution, sharing Sauti's hardware renderer, not analog hardware.
See the MPT plan for commands, scope and remaining PLAY/IRQ work.

### Native MD2 PLAY control-prefix clock (2026-12-10)

`atari8_mpt_md2_control_clock_step` predicts PLAY→R5/INIC2 CPU cycles and
the earlier D207=$18 percussion-write edge. It shares order/pattern timing
with MPT/MPD, with separate MD2 NB/ND note paths, empty-bank branches,
8-bit transposition and code/header/pitch page crossings. An explicit D8
bank/header/pitch-address profile is required. No pitch values, observed
CPU times, sample cursor changes, hardware writes or allocation. Refresh
maps each predicted offset from the same PLAY entry using the NASM clock.

Mandatory coverage: 524288 sequence-equal calls / 262144 drum edges, all
code/header/pitch phases and transpositions, STOP/finite EOF/limits and
atomic refusal. Original-player relocation checks 6144 cases / 49152 calls /
24576 drum edges across all 256 code/header phases, raw/refresh, PAL/NTSC
and 2/16-slot banks. A real spirit1.md2 + D8 window passes 1000 refreshed
PLAY calls, including 82 melodic notes, 49 drum triggers and 8049 writes.
This verifies the control prefix and early drum edge, not the remaining
instrument bus timing, whole-song PCM, IRQ scheduler, duration or subsongs.
See the MPT plan for commands and remaining full-PLAY/sample integration.

### MD2 normal-instrument and RANDOM clock (2026-12-10)

The shared instrument clock now models original MD2 R5/R6: channels 1/0,
owner 2, no normal instrument ticks or RANDOM reads on sample channels 2/3.
It predicts R5→SKCTL and AND RANDOM completion offsets without RANDOM values,
CPU observations or mutable input. Control-prefix plus instrument offsets
are mapped from the same PLAY entry using the NASM refresh clock.
Writes after SKCTL, full RTS/PLAY/sample IRQ scheduling and public whole-song
MD2 remain open; MD1/STOP are unsupported by this clock.

Mandatory tests cover empty anchors (MPT/MPD 209 CPU cycles, MD2 122),
four/two RANDOM ordering over 256 code phases, ignored sample workspace and
error/input preservation. The original MD2 relocation oracle now requires
both control and instrument checks: 6144 cases / 49152 calls, 43008 SKCTL
edges and 24576 RANDOM reads, raw/refresh, PAL/NTSC and 2/16-slot banks.
The real spirit1.md2 window verifies 1000 refreshed SKCTL edges; it contains
no RANDOM reads. Optional `MPT_MD2_INSTRUMENT_MATRIX=1` adds every action,
modulation mode and parameters 0/7/15 to the original-player comparison.
The existing NASM value kernels are reused without rewriting them.

### Native full MD2 PLAY-to-PCM predictor (2026-12-10)

Private `atari8_mpt_md2_play_pcm_step` now predicts the complete PLAY call:
early percussion, SKCTL, four AUDF, AUDC0/1, AUDCTL and RTS, or the nine
STOP clears. It samples its own POKEY copy at predicted RANDOM edges after
applying any early drum write, without consuming live PCM. Actual profile
addresses/tables are explicit; all player/audio/output changes commit together.
Raw/headless refresh, optional idle tail and finite EOF metadata are supported.
No observed write times, external RANDOM or imported CPU hardware state is
needed. No allocation, automatic song INIT/PLAY/IRQ/sample interruption,
whole-song seek/duration/subsongs or public MD2 adapter is claimed.

Mandatory coverage: 48 configurations / 25108 PCM frames / 288 RANDOM reads,
chunk invariance, gaps/tails, STOP/finite EOF, limits and transactional errors.
The original-player oracle starts standalone playback audio clean through
INIT 0/3/2/6, plans native PLAY before executing the CPU, and compares all
writes/RTS/RANDOM/player state/PCM/hardware. Interleaved-half tests now use
predicted PLAY timestamps, retaining their explicit intervention/input-state
contract. Relocation checks 49152 calls / 289103 exact PCM frames across all
256 code/header phases. Real spirit1.md2 checks 1000 refreshed calls / 8049
writes / 1607 frames at 8 kHz. These are execution-time PCM windows without
song-period gaps/sampler work between PLAY calls, not full-song recordings.

### MD2 continuous split/PLAY PCM bridge (2026-12-10)

Private `atari8_mpt_md2_pcm_begin/resume` queues each sampler half around
native PLAY or an explicit delay, retaining one native audio state. The caller
owns a zero-initialized checkpoint and drains each interval before continuing.
Resume reads current note/drum/DAC state; STOP still emits an in-flight second
D205 before RTS. Sampler/audio/checkpoint/output commit together, including
late queue failures; failed resume can be retried. Unknown external guest
bytes require explicit data, with only resident idle `$18` resolved by default.

Mandatory tests cover 96 configurations / 2996 frames, 24 STOP tails and
24 missing-byte retries, whole-pair equality, retrigger/DAC/delay, checkpoint
consumption and overflow rollback. The original-player half/PLAY oracle now
keeps native audio continuously from clean INIT through both halves and STOP,
without CPU hardware seeds or observed sample bytes/timestamps. Optional
`tests/probe_atari8_mpt_md2_split_pcm_reference.py` checks three code/header
layouts at 8/44.1/192 kHz, raw/refresh, PAL/NTSC and bank 2/16 slots.

This explicitly intervenes after the first D205 with caller-preserved CPU
registers/flags. It does not choose automatic PLAY deadlines, suspend arbitrary
instructions or execute IRQ prologue/epilogue. Whole-song MD1/MD2 scheduling,
public adapters and seek/reset/subsongs/duration remain open. The oracle uses
the shared hardware renderer, not an independent hardware PCM recording.

### NMOS NMI vector selection during BRK/IRQ (2026-12-10)

The shared CPU now allows an edge-latched NMI during BRK/IRQ entry to
redirect both vector reads to FFFA/FFFB. Selection occurs after pushing
PC low and before pushing status, following MAME's Visual6502-verified
[NMOS instruction sequence](https://github.com/mamedev/mame/blob/master/src/devices/cpu/m6502/om6502.lst).
The original return PC and BRK B bit remain on the stack. Entry still takes
seven bus cycles; no timer, PCM or instruction arithmetic changes.

The mandatory SAP gate includes 112 cycle-injection cases across BRK/IRQ,
NMI pulses/held lines and D/C flag combinations. Tests assert all seven bus
addresses, writes, status/return PC, vector consistency, RTI and consumption
of early NMI; late edges retain the existing boundary-delivery semantics.
An already pending NMI wins over IRQ, a held line does not retrigger, and
lowering/reasserting the line and reset are checked. The pre-change CPU
fails this test at the vector-selection assertion.

This improves the shared CPU's explicit NMI API. The SAP machine still
does not deliver ANTIC NMI, and no new VBI/DLI support is claimed. Full
pin-level NMI sampling, late-edge latency and HALT interactions remain open.

### Original fast-timer IRQ dispatch oracle (2026-12-10)

Optional `ACIDSAP_FAST_DISPATCH_FILE=/path/to/pokey_irqtiming.sap` in the
SAP gate executes the original AcidSAP timer-based section, both INX sleds,
CLD/JMP(VIMIRQ) stub, handlers, return paths and assertions. It checks ordered
pass labels/handler entries and the first acknowledge cycle relative to each
STIMER write: +19 for the even path, +18 or +20 for the odd path as allowed
by the author's hardware observations. 228 PAL/NTSC phases yield 456 original
assertions and 456 handler entries. No measurement/assertion code is patched.

This explicitly enables delayed STIMER and begins at 20FA, after the serial
IRQEN section, restoring its required SKCTL=3 and original library IRQ vector.
Screen/OS setup and serial IRQ tests are not run. It verifies interrupt
delivery beyond IRQST observation; it does not promote the experimental timing
profile or claim serial IRQ, complete mode-switch timing or hardware PCM.

### Atomic SKCTL rejection during timer mode changes (2026-12-11)

Rejected SKCTL writes now preserve the pending same-clock join state as
promised by `atari8_pokey_write`. Previously the join marker was cleared
before validating serial-mode bits, affecting a subsequent same-cycle AUDCTL
change. Clearing now occurs only after acceptance; accepted writes and
default/experimental clock profiles retain their behavior.

Mandatory tests exercise 3704 IRQEN/SKCTL rejections over both timer pairs,
28/114 dividers, PAL/NTSC and all rejected values. Pending state is reached
through normal register writes/clocks. Full-state equality after refusal,
reverse AUDCTL transition and 128 subsequent clocks are checked against an
uninterrupted copy. The old core fails the initial full-state assertion.
This verifies the API rollback contract, not external hardware PCM or new
serial/two-tone support.

### VGM/VGZ header volume modifier (2026-12-11)

VGM POKEY now accepts header byte 7C rather than rejecting nonzero volume
modifiers. Encoding follows the original
[VGM 1.71 specification](https://github.com/vgmrips/vgmplay-legacy/blob/master/VGMPlay/vgmspec171.txt):
00..C0 encode 0..192; C1..FF encode -63..-1, with -63 replaced by -64.
The resulting `2^(modifier/32)` gain ranges from 0.25 to 64 and applies
equally to both chips. It changes neither event timing nor stream length.

Gain is calculated once at reset and applied to the unrounded PCM output
after the existing DC filter, before S16 rounding/clipping. Applying gain
to already quantized S16 would lose fractional values and clipping headroom.
`atari8_pcm_feed_u16_gain` shares the current integrator/filter; its unity
path retains existing PCM. Filter/core state remains independent of gain.
Other callers retain their existing unity feed APIs. No C-to-NASM rewrite
or hardware calibration is involved; this is the file's presentation gain.

Mandatory native tests cover all 256 modifier bytes in mono/dual at four
sample rates, finite loops and seek/reset: 2048 configurations / 568832
frames / 428189 clipped samples. The reference applies an independent power
formula and S16 rounding to the unity path's unrounded filter output, checking
both signs, clipping and full hardware/filter-state equality. This proves
the gain transform, not independent analog POKEY fidelity. PCM tests also
cover gain with DC disabled. Public adapter cases check owned header data,
chunking, EOF and exact seek/reset at unity, boost and attenuation, including
the special minimum. VGZ vectors additionally exercise mono/dual gain headers
through independent Python gzip encoding and the public adapter.

Limits remain: full buffered input/expanded VGZ, explicit supported command
subset, no other chips/data blocks/extra header, and the previously documented
POKEY/hardware fidelity gaps. LZSS input/profile/length rules are unchanged.

Validation: VGM/VGZ gates passed with NASM and PORTABLE under ASan/UBSan
and leak checking, including 132 independent gzip vectors / 13 invalid cases.
The other four family gates passed with the new shared PCM code; SAP also
ran original AcidSAP fastirqst/slowinit/fastdispatch. Existing default unity
PCM, timing, seek/reset and EOF regressions remain green. Shell syntax and
`git diff --check` passed. Parallel Opus changes are outside this stage.

### MD1 physical-pointer instrument clock (2026-12-11)

Private `atari8_mpt_md1_instrument_clock` predicts raw R5→SKCTL and RANDOM
read offsets. Mode 1 executes all four normal instrument paths, including
the sample owner, unlike MD2's two-channel mode. It requires the native
post-note physical pointer mask (`frame.live_instruments`), not sequence
selection intent: sample notes clear pointers and instrument-only selection
may restore them. The original control frame and pre-tick instrument state
remain immutable; unsupported STOP/invalid input preserves output.

It reuses the established envelope/action/modulation/filter clock and NASM
value kernels. Mandatory tests cover all 16 masks over 256 code phases,
ordered RANDOM only on live instruments, mode-0/1 equivalence and refusal.
The original MD1 oracle stages pointer liveness before CPU execution and
checks 828 SKCTL edges / 284 RANDOM reads across its existing controller and
sampler-checkpoint tests. R5 is the observed origin of this relative clock;
PLAY→R5 is not predicted. Register-value comparison still uses observed
RANDOM; the timing model itself takes no RANDOM bytes or observed durations.
Real barymag.md1/D15 additionally checks 1000 SKCTL edges, without RANDOM.

`MPT_MD1_INSTRUMENT_CLOCK_ONLY=1` selects focused external PLAY/controller
checks for relocation and real-module probes. Optional
`tests/probe_atari8_mpt_md1_instrument_relocation.py` assembles an external
original player at all 256 code phases with D8/D15 and 2/16-slot banks.
No original player or music bytes are bundled. MD1 control-prefix, writes
after SKCTL, complete timed PLAY/PCM and automatic IRQ/song scheduling remain
open, along with public MD1/MD2 adapters and whole-song seek/subsongs/EOF.

Validation: NASM and PORTABLE MPT gates with the original MD1 pass, including
the existing 96 PCM cases / 344542 frames. The 256-phase matrix checks 34816
PLAY calls / 320512 ordered writes / 32768 SKCTL / 22528 RANDOM reads.
Portable relocated 05EB also passes (128 SKCTL / 88 RANDOM), as does its
original refreshed MD2 split/PLAY PCM oracle. ASan/UBSan, leak checks, shell
syntax and `git diff --check` pass. Other families and shared CPU/POKEY/PCM
remain unchanged; parallel Opus work is excluded.

### MD1 PLAY control-prefix clock (2026-12-11)

Private `atari8_mpt_md1_control_clock_step` predicts PLAY→R5 or STOP→INIC2
entry cycles. It shares order/pattern timing with MPT/MPD/MD2, adding mode-1
sample selection, bank header page crossings, empty slots, pointer clearing
and owner changes. A conventional note cancels sample ownership only when
its physical instrument pointer is live on the owner channel. The clock
retains owner and a separate four-bit physical-pointer mask from INIT 0/2
(both zero); raw sample notes ignore transposition. It requires the actual
D8/D15 bank/header address, not sample bytes or pitch-table values.

Errors preserve sequence/clock/output; finite EOF publishes only sequence end
metadata. STOP clears clock liveness/owner. Raw CPU cycles only: no refresh,
host JSR, IRQ prologue, allocation, hardware writes or PCM. The mandatory test
crosses all 256 code/header phases with D8/D15, 2/16-slot banks, transpose and
setup-bank changes, comparing sequence/owner/liveness with the separate MD1
controller, plus STOP/finite EOF/limit/atomic-error checks.

The original-player oracle predicts R5/INIC2 before CPU execution with its
own persistent native sequence/clock. It feeds the predicted R5 to the
instrument-clock checks instead of importing the observed entry time.
`MPT_MD1_BANK_LOW=0..255` varies the actual guest header low address; the
relocation matrix checks all code/header phases. This closes prefix timing,
not the remaining writes/RTS, self-timed RANDOM/PCM or full IRQ/song scheduler.
Public MD1/MD2 and whole-song seek/subsongs/EOF work remains open.

`atari8_mpt_md1_clock_play_stall` separately predicts the pending WSYNC RDY
contribution from native AFTER_PATCH/BEFORE_DAC checkpoint state and PLAY
entry time. It preserves the one free read cycle, handles expiry, and returns
zero for D15's NOP-only AFTER_PATCH. The oracle adds this to the raw prefix;
no observed machine WSYNC state/duration is imported. It is not generic HALT
or arbitrary IRQ timing. The full original oracle confirms 906 prefixes /
597348 raw cycles plus 60 pending windows / 6000 stall cycles; omitting the
stall exposes a 98-cycle discrepancy at the first affected checkpoint.
The drained-sampler relocation matrix confirms 34816 prefixes / 16002420 raw
cycles over all 256 code/header phases. Real barymag.md1/D15 checks 1000
prefixes / 126643 raw cycles. Pending RDY is covered by the separate full
checkpoint oracle, not inferred from the drained relocation runs.

Validation: mandatory MD1 checks cover 1114112 calls (262144 trigger calls,
98304 cancellations, 65536 STOP) and 58368 entry-RDY cases. NASM/PORTABLE
MPT gates with original MD1 and refreshed MD2 split/PLAY/PCM pass under
ASan/UBSan/leak checking. The final NASM and earlier portable relocation
matrices both confirm the 16002420 raw cycles / 34816 original calls.
Shell syntax and `git diff --check` pass. Other families and shared
CPU/POKEY/PCM remain unchanged; parallel Opus changes are excluded.

### MD1 complete write-tail and RTS timing (2026-12-11)

Private `atari8_mpt_md1_player_write_time` predicts every relative POKEY
write edge and RTS completion. STOP additionally reports INIC2→first clear,
including the variable-clear loop's relocation penalty. Normal mode-1 timing
includes four AUDF, paired-bass table page crossings, KANSMP selection and
the owner-dependent skipped AUDC, then AUDCTL. A finished sample retains
ownership; only cancellation restores all four AUDC stores. The native frame
now records the actual `music.bass_pitch` lookup index, with no change to
register values or playback state.

The plan validates write order/count, a single suppressed owner (or none),
and STOP zeros; failure preserves frame/output. Raw cycles only, no CPU,
allocation, RANDOM acquisition or PCM. Combine it with control/instrument
clocks and the known native RDY-entry contribution. Golden tests cover all
owners/free owner, bass page penalties, branch relocation, STOP/RTS and
malformed-frame rollback.

The original oracle now predicts all write/RTS edges before CPU execution,
without observed first-write or return times: 906 calls / 8336 timed writes
across controller/checkpoint cases, including 60 pending WSYNC windows.
Real barymag.md1/D15 adds 1000 calls / 9336 writes. The 256-code/header-phase
relocation matrix requires the full write-tail/RTS marker as well as prefix
and instrument timing. Value comparison still uses observed RANDOM, so this
completes one-call timing, not a self-contained PCM/IRQ/song player. Native
timed RANDOM acquisition, PCM integration, automatic scheduling and public
MD1/MD2 seek/subsongs/EOF work remain open.

Validation: full NASM/PORTABLE MPT gates with original MD1 and refreshed
MD2 split/PLAY/PCM pass under ASan/UBSan and leak checking. Both relocation
matrices confirm 34816 RTS edges / 320512 timed POKEY writes, including
STOP and free-owner paths. Existing value, sampler/checkpoint and PCM
comparisons remain green. `git diff --check` passes; shared CPU/POKEY/PCM,
other families and parallel Opus work are unchanged by this stage.

### MD1 one-call PLAY with native RANDOM and PCM (2026-12-11)

Private `atari8_mpt_md1_play_pcm_step` combines the control, instrument and
write-tail clocks, reads its own POKEY copy at predicted RANDOM edges and
queues every write through RTS (plus an optional explicit idle tail).
Player/audio/output commit together; errors preserve all three, while
finite EOF publishes only sequence end metadata. It requires drained mono
audio, initialized native state and explicit player/bank/bass addresses.
No CPU, observed RANDOM/timestamps or allocation. Existing NASM kernels
remain in use; the new C code coordinates state rather than replacing them.

Raw clocks with known checkpoint entry RDY and refreshed clocks without
entry RDY are supported. Refresh combined with entry RDY is explicitly
unsupported until MD1 sampler refresh checkpoints are modeled. Mandatory
coverage: 144 D8/D15, PAL/exact-NTSC, 8/44.1/192-kHz, linear/nonlinear,
ordinary/RANDOM, raw/refresh/RDY configurations; 123596 frames and 1584
scalar-checked own RANDOM reads. Includes chunk sizes 1/257, STOP, finite
TRACK0 EOF, idle tails and atomic late queue/time overflow errors.

The original-player oracle compares exact PCM, final hardware/integrator,
own RANDOM and write/RTS edges for each call; the 256 code/header-phase
matrix requires these checks too. Each call uses a diagnostic hardware and
integrator seed from the CPU oracle. This verifies one whole PLAY, not
continuous native INIT/sampler/PLAY or whole-song fidelity. Both paths use
the same POKEY/PCM model, so this is not independent analog hardware proof.
Automatic MD1/MD2 IRQ/call scheduling, refreshed MD1 sampler checkpoints,
public adapters and full seek/reset/subsong/end acceptance remain open.

Validation: full NASM/PORTABLE MPT gates pass under ASan/UBSan/leak
checking with original MD1 and refreshed MD2 split/PLAY/PCM. Full MD1
oracle: 906 calls / 30212 exact frames, including 60 pending RDY windows;
real barymag.md1/D15: 1000 calls / 25800 frames. Each 256-phase matrix
confirms 34816 calls / 972531 exact frames, 320512 timed writes and 22528
RANDOM reads. Shell syntax and `git diff --check` pass. Other families,
shared CPU/POKEY/PCM and parallel Opus changes are outside this stage.

### MD1 continuous INIT/sampler/PLAY bridge (2026-12-11)

Private `atari8_mpt_md1_stream_pcm` queues native INIT 5 through J7 entry,
individual DAC writes and final RTS tails, parks at all seven instruction
checkpoints and resumes around native PLAY in one transaction. It derives
pending WSYNC entry RDY and the final trigger/cancel/keep action itself.
Old X/Y, loaded A, in-flight writes after STOP and empty-trigger guest reads
retain the existing clock semantics. Failed PLAY/queue/resume preserves
player, clock, audio and output together. `loop` queues the original mode-1
K1 backedge/JSR, including branch relocation, then parks at the next J7.
Every interval must be drained before proceeding. No allocation, CPU or
imported hardware/RANDOM/PCM phase is required.

Mandatory coverage: 14 D8/D15/checkpoint configurations, 112 resumes and
112 K1 loops; STOP tails, EOF, queue ownership and atomic late queue errors.
The original-player oracle adds 168 continuous cold-reset configurations:
INIT 0/3/2/5, explicit PLAY between sampler checkpoints, first sample/page-end,
STOP, PAL/exact NTSC, 8/44.1/192 kHz, ordinary/RANDOM and linear/nonlinear.
It compares every PCM interval and final POKEY/integrator without hardware
seeds or observed read/timestamp inputs. Exact NTSC is configured on both
cold integrators rather than using the machine's rounded default.

This is continuous playback at explicit host-managed checkpoints, not an
automatic hardware IRQ scheduler. The host preserves A/X/Y/P around PLAY;
mode must remain MD1 for K1 looping. All refresh is explicitly unsupported
by this bridge until refreshed MD1 sampler checkpoints exist. Automatic
IRQ/call scheduling, public MD1/MD2 adapters and complete song seek/reset,
subsong/end acceptance remain open. Both oracle paths share POKEY/PCM, so
this does not establish independent analog hardware fidelity. Shared sound
code, other Atari families and parallel Opus changes remain outside scope.

Final continuous original-code comparison: base layout, 168 configurations /
2856 PLAY calls / 87528 DAC writes / 839489 exact frames; ORG $05c2,
839566 frames; ORG $05eb, 839520 frames with the same case/call/write counts.
Relocations cover both K1 branch durations and changed PLAY page crossings.
Mandatory tests also cover two late missing-byte refusals/retries after
empty triggers and PLAY EOF retaining the parked checkpoint.

Validation: full NASM/PORTABLE MPT gates pass under ASan/UBSan/leak
checking with original MD1 and refreshed MD2 split/PLAY/PCM. Both confirm
839489 continuous frames in the base layout; the final NASM probe also
passes both extra relocations. Shell syntax and `git diff --check` pass.
Parallel Opus changes are excluded from this stage and commit.


### MD1 uninterrupted sampler with headless refresh (2026-12-11)

Private `atari8_mpt_md1_clock_open_timed` adds optional ANTIC refresh to
fresh uninterrupted D8/D15 bursts, using the existing NASM CPU-clock kernel.
The model covers WSYNC's free read being consumed by refresh, per-half D15
write timing, page transitions and RTS. Private sample PCM audition exposes
the same option; seek retains it. Existing entry points stay raw-clock.
Original player execution verifies write edges and exact sample PCM.
Coverage counts, oracle identity and limitations are recorded in
[the MPT plan](../../../../docs/MPT_COMPLETENESS_PLAN.md#md1-ciągły-sampler-z-odświeżaniem-antic-2026-12-11).
Refreshed intervention checkpoints, continuous INIT/sampler/PLAY refresh,
automatic IRQ scheduling and public MD1/MD2 remain open. This is not analog
hardware conformance. Shared CPU/POKEY/PCM and other format families are
unchanged.


### MD1 refreshed INIT/sampler/PLAY checkpoint bridge (2026-12-11)

All seven MD1 boundary/resume paths now retain optional headless refresh,
including in-flight lower writes, page/retrigger/empty/STOP tails and K1
looping. `stream_pcm_init_timed` selects the profile; PLAY must match it.
Known WSYNC RDY is applied during PLAY's first two CPU reads, then the
remaining cycles are mapped from their resulting refresh phase. Native
RANDOM, write edges and PCM use that one timeline. Original code is compared
from cold INIT through interleaved sampler/PLAY and STOP without hardware
seeds or observed timestamp/RANDOM inputs. Existing NASM kernels remain in use.

Coverage, mutation controls and remaining whole-song/public/IRQ limitations:
[MPT plan](../../../../docs/MPT_COMPLETENESS_PLAN.md#md1-odświeżane-wznowienia-initsamplerplay-2026-12-11).
Earlier statements that refreshed checkpoints/bridge are unsupported describe
historical stages. This remains explicit host-managed checkpoint playback,
not an automatic arbitrary-PC IRQ scheduler or independent analog PCM proof.


### Joined-pair clock phase and pending borrow (2026-12-11)

A clock-only AUDCTL change now preserves the raw joined counter phase in
unambiguous cases instead of reloading from AUDF. Fast-to-slow low borrows
retain their wrapped count/output deadline and any terminal high carry.
Late pair reloads mask old source pulses; STIMER suppresses a future high
borrow and wins coincident IRQ latching while committed waveform edges remain.
Mandatory golden wave/IRQ tests and separate C012294 differential matrices
cover these boundaries. Default experimental timing flags are unchanged.

Exact coverage, reference identity, negative controls and still-open reset,
mode-switch, late slow IRQ and whole-song PCM limits are recorded in
[the RMT plan](../../../../docs/RMT_COMPLETENESS_PLAN.md#rmtsappokey-zachowanie-fazy-połączonej-pary-przy-zmianie-zegara-2026-12-11).
The broad reset-without-STIMER diagnostic remains nonzero and is not a PASS.
This does not establish full POKEY or analog hardware conformance.

The filter-2 latch error found in checkpoint `ea19232f` is fixed: retained
terminal carries clock the pending sample, and disabling the filter cancels
it. Coverage now includes 112 mandatory golden traces and a separate C012294
matrix of 660,128 cases checking routing changes and STIMER. The five-family
regression gates passed; exact scope and remaining limitations are recorded
in [the follow-up](../../../../docs/RMT_COMPLETENESS_PLAN.md#rmtsappokey-filtr-przy-zachowanym-terminalnym-carry-2026-12-11).


### POKEY clock boundaries and real RMT prefixes (2026-12-11)

The joined clock conversion handles a just-completed slow pulse (phase zero).
Independent fast-to-slow transitions retain AUDF sampled before the write;
filter sampling also sees queued slow-divider pulses. A focused clock gate
is part of the RMT runner, with 208 mandatory golden PAL/NTSC traces and
optional separately supplied C012294 comparisons. Verification
removed the two remaining mismatches in the measured 59 one-second RMT
prefixes, and the final five-family sanitizer gates passed. This is not
whole-song or analog PCM acceptance.

Integration status, exact validation scope and outstanding broad clock-switch
limitations are recorded in [the RMT plan](../../../../docs/RMT_COMPLETENESS_PLAN.md#rmtsappokey-końcowa-integracja-granic-zegara-2026-12-11).


### Native MD1 instruction loop and automatic callback PCM (2026-12-11)

`atari8_mpt_md1_exec` represents the complete MPT 2.4 J7/K1 sampler loop,
including D15 NOPs, registers, page tails and pending WSYNC. The private
`atari8_mpt_md1_run` schedules preserving callbacks at actual instruction
boundaries on an explicit first-deadline/scanline grid. It uses native PLAY,
existing NASM clock/music kernels and continuous PCM; no observed CPU times
or RANDOM values drive the automatic predictor. Optional guest reads still
require explicitly supplied RAM outside the bank.

The focused runner is part of the MPT gate. Original-code comparisons cover
306 automatic profiles and a bounded real MD1+D15 prefix; NASM and portable
sanitizer runs passed. This remains private, with an explicit host profile,
not hardware IRQ or public whole-song/seek/subsong acceptance. Exact counts,
RAM placement, finite-EOF policy and remaining work are in
[the MPT plan](../../../../docs/MPT_COMPLETENESS_PLAN.md#md1-wykonanie-całej-pętli-i-automatyczny-profil-playpcm-2026-12-11).


### Canonical MPT-family images and memory placement (2026-12-11)

Private `atari8_mpt_load` components normalize historical tracks, rebase
module pointers and place sample banks without overlapping the module or
reserved standard-player memory. A new NASM/SSE2 kernel handles nonzero LE
pointers, with a portable fallback. The real MD1 reference test now uses
these components. Optional external ASAP transfer comparisons validate the
canonical module bytes; no ASAP source is bundled into the product.

These components remain outside the public MPT/MPD adapter. Owned streams,
guest workspace, standard MD1 scheduling, public MD1/MD2 and full seek/subsong
acceptance remain open. Exact scope and results are in
[the MPT plan](../../../../docs/MPT_COMPLETENESS_PLAN.md#mptmd1md2-kanoniczne-obrazy-i-planowanie-pamięci-2026-12-11).


### Owning MD1 stream and replay seek (2026-12-11)

Private `atari8_mpt_md1_stream` owns canonical module/bank images and bass
tables, runs silent INIT and exposes PCM reads, reset and transactional
linear seek for the explicit callback profile. Late errors retain the valid
prefix and remain sticky; a call limit is not EOF. STOP drains K1, while
TRACK0 is an explicit sequence-boundary cut. Pure deterministic external
guest reads remain necessary outside the bank; no guest workspace or
standard ASAP dispatcher is inferred. This is not a public MD1 decoder.

Validation scope and remaining work are in
[the MPT plan](../../../../docs/MPT_COMPLETENESS_PLAN.md#md1-własność-strumienia-reset-i-seek-2026-12-11).


### Linked-pair nonterminal slow-to-fast pulse (2026-12-11)

A clock-only AUDCTL write now retains the decrement from an in-flight slow
pulse when the low count is greater than one. Both pairs/dividers share the
conversion; low-byte borrows still require separate propagation handling.
Mandatory independent golden traces and an optional external C012294 matrix
cover subsequent waveform changes, AUDF writes and STIMER. The joined-source
filter-1 preamble is exposed as a separate diagnostic, not silently accepted.

The broad reset diagnostic still fails and its aggregate mismatch count
increased; this change does not establish full AUDCTL correctness. Exact
scope, five-family verification and outstanding errors are recorded in
[the RMT/SAP plan](../../../../docs/RMT_COMPLETENESS_PLAN.md#rmtsappokey-impuls-slow-fast-w-połączonej-parze-2026-12-11).


### Joined source with independent filter clocks (2026-12-11)

Joining source channels 1/2 no longer disables early sampling driven by
independent clock channels 3/4. Source routing and STIMER preserve clock
history. Stable nonterminal slow pulses are also preserved when joining or
separating either timer pair. Mandatory independent fingerprints and optional
C012294 sweeps cover raw waveforms, latches, digital levels, source changes,
STIMER, filter cancellation and long relink tails.

The former joined-source filter-1 preamble is now a strict regression.
Minimum-period joined STIMER and broad AUDCTL sequences still fail; exact
scope and five-family validation are in
[the RMT/SAP plan](../../../../docs/RMT_COMPLETENESS_PLAN.md#rmtsappokey-zegar-filtru-niezależny-od-połączenia-źródła-2026-12-11).


### Minimum-period linked STIMER and retriggers (2026-12-11)

In the existing precise STIMER profile, a retained low waveform no longer
starts a new linked high borrow after reset has begun. Fresh and repeated
strobes are distinguished, and earlier write+4 IRQ cancellation edges survive
retriggering. Already committed sound remains distinct from IRQ cancellation.
Mandatory independent fingerprints and external C012294 sweeps cover both
pairs/dividers, slow/fast timers, AUDF writes, filters and repeated/absorbed
strobes. The former minimum-period failure is now a strict regression.

Default profile selection is unchanged. Exact scope, five-family evidence
and broad AUDCTL limitations remain in
[the RMT/SAP plan](../../../../docs/RMT_COMPLETENESS_PLAN.md#rmtsappokey-minimalny-okres-i-powtarzany-stimer-2026-12-11).


### Linked-clock terminal borrow propagation (2026-12-11)

Clock-only switches preserve committed low/high events and previously
sampled AUDF values in both directions. Separate counters continue while
pending outputs and pair reloads retire once. Independent mandatory
fingerprints and external C012294 sweeps cover both pairs/dividers, raw
outputs, latches, selected IRQ bits and digital levels. The broad aligned
reset clock-switch diagnostic now has zero waveform differences.

Rapid return switches and STIMER intersecting filter sampling still have
explicit failing diagnostics; broad pair-joining remains incomplete. Exact
scope and five-family evidence are in
[the RMT/SAP plan](../../../../docs/RMT_COMPLETENESS_PLAN.md#rmtsappokey-propagacja-terminalnego-borrow-przy-zmianie-zegara-2026-12-11).


### Rapid linked-clock return diagnostic (2026-12-11)

The separate external-reference probe `probe_atari8_pokey_clock_return_reference`
measures both return directions after 0..8 intervening clocks. It reports
raw outputs, filter latches and selected IRQST differences separately over
fixed windows, including writes without an intervening clock. Diagnostic
mode is observational; strict mode currently fails. No product code changed.

Exact profiles, evidence, remaining failures and the rejected prototype are in
[the RMT/SAP plan](../../../../docs/RMT_COMPLETENESS_PLAN.md#rmtsappokey-macierz-szybkiego-powrotu-zegara-2026-12-11).


### Inverse joined-clock writes without a cycle (2026-12-11)

An exact clock-only change and reversal on an already joined pair restores
its previous timer representation if no clock or accepted intervening write
occurred. Reset, a real clock, another accepted write or profile change
invalidates that restoration. A bounded owned prefix copy preserves pending
borrow/reload/AUDF capture state, including in independently copied streams.
Mandatory external golden fingerprints and a strict zero-delay oracle cover
this scope; returns after elapsed clocks still fail separately.

Memory cost, exclusions, five-family evidence and the full still-failing
return matrix are recorded in
[the RMT/SAP plan](../../../../docs/RMT_COMPLETENESS_PLAN.md#rmtsappokey-odwrotne-zapisy-zegara-bez-cyklu-2026-12-11).


### Linked-clock returns after elapsed cycles (2026-12-11)

Returns to either source clock now preserve masked slow pulses, delayed low
outputs, terminal high borrows, sampled AUDF values and filter sampling
in the existing joined-pair conversion. No additional state storage is used.
The original 0..8-clock return matrix now has zero raw/latch/selected-IRQ
mismatches in both directions. Mandatory independent golden fingerprints,
extended selected return delays and full high-byte countdown tails cover
this scope. Earlier failing return counts above are historical.

The separate STIMER/filter-2 failure and broad pair-joining diagnostic remain
open. Whole-song analog PCM and arbitrary interleaved writes are not inferred.
Exact evidence and integration status are in
[the RMT/SAP plan](../../../../docs/RMT_COMPLETENESS_PLAN.md#rmtsappokey-powrót-zegara-po-upływie-cykli-2026-12-11).


### STIMER intersecting a retained linked filter clock (2026-12-11)

A pending high waveform survives STIMER without creating a second, late
filter-2 sample during reset. The original filter-2 diagnostic now agrees
through its full 128-clock window. Independent broad comparison removes
144 filter failures without new raw/latch/IRQ category failures; 224 existing
selected-IRQ cases after fast-to-slow remain open. Mandatory fingerprints
check 2304 PAL/NTSC slow-to-fast/STIMER profiles, including selected IRQ.
The final narrowed filter fix preserves samples from routing changes during
STIMER. All five-family gates, MPT NASM/portable and the explicit
waveform/filter reference gate pass under ASan/UBSan/LSan. The selected-IRQ
failures remain open; this is not full STIMER acceptance.

Scope and current evidence are in
[the RMT/SAP plan](../../../../docs/RMT_COMPLETENESS_PLAN.md#rmtsappokey-stimer-po-zmianie-zegara-a-filtr-2-2026-12-11).


### STIMER IRQ cancellation after fast-to-slow selection (2026-12-11)

The final STIMER reset clock cancels the IRQ even if its timer has switched
to the slow source; the committed waveform remains separate. All 656640
clock-switch/STIMER cases now match raw outputs, both filter latches and
selected IRQST, including the former 224 IRQ failures. A new mandatory set
of 1152 independent fingerprints detects the old bug. Five-family gates,
MPT NASM/portable and original Acid checks pass under ASan/UBSan/LSan.
Broad pair-joining and the other whole-song/analog/integration limits remain.
Exact evidence and scope are in
[the RMT/SAP plan](../../../../docs/RMT_COMPLETENESS_PLAN.md#rmtsappokey-anulowanie-irq-stimer-po-przejściu-na-wolny-zegar-2026-12-11).


### MD1 owned zero page and live workspace (2026-12-11)

The private MD1 stream can now run without an external guest reader for
zero-page accesses. It owns the cold $00..$EB seed and reconstructs $EC..$FF
from completed native PLAY and the live sampler, including the track pointer
left by explicit STOP. Existing explicit callbacks retain priority.
Reset/seek restore the owned seed and dynamic state. Unknown non-bank
addresses outside zero page remain unsupported; stack, driver code and I/O
are not inferred. Public MD1 and MD2 integration remain open.

Independent original-player checks validate all 20 workspace bytes after
every instruction. A new 64-profile PCM/reset oracle uses matching canonical
bank headers and the native stream without a guest replay trace, including
nonzero workspace reads. Focused original-player and full MPT-family gates pass under
ASan/UBSan/LSan in NASM and portable. Exact scope and limitations are in
[the MPT plan](../../../../docs/MPT_COMPLETENESS_PLAN.md#md1-własna-strona-zerowa-i-żywy-workspace-2026-12-11).


### MD1 physical reads from owned input images (2026-12-11)

The default private MD1 guest reader now maps the owned canonical module
payload and the complete bank image after zero page. The module's six-byte
file header is excluded; the bank's descriptors, sample data and trailing
bytes are included. Explicit callbacks retain priority. Missing regions
still fail without modifying the output byte; stack, driver code and I/O
remain open. Public MD1/MD2 integration is still pending.

Tests cover every address for 16 layouts plus wrap/overlap/FFFF boundaries.
An external ASAP comparison verifies 2204928 payload bytes over 4176 images.
Image and focused original-MD1 gates pass under ASan/UBSan/LSan in NASM and
portable. This mapping evidence does not establish whole-song playback
through the remaining unknown memory regions. Exact scope is in
[the MPT plan](../../../../docs/MPT_COMPLETENESS_PLAN.md#md1-fizyczne-odczyty-posiadanych-obrazów-wejścia-2026-12-11).

### 2026-12-12: ostatni takt wolnego borrow przy rozłączeniu pary

<span style="color: #006A4E;">wykonane 2026-12-12 — korekta, nowe odciski, bramki pięciu rodzin i skupiony wzorzec zweryfikowane.</span>

Wspólny POKEY zachowuje końcowe zawinięcie niskiego licznika przy
rozłączaniu wolnej pary, zamiast przeładować go z niezależnego AUDF.
Nowa regresja i bezpośredni lokalny wzorzec obejmują waveform, oba
zatrzaski i ważony poziom cyfrowy, nie potwierdzają naprawienia IRQ.
Szersza macierz zachowuje także niezgodne sąsiednie fazy i błędy prefiksu.
Wyniki i zakres: [plan RMT, etap 2026-12-12](../../../../docs/RMT_COMPLETENESS_PLAN.md#saprmtpokey-zachowanie-końcowego-borrow-przy-rozłączeniu-wolnej-pary-2026-12-12).
Żadna z pięciu rodzin nie jest przez ten etap ogłaszana ukończoną.


### 2026-12-12: wysoki licznik i IRQ po rozłączeniu wolnej pary

Wspólny POKEY zachowuje już zatwierdzone zdarzenie wysokiego licznika
oraz pomija stary impuls źródła po rozłączeniu pary. Obowiązkowa regresja
obejmuje teraz także wybrane IRQ: 38 przebiegów PAL/NTSC i 23 092 takty.
Szeroki wzorzec ma zgodne wyjścia/filtry/wybrane IRQ w 21 888 przypadkach
po zgodnym prefiksie, ale nadal 128 konfiguracji z błędem prefiksu.
Nie jest to pełny odbiór IRQ ani ukończenie pięciu rodzin.
Dokładny zakres i walidacja: [plan RMT](../../../../docs/RMT_COMPLETENESS_PLAN.md#saprmtpokey-propagacja-wysokiego-licznika-i-irq-po-rozłączeniu-wolnej-pary-2026-12-12).


### 2026-12-12: filtry wolnej pary 3–4

Wolny niski licznik zachowuje bezpośrednią drogę do filtra 1 także
w parze; zatwierdzony wysoki borrow zachowuje wcześniejszą próbkę
filtra 2 po rozłączeniu. Szeroka macierz ma teraz zgodne wszystkie
prefiksy oraz 36 480 przypadków po rozłączeniu (173 564 544 takty).
Obowiązkowe odciski obejmują też prefiksy i obie pary: 122 przebiegi
PAL/NTSC. Sterownik ASAP potwierdza ponadto 1728 wierszy rejestrów
stereo RMT; nie jest to dowód zgodności analogowego PCM.
[Zakres i odbiór w planie RMT](../../../../docs/RMT_COMPLETENESS_PLAN.md#saprmtpokey-filtry-wolnej-pary-34-i-pełne-prefiksy-rozłączeń-2026-12-12).


### 2026-12-12: instrukcyjny sampler MD2

Nowy prywatny `atari8_mpt_md2_exec` zachowuje częściowo wykonane K2–K8
pomiędzy dowolnymi instrukcjami: rejestry, pełny binarny P, kursory,
wewnętrzny powrót i osobne opkody perkusji. Obsługuje VCOUNT, koniec
ramki, fizyczne odczyty, jawne pauzy i clock NASM/portable. Nie jest
jeszcze automatycznym INIT/PLAY ani publicznym dekoderem.
Samowystarczalna regresja jest w pełnej bramce MPT; opcjonalny oryginał
porównuje każdą instrukcję i wybrane przebiegi PCM.
[Zakres i odbiór](../../../../docs/MPT_COMPLETENESS_PLAN.md#md2-sampler-zatrzymywany-pomiędzy-dowolnymi-instrukcjami-k2k8-2026-12-12).


### 2026-12-12: automatyczna siatka PLAY/PCM MD2

Prywatny `atari8_mpt_md2_run` planuje PLAY na jawnej siatce linii,
czeka na granicę instrukcji i zachowuje pełny kontekst samplera przez
wrapper 22+22 cykle CPU z istniejącym zegarem NASM/portable. Zachowuje
oddzielne STA/LDA bez nowego triggera, aktualizuje DAC i kończy STOP
przez pozostałe instrukcje oraz RTS. Ma własne czasowane odczyty POKEY
i VCOUNT; pozostała pamięć spoza banku nadal wymaga callbacka.
Regresja obejmuje dziesięć wzorców oryginału (45 720 ramek), częściowe
opkody/Y, finite EOF i błędy bez zmiany stanu. Opcjonalny oryginał daje
170 konfiguracji i 495 760 zgodnych ramek w układzie bazowym. To jawny
harmonogram, bez pełnego dispatchera ASAP, własnej RAM czy adaptera MD2.
[Zakres i odbiór](../../../../docs/MPT_COMPLETENESS_PLAN.md#md2-automatyczna-siatka-play-z-zachowaniem-częściowego-samplera-2026-12-12).


### 2026-12-12: własna strona zerowa MD2

`atari8_mpt_md2_memory` dostarcza jawny zimny obraz strony zerowej,
zmienne po PLAY i dynamiczne bajty F8..FD z wykonawcy instrukcyjnego.
Sonda RUN nie pobiera już RAM z oryginalnej maszyny: bazowe 30 539 odczytów
obsługuje własny model. Po każdej instrukcji/PLAY porównuje wszystkie
256 bajtów. Dodatkowe 512 instrukcji sprawdza każdy adres strony jako
sample data melodii i perkusji, w tym własne wskaźniki. Dotychczasowe
wzorce PCM pozostają identyczne. Nie jest to jeszcze model stosu,
rezydentnego workspace ani całej pamięci; adapter MD1/MD2 pozostaje otwarty.
[Zakres i odbiór](../../../../docs/MPT_COMPLETENESS_PLAN.md#md2-własna-strona-zerowa-jako-dane-próbek-2026-12-12).


### 2026-12-12: własny stos MD2

`atari8_mpt_md2_stack` odtwarza SP i bajty pozostawione przez INIT,
JSR/RTS K6 i zachowujący rejestry wrapper/PLAY, także zagnieżdżone
akcje/modulację i zawinięcie SP. Sonda porównuje cały stos po każdej
granicy; test jednostkowy ma dziesięć hashy wygenerowanych wyłącznie
przez oryginalny CPU. Dodatkowe kontrole obejmują 1024 odczyty obu
niskich stron i wszystkie 256 SP. Macierz RUN ma teraz 266 konfiguracji.
Diagnostyczny `spirit1` dochodzi z jawną własną pamięcią hosta do 17 PLAY,
ale zatrzymuje się na brakującym rezydentnym bajcie 0500h. To nadal
niezaliczony audyt pełnego utworu; publiczne MD1/MD2 pozostaje otwarte.
[Zakres i odbiór](../../../../docs/MPT_COMPLETENESS_PLAN.md#md2-własna-historia-stosu-i-pozostałości-po-play-2026-12-12).


### 2026-12-12: rezydentna pamięć MD2

`atari8_mpt_md2_resident` kopiuje zadany zimny profil MPT 2.4 i wylicza
zmiany INIT/PLAY z własnego stanu, także patche skoków i osiem operandów
samplera odczytywanych pomiędzy instrukcjami. Sonda porównuje cały obszar
2336 bajtów po każdej granicy. Nowy opcjonalny `--song` przyjmuje rzeczywiste
MD2/D8 i sprawdza STOP/naturalny TRACK0, ze zdefiniowaną zimną pamięcią
oraz profilem odczytów I/O. Produkt nadal nie ma domyślnego obrazu
rezydentnego ani publicznego adaptera MD2; zewnętrzny player jest wejściem
sondy/profilu, nie dołączonym kodem produktu.
[Zakres i odbiór](../../../../docs/MPT_COMPLETENESS_PLAN.md#md2-własna-rezydentna-pamięć-profilu-mpt-24-2026-12-12).

Końcowy odbiór rzeczywistego `spirit1` osiąga TRACK0 po 3456 PLAY:
3 327 026 zgodnych ramek PAL i 2 768 365 NTSC, zarówno raw jak i refresh,
w NASM i portable pod ASan/UBSan/LSan. Dotyczy jednej pozycji i jawnego
profilu/siatki; nie oznacza gotowego publicznego dekodera ani niezależnego
pomiaru analogowego POKEY.


### 2026-12-12: własny strumień MD2 i seek/reset

`atari8_mpt_md2_stream` posiada kanoniczny moduł/D8, profil i pamięć;
łączy RUN/PCM ze stroną zerową, stosem i rezydentem w jednym zatwierdzanym
stanie. Ma reset, liniowy seek, STOP/TRACK0 i sticky błędy. Próby z CPU
oryginału obejmują 43 konfiguracje / 261 884 ramki oraz reset/seek do
zapamiętanego PCM wzorca. Fizyczne wpisy wysokości 60..255 korzystają
ze zainicjalizowanego rezydenta, także z operandów po INIT. Opcjonalny
`--song-stream` sprawdza EOF według RAM oryginalnego CPU. Profil pozostaje
zewnętrzny; nie dodano domyślnego/publicznego dekodera.
[Zakres i odbiór](../../../../docs/MPT_COMPLETENESS_PLAN.md#md2-strumień-z-własnością-wejść-resetem-i-seek-2026-12-12).

Końcowy odbiór własnego strumienia przechodzi pełny `spirit1` do TRACK0
po 3456 PLAY: 3 327 026 dokładne ramki PAL i 2 768 365 NTSC, raw/refresh,
w NASM i portable pod ASan/UBSan/LSan. Testy seek/reset kontra niezależny
PCM obejmują krótsze konfiguracje; nie wszystkie pozycje całego utworu.

### RMT: full-duration ASAP reference gate — 2026-12-15

The external subsong probe now accepts `--include-single` and `--report-json`.
It records per-input/tool SHA-256, entry lines, requested lengths and comparison
results. An empty comparison range fails. The self-contained gate test rejects
a difference appearing only in the final row, absent TIME and rejected
references. ASAP conversion and Sauti enumeration failures are recorded
separately, including rejection by both tools.

A local ASAP/ASMA checkpoint compared every declared TIME in 1528 RMT modules:
1927 entries, including 1405 single-song modules and 522 subsongs from 123
multi-song modules, with 9,708,684 exact register rows and no playback failures.
Six additional inputs remain unresolved: three enumeration failures, two entry
count differences, and one extracted module rejected by both tools. After
adjusting failure classification, those six and a complete single-song control
(8920 exact rows) were checked again; strict discovery correctly failed.
The decoder and register comparison algorithm were unchanged. This measures
video-frame register snapshots of the standard ASAP player through metadata
TIME, not intervening writes, original modified drivers, PCM or physical endings.

Set `RMT_REFERENCE_FULL_DURATION=1` with `RMT_REFERENCE_CORPUS` and `RMT_ASAPSCAN`
for the optional strict gate, including single-song inputs and the report
`build/rmt-regression/asap-subsongs.json`. Known discovery gaps fail this gate.
See `docs/RMT_COMPLETENESS_PLAN.md` for scope, reference revision, unresolved
input names and local evidence paths. No external player or music is bundled.
The complete self-contained RMT suite passed with ASan, UBSan and leak detection.
The final oracle-classification tests also passed. Other family gates were not
repeated for this test/documentation-only change; the shared core was unchanged.

### MD2: public explicit-resource decoder — 2026-12-15

`maktabasauti/maktabasauti_md2.h` exports `maktabasauti_md2_codec_init`.
It fills an application-owned `md2-experimental` descriptor for a custom
registry, using existing `user_data` without extending the host/open ABI.
Supply a complete D8 file, the 2336-byte original-layout cold resident at
PLAY-3 (not the whole OBX), PLAY/wrapper addresses, explicit scanlines and
first-PLAY delay; optionally supply 236 cold low-RAM bytes. Register the
descriptor and use the standard decoder open/read/seek/reset/close API.
Active decoders copy all resource images and never revisit descriptor
resource pointers on reset/seek. Descriptors must outlive registries/decoders;
resource definitions/bytes must remain valid for future opens.

`mpt.clock=pal|ntsc` is required. Rate is 8000–192000 Hz; start position,
PLAY limit, seek limit and strict/track0 endings use the MPT options documented
in `docs/MPT_COMPLETENESS_PLAN.md`. Refresh, nonlinear mixing and DC blocking
are enabled. No default resident, automatic sample-file lookup, loop mode,
subsong inference or full ASAP dispatcher is introduced. The default registry
still cannot auto-open a raw MD2 without its resources. All allocation uses
the host, with allocation refusal reported separately from the PLAY limit.
Production builds include this adapter and the existing NASM relocation
kernel; no new CPU interpreter, external source or driver binary is shipped.

Final ASan/UBSan/leak acceptance passed for NASM and portable MD2. The public
API matched the original CPU in 57 configurations / 217,150 initial PCM frames
per backend across ORG $0500/$0564/$0570, with reset/seek/failed-seek checks.
The entire local `spirit1` start 0 also matched through independently observed
TRACK0/EOF: PAL 3,327,026 frames and NTSC 2,768,365, 3456 PLAY calls each, on
both backends. Whole-song seeking was not exhaustively checked; original-PCM
seek comparison covers the shorter cases. A wrong-public-channel negative
control failed as intended. The original CPU oracle shares Sauti POKEY/PCM;
this is not a hardware or full-ASAP-dispatcher fidelity claim.

The full MPT NASM gate and the main default-registry MPT/MPD build/test passed.
Allocation tests cover the adapter/stream and successive host allocation
failures; two active decoders survive destruction of original resource inputs.
Evidence and reproduction commands are in `docs/MPT_COMPLETENESS_PLAN.md`
and ignored `build/md2-public-audit/`; no profile or music was added to the
product. Default profiles/dispatch, broader MD2 corpus/subsongs and the MD1
public decoder remain work toward the complete five-family goal.

### LZSS POKEY: bounded compressed-input streaming — 2026-12-15

The default registry now includes the explicitly selected codec
`lzss-pokey-stream-experimental`. It uses `host.read` without mapping/copying
the entire compressed input. Current/legacy LZSS8/12/16 share the existing
token decoder through a 21-byte real input window: at most 20 token/flag bytes
per frame plus one lookahead byte. No input-sized or expanded-register image
is allocated. The measured adapter state is one 4536-byte allocation on x86-64,
with no read/seek/reset allocations. Generic SDK reader/probe buffers are
additional fixed storage; normal SDK open still requires its probe prefix.

Profile/clock options are explicit. Unknown-size, nonseekable inputs work;
WOULD_BLOCK during read is resumable and may accompany valid PCM. Optional
`lzss.frames` supplies an exact duration, checked during playback; otherwise
length remains unknown. Limits remain 8 MiB of compressed input and up to
one million register frames. Late corrupt data/I/O/limit errors retain the
valid PCM prefix and are not EOF. Seek/reset/loop require seekable input.
Failed seek restores the old reader/audio state; failed reader restoration
becomes sticky I/O. The SDK's existing sticky-seek-error policy requires a
successful seek/reset before further read after WOULD_BLOCK on seek.

ASan/UBSan/leak acceptance passed: 36 profile/version/clock/rate PCM cases
against SAP R, source fragmentation/stalls, exact and invalid lengths,
loop/seek/reset, reader rollback and recovery, allocation refusal and the full
public default-registry path. A 41,472-byte input opened in the adapter after
31 bytes and reproduced 2106 PCM frames through 8289 temporary stalls. The
full SDK path checked independent bytewise inputs larger than its 16 KiB
probe prefix, both with and without seek support. 300 external lzss-sap cases
(64,140 register frames) matched contiguous and pull paths; 24,576 bounded
malformed-input trials agreed. A deliberately shortened 20-byte window failed
the nine-copy boundary case. Shared POKEY/PCM and other family engines were
unchanged. See `docs/RMT_COMPLETENESS_PLAN.md` for precise scope and evidence.
The existing `lzss-pokey-experimental` retains full upfront validation and
owned compressed input; callers choose the input policy explicitly.

### VGM: defined reserved command widths — 2026-12-15

VGM 1.61/1.70/1.71 now skips the specified reserved ranges 32–3E (one operand),
40–4E (two), C9–CF and D7–DF (three), E2–FF (four). Operand bytes do not become
POKEY writes, waits or EOF. Truncated operands fail; loop points inside them
remain invalid. Reserved commands count toward parser/finite-loop budgets.
Other chip/undefined commands retain explicit unsupported results.

ASan/UBSan/leak acceptance passed on NASM and portable: 222 opcode/version
cases, 633 operand truncations, 144 PCM/core/timeline comparisons (76,620
frames) with mono/dual chips, two clocks, four rates, finite/infinite loops,
seek/reset. The public adapter checks all 74 codes; the main default-registry
suite also passed. Six added VGZ cases include gzip-member splits inside an
operand, with GD3 and loop/seek checks. A deliberately short skip failed the
new conformance test. The shared renderer and other family engines were
unchanged. See `docs/RMT_COMPLETENESS_PLAN.md` for the pinned wire reference,
precise test scope and local evidence. `ATARI8_VGM_OUT` selects an isolated
output directory for the standalone VGM suite.

### SAP-B/C GTIA speaker coverage — 2026-12-15

The existing active-low CONSOL speaker mix now covers host-scheduled
SAP-B/C as well as continuous D/S. Previously B/C latched GTIA writes but
omitted them from PCM. Mirrors and low-bit isolation remain unchanged;
write/edge counters now include B/C. The ordinary non-SAP machine profile
keeps its existing behavior. No COVOX or external player code is added.
Speaker gain remains provisional, with the existing post-POKEY saturation
and shared DC blocker; hardware-calibrated amplitude is not claimed.

Tests cover 96 bus/mix configurations (172800 clocks, including POKEY
sums 0/30/60), 64 native PCM/EOF/seek/reset configurations and 16 public
adapter configurations. An optional external ASAP gate renders the same
16 GTIA-only positive/negative fixtures with both players: audible bit-3
transitions, silence when only other bits change, and equal stereo channels.
This verifies activity/routing, not exact reference PCM or timing.
Set `SAP_ASAPCONV` when running `tests/run_atari8_sap_tests.sh`.
The previous B/C implementation fails the new negative control.
Full evidence and remaining limits: [five-family plan](../../../../docs/RMT_COMPLETENESS_PLAN.md#sap-bc-głośnik-gtia-według-zachowania-asap--2026-12-15).

### RMT: independent ASAP entry maps — 2026-12-15

The full-duration reference gate now checks the INIT wrapper emitted by
external ASAP and obtains its entry map independently of native discovery.
It can compare playback even when native enumeration fails or counts differ;
strict discovery still fails, and equal counts with different start mappings
also fail. Unknown wrappers, changed module images and overlapping critical
segments are rejected. No decoder fallback or external player is introduced.

The complete local corpus now covers 1533 ASAP-accepted modules, 1938 entries
and 9739879 exact logical register snapshots through all declared TIME.
This adds 11 entries / 31195 snapshots in five formerly skipped modules.
Three enumeration failures, two count differences and one file rejected by
both tools remain visible; the strict gate returns failure.

ASAP metadata is not the final authority on playable entries: its scanner
can abandon a song at a numbered zero track, while its original player can
later activate an instrument. Twelve synthetic mono/stereo cases preserve
this distinction (768 additional exact snapshots). Firstie's explicit entry
38 also matches the original player for 300 snapshots, including 108 with
nonzero channel volume. It must not be dropped just to match ASAP's count.
These are register observations, not bit-exact PCM or hardware validation.
See the [full evidence and open cases](../../../../docs/RMT_COMPLETENESS_PLAN.md#rmt-niezależne-mapy-wejść-asap-i-pełny-korpus--2026-12-15).

### MD1 full binary P before owned stack memory — 2026-12-15

The private J7/K1 executor now retains full binary-mode P instead of only
N/Z/C. Loads, CMP, shifts and index updates preserve unrelated I/V/U;
canonical INIT 5 starts with P=$24/$25 for D8/D15. U must be set and B/D
clear; a caller with another known I/V state sets it explicitly before
execution. Invalid states are rejected atomically. No public ABI changes.

Both NASM and portable pass 122880 exact original-opcode flag vectors,
456 continuous sampler configurations / 9122280 instructions, and 306
callback configurations / 2386438 exact PCM frames. Existing owning-stream
reset/seek/end/limit tests pass. The real barymag.md1/D15 prefix matches
for 1000 PLAY calls / 962762 frames; this is a bounded prefix, not its EOF.
ASan/UBSan/LeakSanitizer pass on both paths. A mutant losing I/V in LSR
while retaining valid U is detected by the independent original-CPU probe.
Owned stack/resident memory and public MD1 integration remain unfinished.
See the [MPT evidence and limits](../../../../docs/MPT_COMPLETENESS_PLAN.md#md1-pełny-binarny-rejestr-p-przed-własnym-obrazem-stosu--2026-12-15).

### MD1 owned stack and preserving PLAY wrapper — 2026-12-15

The private MD1 stream now owns all 256 stack bytes and SP. Native INIT,
K1/J7/J5 JSR/RTS and complete preserving PLAY calls update the retained
physical bytes, including nested instrument/action/modulation calls.
Read/seek/reset preserve the stack with audio and guest workspace; instruction
and PLAY updates commit together. The explicit `wrapper_address` is required
in private stream configuration (15 bytes, >=$0200, below PLAY-3).
An external guest-read callback retains its existing override contract.
MD1/MD2 share byte-storage helpers while retaining separate driver semantics.

Both NASM and portable pass whole-page/SP comparison against the original
program at over 21 million instruction/callback boundaries across three
groups, 233472 forced physical stack-load states and 1024 PLAY action/mode
configurations. Additional NASM action tests cover ORG $0564/$0570.
PCM/seek/reset/end tests and the bounded 1000-PLAY real MD1/D15 prefix still
match. ASan/UBSan/LeakSanitizer pass; an altered PHP status byte is detected.
Shared storage also passes MD2 private/public regression tests.
Resident driver bytes/patches, remaining guest memory and public MD1
integration remain unfinished. See [MPT evidence and limits](../../../../docs/MPT_COMPLETENESS_PLAN.md#md1-własna-strona-stosu-wrapper-i-odczyty-gościa--2026-12-15).

### MD1 owned resident image — 2026-12-15

The private MD1 stream accepts an optional explicit 2336-byte cold resident
image at PLAY-3, copies it and projects original INIT/PLAY state. MD1 and MD2
share the layout projection; MD1 retains four-channel instrument pointers,
sample ownership, D8/D15 WSYNC/NOP patches and instruction-owned live fields.
The channel-2 decoder also updates the volume-table operand in MD1, even
though MD1 does not run the paired melody. This side effect is now included.
Resident mode requires matching physical 256-byte bass tables/addresses.
NULL/0 retains the profile without a resident image. Reset/seek own the cold
resources; missing RAM/I/O remains unsupported. No external code is executed.

Both NASM and portable pass whole-image comparison after INIT/PLAY,
2130432 forced resident-load states, 1024 action/mode configurations and
existing PCM/end/reset/seek tests. Additional NASM profiles cover ORG
$0564/$0570. Observed real prefixes did not naturally read the resident
range; forced vectors check that input path. Freed cold/bass resources,
three allocation failures and malformed profiles are covered. Omitting the
MD1 volume-operand patch is detected by the original CPU oracle.
MD2 private/public regression and the main MPT/MPD registry pass with
ASan/UBSan/LeakSanitizer. Public MD1, remaining RAM/I/O, dispatcher and
broader corpus coverage remain open. See [MPT evidence and limits](../../../../docs/MPT_COMPLETENESS_PLAN.md#md1-własny-obraz-rezydentny-i-wspólna-projekcja-md1md2--2026-12-15).


## MD1 explicit-resource public API (2026-12-15)

`maktabasauti_md1_codec_init()` creates an application-owned
`md1-experimental` descriptor for a custom registry. Resources specify the
cold resident, complete bank, optional low RAM, PLAY/wrapper addresses,
grid/delay and explicit D8/D15 selection. Active decoders own all resource
bytes for read/reset/seek. Existing registry ABI and default discovery are
unchanged. Missing memory outside the strict owned profile is unsupported;
this is not a complete cold-machine or ASAP dispatcher implementation.

Both NASM and portable pass public SDK comparisons against the original
MPT 2.4 player from pinned ASAP: 46 configurations/357083 exact frames,
32 cold/nonzero-seed configurations/321804 frames, and the bounded
barymag.md1/D15 prefix of 1000 PLAY/962762 frames. Reset and the final PCM
frame after seek match too. The real prefix ends at LIMIT, not natural EOF.
The seeded public cases naturally perform zero out-of-bank sampler reads;
forced memory vectors and raw-profile evidence remain separate. The CPU,
POKEY and PCM machinery is shared by the test oracle, so this is not
independent ASAP-renderer or analog hardware equivalence.

Adapter ownership/PCM is checked in 24 D8/D15, clock, rate and end-policy
configurations. Additional NASM profiles cover ORG $0564/$0570. Allocation
failures, malformed resources/options, SDK state isolation, EOF/LIMIT,
failed seeks, main MPT/MPD linkage, C99/C++17 headers and ASan/UBSan/LSan
pass. A test-only adapter forcing D15 through D8 is rejected by PCM.
Run `make test-atari8-md1`; the existing MPT/five-family gate includes it.
See [MPT evidence, use and remaining limits](../../../../docs/MPT_COMPLETENESS_PLAN.md#md1-publiczny-adapter-z-jawnymi-zasobami-d8d15--2026-12-15).


## Opt-in RMT subsong recovery (2026-12-15)

`rmt.subsong.lines=auto` builds and owns a recovered map during open.
Strict inspection and playable-prefix selection remain available unchanged;
this is an explicit numbering policy. Preflight uses separate coverage so a
malformed candidate cannot hide later aligned entries. Invalid first paths
still fail atomically. Finite silent/null tails are excluded only with known
cold RAM below $CB and the 101-event bound; later real patterns preserve an
entry. This checks inference paths, not every instrument or natural ending.

Fresh checked ASAP INIT maps agree for 1532 of 1533 accepted corpus modules.
At Arion Line Title, Perplexity and Pang Ingame 4 recover the reference maps;
Flatfish's silent extra candidate disappears. Firstie's independently active
extra entry remains, and ASAP rejects Dimos Quest Ingame. Strict discovery
therefore still exits 1. Corpus playback checking in this stage covers one
register snapshot per reference entry; a separate seven-module subset covers
40115 register snapshots through full ASAP TIME values. Nine recovered SDK
entries match explicit-line PCM/reset/seek and EOF at an explicit 500 ms
limit, not a natural ending. A premature null-is-silent mutant is detected.
See [recovery use, evidence and limits](../../../../docs/RMT_COMPLETENESS_PLAN.md#rmt-jawne-odzyskiwanie-map-podutworów--2026-12-15).


## SAP COVOX D600 (2026-12-15)

Executable SAP B/C/D/S now accepts `COVOX D600`. Like pinned ASAP, the tag
implies stereo without requiring STEREO. Other addresses are unsupported;
malformed/duplicate tags fail atomically. SAP-R is unchanged: its register
stream does not carry COVOX sample writes. No external player code, filter
or lookup table is bundled.

The explicitly enabled device decodes the complete D600–D6FF page, with
four latches selected by address & 3. DACs 0/3 sum on the left and 1/2 on
the right. All four cold latches are 128. Writes commit after the old level
has occupied the write's full modeled bus cycle, including dummy/RMW
accesses handled by the shared CPU. A repeated value counts as a write but
not an edge. Reads expose the independent backing image, following ASAP's
software profile; writing a DAC does not change those RAM bytes. Without
the declaration the existing expansion-write behavior is retained.

Signed external levels are cached only when a latch changes. For each side,
`sum = DACa + DACb - 256`, and the normalized contribution is the symmetric
nearest integer to `sum * 131070 / 1023`. This follows ASAP's relative
COVOX/POKEY delta scale (2 units per DAC step versus peak compressed POKEY
1023), normalized to Sauti's 65535 peak. It is not a measurement of analog
hardware gain. POKEY retains Sauti's own transfer curve. COVOX and the
existing provisional GTIA contribution add after that curve, before final
S16 clipping and with the normal DC filter; negative external levels can
cancel a positive peak without being lost to an earlier saturation stage.
The declared-COVOX path uses signed input consistently from INIT/reset.

`atari8_pcm_feed_s32` adds a signed normalized input to the existing
fractional-time area integrator. Signed areas use defined modulo-2^64
storage and an explicit conversion avoiding implementation-defined casts.
Clipping happens after integration/DC filtering. Legacy unsigned feeds
retain their arithmetic and the PCM state remains 88 bytes on the tested
x86-64 build. The private machine grows from 75928 to 75960 bytes (+32 per
state); existing allocation counts are unchanged and there is no read-time
allocation for COVOX. These size figures are platform-specific, not public
ABI guarantees. Existing NASM kernels are unchanged.

Verification with ASan/UBSan/LeakSanitizer:

| Check | Evidence and scope |
| --- | --- |
| Signed integrator | 24 configurations, 432000 clocks; independent area/DC model, full int32 endpoints, mono/stereo, 8/44.1/192 kHz, PAL/integer and exact fractional NTSC, clipping |
| Device bus and mixed levels | 32 configurations, 384000 clocks plus 8192 backing-image reads; all mirrors, both DAC sums, repeated values, old-level write slot, POKEY/GTIA peaks, linear/nonlinear mix and undeclared-device isolation |
| Native streams | 128 B/C/D/S × DAC × clock × silence/sound × rate configurations; implied stereo, midpoint silence, channel isolation, reset, seek, failed seek and TIME EOF |
| Public adapter | 64 configurations; owned source after input destruction, stereo PCM, TIME EOF and exact seeks at start/middle/last frame/end |
| Independent ASAP renderer | 64 original synthetic programs; 128 WAV renders, 3840 frames at 48 kHz each; implied stereo, midpoint silence, activity, routing and within-renderer equality of paired DACs |
| Negative controls | Wrong DAC routing and clipping the POKEY/GTIA peak before adding negative COVOX are both rejected (exit 1); only disposable source copies are changed |

The ASAP comparison is **not bit-exact PCM equivalence, calibrated gain,
or independent proof of every write's phase**. ASAP uses a different
reconstruction filter; Sauti retains the existing SAP clock profiles,
including rounded NTSC timing. The new signed integrator separately tests
exact rational NTSC capability; this does not change SAP's clock selection.
The 80 ms fixtures end according to their TIME headers, not inferred guest
silence. Real COVOX recordings, finer CPU/DMA phase and analog calibration
remain open parts of the five-family goal.

Sources: external ASAP revision `466f96690aefeb09e51706b793f62a16f87644f0`,
`asap.fu` (initial state, address decoding/routing/delta scale), `asapinfo.fu`
(COVOX header/stereo) and `pokey.fu` (relative POKEY scale). Reproduce with
`SAP_ASAPCONV=/path/to/asapconv make test-atari8-sap`; the five-family gate
also includes the new checks. Optional reference artifacts live in
`build/sap-regression/covox-reference/`.

Stage artifacts: `build/sap-covox-audit/accepted-unit.log`, `reference.log`,
`reference/report.json`, `negative-{route,clip}.log`, `sizes.json`,
`five-family.log`, `inputs.json` (172 unchanged source/reference inputs)
and `tools.json`. The complete `make -j5 test-atari8-pokey-formats` gate
passes (exit 0) with ASan/UBSan/LeakSanitizer and the optional ASAP renderer:
RMT, SAP, LZSS POKEY, VGM POKEY and MPT/MPD/MD1/MD2. This broader regression
is separate from the COVOX renderer scope above and does not establish
complete analog or real-corpus fidelity.


## COVOX instruction-local write timing versus ASAP (2026-12-16)

The optional `run_atari8_covox_cpu_reference.sh` gate compares native COVOX
bus writes with the original CPU in externally supplied ASAP C sources.
A disposable copy renames only the hardware-write implementation and adds
an observer at its original call entry; CPU execution code is unchanged.
The device is a test-only write observer, not ASAP's audio renderer. RAM
readback remains independent from the DAC latches. No source tree outside
Sauti is modified and no upstream implementation is bundled in the product.

This is a raw, no-refresh, IRQ-masked, binary-mode, single-instruction
profile with silent POKEYs. The observer suppresses the unrelated ASAP
scheduler and reconstruction filter. The native CPU executes the same
encoded inputs independently; no reference timing drives native execution.
Native final PC/A/X/Y/SP, write values/addresses/times and unchanged backing
RAM are compared. The 51 forms cover STA/STX/STY, stable SAX and legal/stable
undocumented memory RMW operations reaching COVOX. The five unstable
high-byte store opcodes are excluded, as are decimal ALU and interrupts.

| Matrix | Cases and scope |
| --- | --- |
| Mirror/address/input sweep | 626688 cases: all 256 D600-page addresses, 51 forms, four boundary RAM bytes, both carry inputs, indices 0/1/255 and both machine clocks; entry phases distributed over 0..113 |
| Dedicated phase sweep | 93024 cases: all 114 entry phases for four selected addresses covering every DAC, every form, both carries and both machine clocks; data/index values distributed across phases |
| Total | 719712 cases, 127008 stores and 592704 RMW operations; indexed page crossings, zero-page pointer wrap and instruction fetch near a page boundary |

All 719712 final writes agree with ASAP in timestamp, address and value.
Native execution additionally emits 592704 NMOS intermediate RMW writes,
for 1312416 native writes versus 719712 in this ASAP profile. The original
ASAP `Cpu6502_PeekReadModifyWrite` explicitly models the intermediate write
for POKEY ($D2xx), but not COVOX. We retain the NMOS bus write at final−1,
with the old backing byte, followed by the modified value at final. This
is a known reference limitation, not a reason to remove the native edge.
A future reference which also models that write must match both events.

Every native callback also checks the cached left/right level after the
write. A scalar timeline consumes the old level during the write's full
bus slot and then one slot of the final latch; pending PCM area, fractional
phase and any emitted sample must match. This checks device commit timing,
not just the timestamp printed by the observer. The signed PCM integrator
has its own independent area model from the preceding COVOX stage; this
CPU oracle does not compare the two renderers' PCM.

Two disposable negative controls are rejected: replacing the NMOS old-value
write with a read preserves cycle count/final value but loses the required
DAC write; applying a latch before its bus tick preserves logged write
timestamps but changes pending PCM. Production sources remain unchanged.
The complete SAP gate, including the optional reference, passes with
ASan/UBSan/LeakSanitizer for both the native code and external CPU object.
The external generated source needs POSIX strdup declarations; its warning
policy is separate from native -Werror, without editing the original tree.

A local inventory examined 6337 ASMA SAP headers and found no COVOX tag
(including case-insensitive detection). This is only the available local
collection, not a claim that real COVOX SAP files do not exist. Current
COVOX evidence therefore uses the original synthetic fixtures and the
independent instruction oracle. Real recordings, complete scheduler/refresh
phase, WSYNC/interrupt interactions, unstable stores and analog calibration
remain open parts of the full five-family objective.

Run the focused oracle with:

```sh
SAP_ASAP_SOURCE_DIR=/path/to/asap sh tests/run_atari8_covox_cpu_reference.sh
```

Or set the same variable for `make test-atari8-sap`; it supplements the
existing native tests. It does not replace the separately obtained
`SAP_ASAPCONV` renderer oracle. Inputs use ASAP revision
`466f96690aefeb09e51706b793f62a16f87644f0`; the exact generated C/header
hashes are recorded by the build. Unknown hardware-write definitions fail
before compilation instead of being patched heuristically.
Artifacts: `build/covox-cpu-audit/sap-accepted.log`,
`accepted/reference-inputs.json`, `negative-{dummy,early}.log`,
`asma-inventory.json`, `inputs.json` and `tools.json`.

## VGM POKEY extra-header clock and volume (2026-12-16)

The native parser and owned VGM/VGZ adapter now accept the POKEY-relevant
extra header in VGM 1.70/1.71. The main header ends at the extra header;
nonzero metadata bytes beyond that boundary are not foreign-chip clocks.
The extra-header size, field-relative offsets and complete counted tables
must fit before command data. Malformed unused entries' table extents are
also rejected. Earlier dated statements that extra headers are unsupported
are historical. VGM 1.61 still rejects a nonzero extra-header pointer;
accepted file versions remain 1.61, 1.70 and 1.71.

Clock entries for type 0x1E override only an already enabled second POKEY.
The first matching entry wins; unused-chip entries do not enable devices.
Active clocks retain the 192000..20000000 Hz bounds and reject bit 31;
bit 30 is removed from the effective clock. Volume entries match POKEY and
chip flag bit 0; unknown flag bits are ignored, linked-part entries do not
match POKEY. Relative Q8 volumes are rounded before presentation scaling;
absolute values and zero/mute are supported. Defaults are 256 for mono
and 128 per chip for dual. Each effective volume scales Sauti's existing
channel level relative to that default, together with the existing header
7C modifier after DC filtering and before S16 rounding/clipping. This
preserves legacy unity output and separated left/right routing. It does
not implement libvgm's overall mix normalization or claim identical gain
or PCM to a different renderer.

Dual files with different clocks or gains use two independent command
cursors, POKEYs and mono sample integrators. Each lane quantizes cumulative
44100 Hz command time to its own clock, then interleaves one output frame
with the other lane. Native loops retain both oscillator/filter histories;
reset and staged replay seek reconstruct both lanes. The legacy shared
clock/gain path is retained for equal settings. No CPU/PCM arithmetic or
other format implementation changes; no new allocation during playback.

The specification is the primary
[VGM 1.71 wire description](https://github.com/vgmrips/vgmplay-legacy/blob/master/VGMPlay/vgmspec171.txt).
The independent metadata reference uses separately obtained
[libvgm vgmplayer.cpp at b27cbcd54955513c4a4d88b5f5ebd9e853acca0d](https://github.com/ValleyBell/libvgm/blob/b27cbcd54955513c4a4d88b5f5ebd9e853acca0d/player/vgmplayer.cpp).
`generate_vgm_extra_reference.py` verifies its SHA256
`f1661f89171fea9e674b90e99747236970f89a843bfad9d928e567030f9cdb54`
and extracts the original list parsers, clock/count/volume selection,
fixed-point multiplication, endian helpers and volume table verbatim into
a test-only observer. The stub supplies bytes, file size and the base
POKEY clock; it derives extra offsets independently of native parse results.
No external code is linked into the product or committed in this repository.
The downloaded source also matches Git blob
`08c606108cc7dc68cd65a40ccfc39b7e584aea17`.
This oracle compares valid metadata, not malformed-input recovery policy or
PCM. Native malformed-table rejection is deliberately stricter than the
upstream parser which can truncate lists at file EOF.

Run the focused native/SDK/VGZ regression and optional metadata reference:

```sh
sh tests/run_atari8_vgm_tests.sh
VGM_LIBVGM_SOURCE_FILE=/path/to/pinned/player/vgmplayer.cpp \
    sh tests/run_atari8_vgm_extra_reference.sh
```

The external PCM oracle remains an open item: projected mono comparisons
exercise independent execution and clock domains but share Sauti POKEY and
PCM primitives. They do not prove analog waveform agreement. Other-chip
commands, DAC/data blocks, undefined commands and VGM 1.72 remain outside
this accepted subset. The full five-family objective remains open, including
RMT discovery exceptions, SAP scheduler/analog coverage and MD1/MD2 dispatcher
and resource completeness described in the preceding entries.

Validation for this stage passes with ASan/UBSan/LeakSanitizer:

| Check | Evidence |
| --- | --- |
| Full VGM/VGZ regression | exit 0; legacy native/SDK/GD3/loops/reserved-command/volume tests, owned extra-header playback and 145 independent gzip vectors, 13 invalid streams |
| Extra-header metadata | 131072 exhaustive mono/dual volume combinations; maximum 255-entry tables, first-match/unknown/linked/absent chips, pointer bounds and atomic failure |
| Dual PCM | 300 configurations and 1210050 frames versus separately projected mono streams; five clock pairs, four rates, five gain pairs and three loop policies; seek/reset/finite EOF |
| Focused mono PCM follow-up | 36 configurations and 65088 frames; absolute/relative volumes, mute/clipping, four rates, EOF/reset |
| Canonical libvgm observer | 131072 metadata combinations agree; generated observer is byte-identical to the observer exercised by the full gate; reference invocation skips the redundant native PCM matrix |
| Disposable negative controls | truncated rather than rounded Q8 volume fails metadata; primary-clock timing of the secondary lane fails PCM |

The private x86-64 state grows from 1264 to 1544 bytes, with two 128-byte
lanes included. Public ABI and allocator count remain unchanged. CPU/POKEY
and PCM implementation arithmetic are unchanged; the PCM header now also
states that a zero presentation gain is allowed. No mechanical C-to-ASM
conversion was made for parsing/control work.
Artifacts: `build/vgm-extra-audit/accepted.log`,
`canonical-reference.log`, `mono-accepted.log`, `negative-{rounding,clock}.log`
and `inputs.json`. The focused mono and canonical-input checks supplement
the full gate without repeating its unchanged dual PCM matrix.

## Default checked RMT subsong discovery (2026-12-16)

<span style="color: #006A4E;">Implemented and verified</span>: the public
RMT adapter now tries the previously opt-in complete-sequence recovery at
ordinary open. Users can select the checked later entries of At Arion Line
Title, Perplexity and Pang Ingame 4 without knowing a recovery option. The
owned map is calculated once at open; tags and indexed selection use that
same map. This changes neither the RMT player nor its audio kernels.

| Selection policy | Behavior |
| --- | --- |
| Default, no explicit map/line | Use checked recovery if successful; otherwise retain the previous prefix/partial selectors and their eventual playback errors |
| `rmt.subsong.lines=auto` | Require successful recovery, including validation of the first sequence path; failure remains an open error |
| `rmt.subsong.lines=legacy` | Preserve previous discovery/numbering, including ambiguous partial counts and previously selectable silent entries |
| Comma-separated map | Retain caller-supplied ordering and metadata-song associations |
| `rmt.start_line=N` | Retain direct selection; bypass implicit discovery |

`auto` and `legacy` are case-insensitive. An explicit map/auto still cannot
be combined with `rmt.start_line`. Default recovery is attempted even for a
host with no option callback. Recovery of a metadata-bearing v2 module with SONGS greater than one
keeps the structural entry order only when the counts match. A different
count still needs an explicit map or start line. A later line of that
chain is covered by the walk and is not another entry. A final line
with no goto remains an entry. Loading the next line past the segment
fails and does not change sequencer state. An entry may itself be a
goto; playback follows the target and the stored line stays there.
A leading empty loop is omitted when later songs sound. On RMX1,
`atari8_rmt_default_line` stays at line 0 and ordinary open uses the
recovered line. A silent line that jumps into an already sounding loop
stays an entry. A note and a volume on different channels are not an
entry. The same channel across two patterns stays one. Two volume-only
loops at volume 0 are omitted and do not hide a later sounding song.
A track length of 256 rows keeps a volume-0 loop as an entry.
`atari8_rmt_song_time` reports TIME from the sequence and the envelope.
A speed tick stays one 312-line frame. Tags `rmt.subsong.N.time_ms` and
`rmt.subsong.N.time_loop` expose that report and do not replace the cycle
limit used at open.
Successful structural discovery is tagged `recovered`, not a claim that
all instrument/player variants or whole-song playback are proven. If the
first path is malformed, ordinary opening can still play its valid prefix
and reports the error when reached. It does not silently finish the song.
The low-level strict/limited/recovery discovery APIs are unchanged.

The default can legitimately change counts/indices when the old inference
stopped at an invalid independent candidate or admitted a proved-silent
loop. Persisted song indices needing that exact ordering can select
`legacy` or an explicit map. No extra heap allocation or public ABI change
was introduced: the adapter already owns space for a 256-entry map. The
additional work is bounded structural inference at open, not PCM replay.

Validation uses the actual public SDK rather than feeding native parser
results into the reference. `probe_atari8_rmt_default_corpus.py` obtains a
fresh SAP conversion from external ASAP and decodes its checked INIT wrapper
using the existing independent entry-map reader. It compares that map with
tags from ordinary SDK opening. Known differences are admitted only for
the exact previously audited module SHA256 and exact maps, never by filename
alone. All other errors or differences fail the audit.

| Evidence | Result |
| --- | --- |
| Public default map versus ASAP INIT | 1532 matching modules, 1937 matching entries |
| Firstie | SDK [0,38], ASAP [0]; extra active line 38 retained; reference-map mismatch remains explicit |
| Dimos Quest Ingame | SDK [0]; ASAP rejects conversion; native consistency evidence only |
| Whole local corpus | 1534 modules, 1940 SDK entries; no unexpected discovery or SDK playback errors |
| Short SDK PCM matrix | 128 frames per entry at 8 kHz, explicit 16 ms duration; default and explicit auto match explicit line PCM; chunking, reset, seek, failed seek, duration EOF |
| Longer selected SDK matrix | Seven modules, 14 entries, 4000 frames each at 8 kHz, explicit 500 ms duration; same checks, including all seven Perplexity entries and both Firstie entries |
| Adapter and host regressions | PASS with ASan/UBSan/LeakSanitizer; metadata, mono/stereo, v0/v1/v2, all 256 starts, allocation failures, manual tuning, loops and late errors |
| Negative controls | Disabling implicit recovery fails the default-map assertion; turning failed implicit recovery into an open error fails prefix compatibility |

These PCM comparisons use Sauti on both sides, with independently checked
selection where ASAP is comparable. They do not compare ASAP PCM, and the
explicit duration EOF is not proof of natural song termination. The two
exceptions remain outside reference-map agreement. The earlier full-TIME
register evidence is retained; no sequencer/CPU/POKEY/PCM implementation was
changed here, so it was not rerun solely for adapter-policy changes.

Reproduce the corpus audit after the normal RMT gate has built
`build/rmt-regression/recovery-host`:

```sh
ASAN_OPTIONS=detect_leaks=1 python3 tests/probe_atari8_rmt_default_corpus.py \
    /path/to/extracted-rmt build/rmt-regression/recovery-host \
    /path/to/asapconv build/rmt-default-corpus.json --jobs 4
```

The standalone probe also accepts `--list MODULE` for SDK tags, or
`[--prefix] MODULE LINE [LINE ...]` to check a caller-supplied map at 500 ms
(default) or 16 ms (prefix). External ASAP remains a separately obtained
test resource. Artifacts: `build/rmt-default-discovery-audit/` contains
`corpus-final.json`, `adapter-accepted.log`, `host-accepted.log`,
`selected-accepted.log`, `negative-{disabled,reject-prefix}.log` and
`inputs.json`. SAP and the other families' prior limitations remain open;
the five-family objective is not complete.

## SAP-D instruction-backed service diagnostic (2026-12-16)

<span style="color: #006A4E;">Implemented and verified at the call-ABI
level</span>. An explicit diagnostic model executes preserved PLAYER calls
through 6502 instructions instead of saving architectural registers in host
C variables. This isolates an existing difference from ASAP; it is **not a
replacement for the default scheduler or a fidelity-complete SAP-D mode**.
The ordinary SDK, automatic scheduler choice, stream seek/reset and existing
standard/frame-restart policies keep their current behavior. No public SDK
option was added for this model.

The private machine helper pushes the interrupted PC without clocking host
bookkeeping, then executes a PHP/PHA/TXA/PHA/TYA/PHA/JSR prologue and
PLA/TAY/PLA/TAX/PLA/RTI epilogue at a virtual D200..D20E instruction window.
The emulated CPU performs all register/flag saves, stack accesses and their
bus cycles. The interrupted I bit is inherited rather than forced on.
Unfinished services retain live CPU/stack state; subsequent FASTPLAY entries
can nest, with ordinary 8-bit stack wrap. No registers are silently restored
when a call has not returned. JAM and I/O faults remain errors.

Only sequential instruction and dummy fetches at the trampoline's current
PC see host bytes. POKEY data reads and all writes keep their normal device
semantics; no executable code is loaded over guest RAM or device registers.
Instruction traces expose the fetched virtual bytes. Per-machine enable and
target fields fit existing padding on x86-64: machine size remains 75960 B,
SAP state 79896 B, with no new heap allocation or global production state.
This is host-dispatched code, not a physical ANTIC NMI or vector-entry model.

Select the diagnostic with `atari8_sapb_open_model(..., true,
ATARI8_TIMING_SERVICE_STACK)` for D with PLAYER only. The existing diagnostic
renderer/tracer expose it explicitly:

```sh
build/sap-regression/sap-render INPUT.sap OUTPUT.wav 3 0 \
    --frame-restart --stack-service
build/sap-regression/sap-trace INPUT.sap 0 frame-restart 0 2 \
    --events --stack-service
```

The existing comparison tool also accepts `--frame-restart --stack-service`.
It remains separate from the experimental STIMER/slow-IRQ flags, which can
be combined at the renderer/tracer for diagnosis. The default grid starts
at zero; matching the call wrapper does not match ASAP's event/refresh grid.

### Independent original-ASAP call oracle

The reference is the separately obtained original
[ASAP service implementation](https://github.com/pfusik/asap/blob/466f96690aefeb09e51706b793f62a16f87644f0/asap.fu)
(`Call6502PreservingRegisters`), executed by its generated CPU. Its generated
`asap.c` SHA256 is
`08a7227cfd8d35ae2d508bde26b193049f54519838630071c389761d5863ab72`.
A disposable copy gains a passive instruction observer and test bridge;
the original CPU and service injector remain intact. No reference code is
committed or linked into Sauti.

The raw/no-refresh/no-IRQ oracle checks **65536 complete calls**: all 64
combinations of N/V/D/I/Z/C, every SP value, four bodies mutating registers,
flags and stack, and distributed initial cycle phases. Entry and returned
PC/A/X/Y/SP/P, all 256 stack bytes and total CPU cycles agree exactly. The
observer compares the state before PLAYER's first instruction as well as
the state after the real RTI, rather than just the final restored registers.
This proves the stated ABI/instruction profile, not full scheduler timing,
IRQ/DMA arbitration or analog PCM. The SAP specification itself does not
prescribe PLAYER's entry I; this experiment follows original ASAP's wrapper.

```sh
SAP_ASAP_SOURCE_DIR=/path/to/asap \
    sh tests/run_atari8_sap_service_reference.sh
```

The optional reference is also part of `make test-atari8-sap` when that
variable is set, alongside the prior COVOX write-slot oracle.
Native integration covers 24 PAL/NTSC, mono/stereo, rate/I combinations,
79360 PCM frames with declared TIME EOF and fresh replay, virtual trace
bytes, acknowledging IRQ delivery, pending source preservation, ordinary
POKEY data reads/writes, unfinished stacks, mode guards and JAM. This is
fresh replay, not an added public seek API for the diagnostic profile.
Negative controls forcing I or exposing host code to all device reads fail.

### Real-file pilot rejects default promotion

Nine selected D subsongs (eight existing compatibility cases plus Das Omen
Intro) were compared with external ASAP over three seconds at 48 kHz.
All produced exact requested WAV lengths and no runtime faults, but that
is not playback agreement. The wrapper profile leaves Das Omen silent in
seconds 1 and 2, while ASAP and the existing standard/legacy frame-restart
policies remain active. Examples of three-bin RMS correlations:

| Subsong | Legacy frame-restart | Stack-service experiment |
| --- | ---: | ---: |
| Das Omen Intro | 0.999974 | 0.680583; two silent bins |
| Microx, song 3 | 0.998049 | -0.811342 |
| Vaxeen Photographic | -0.024257 | -0.551854 |
| Vaxeen Star Pawns | 0.600669 | 0.937717 |

Only three RMS bins are involved; these are diagnostic observations, not
waveform-equivalence or quality scores. Some cases improve and others
regress. No gain, polarity or lag fitting was used to conceal differences.
Adding the existing experimental STIMER/slow-IRQ models did not remove the
Das Omen silence in this bounded pilot.

A passive three-second call-injection trace of Das Omen recorded 150 calls
in each renderer. ASAP inherited I=1 at 148 calls and I=0 at two; the native
stack experiment inherited I=1 at six and I=0 at 144. The native trace was
stuck at D200 at 141 injections. These are **interrupted states before the
wrapper**, not direct proof of which upstream timing event is incorrect.
ASAP's first injection is at cycle 9 versus native zero. A disposable
nine-cycle grid variant still gave 140 D200 injections and only seven
I=1 calls. Merely shifting the grid does not resolve the divergence.

The next required investigation is complete timer IRQ/CPU/event phase and
handler progress, while retaining independent hardware tests; copying the
ASAP wrapper alone is insufficient. Default promotion and public profile
exposure are explicitly rejected at this checkpoint. The full five-family
objective, including SAP fidelity and natural end/loop criteria, remains open.

Artifacts under `build/sap-service-audit/`: `five-family-accepted.log`,
`rmt-mpt-accepted.log`, `stack-pilot.log`, `legacy-pilot.log`,
`standard-omen.log`, `stack-{slow,timing}-omen.log`,
`{asap,native}-omen-entry.tsv`, `omen-entry-summary.json`,
`native-phase9-omen-entry.tsv`, `negative-{mask,device}.log` and `inputs.json`.
The temporary trace observers and phase variant are build artifacts only;
no external source or music is bundled.

Acceptance: all five family gates pass with ASan/UBSan/LeakSanitizer. SAP,
LZSS and VGM finished the first parallel run; RMT/MPT were interrupted and
their complete rerun exited 0 (`rmt-mpt-accepted.exit`). The raw original-ASAP
oracle and native stack-service matrix pass in the SAP gate. This acceptance
covers implementation/regression checks; it does not override the rejected
real-file fidelity pilot or make the diagnostic a public playback policy.

## SAP-D accepted IRQ before service injection (2026-12-16)

<span style="color: #006A4E;">Fixed and verified</span>: the explicit
stack-service model now completes an already accepted CPU IRQ entry before
capturing the context for the next host PLAYER call. This resolves the
Das Omen starvation described at the preceding checkpoint. The default
standard/frame-restart policies and public SDK selection are unchanged.

The native CPU correctly exposes RTI and a subsequently accepted IRQ as two
steps. The host scheduler previously injected its wrapper between those
steps: IRQ then saved D200 as its return address, and an unacknowledged
RTI/IRQ loop could prevent the wrapper's first PHP from ever executing.
Original [ASAP RTI handling](https://github.com/pfusik/asap/blob/466f96690aefeb09e51706b793f62a16f87644f0/cpu6502.fu)
performs `CheckIrq` before returning from that interpreter step, so the
following service can inherit the handler's I=1 context instead.

The correction retires exactly one committed `irq_accepted` entry through
the existing machine/CPU bus, then snapshots the resulting PC/SP. It does
not force I, clear IRQEN/IRQST, drain an unbounded IRQ loop, alter NMOS polling,
copy ASAP's grouped refresh or shift the FASTPLAY grid. The real IRQ cycles
advance POKEY and PCM. This is a general event-ordering rule, with no module
name/address special case. A sampled pulse must be honored even after its
source falls; a request sampled before SEI must be honored even with I now
set. Current source level and current I cannot replace the accepted latch.

### Independent boundary and native regressions

The existing passive original-ASAP bridge now also executes RTI with a
held IRQ, allowing original `CheckIrq` to enter the handler before its
unchanged preserved-call wrapper. Native tests take the actual two CPU
steps through the SAP interval admission path. In 32768 additional cases
(32 restored-I=0 flag combinations, every SP, four mutating bodies), entry
and return PC/A/X/Y/SP/P, all stack bytes and raw CPU cycles match exactly.
The prior 65536 no-IRQ call cases still pass. This remains a controlled
no-refresh/no-DMA oracle, not full event-renderer or analog equivalence.

A further 4096 native RTI/SEI, held/pulse, all-SP cases verify acceptance
with the current I both clear and set, source state still intact at PLAYER
entry, acknowledgement by guest code, original registers/stack after return,
and no abandoned call. These cases include normal PAL/NTSC bus refresh;
they do not claim ASAP's simplified polling semantics for SEI or pulses.
The previous 24 PCM/replay/TIME-EOF configurations (79360 frames), standard
CPU IRQ/NMI tests, SAP B/C/D/S/R, concurrency and public SDK regressions pass.

Removing the new ordering is rejected by both the native matrix and the
original-ASAP boundary observer. Substituting source-level/I checks for the
accepted latch is also rejected. The complete SAP gate, including both
external CPU oracles, passes ASan/UBSan/LeakSanitizer (exit 0). CPU, machine,
POKEY and PCM implementations are byte-identical to the preceding commit;
only the explicit SAP scheduler admission changes. Other family gates were
not repeated for this local change; their preceding full acceptance remains
recorded above. No allocation, public ABI or assembler conversion was added.

### Real-file evidence after the fix

All nine selected D subsongs now complete 15-second comparisons, each with
720000 frames at 48 kHz. Their counts of wholly silent RMS bins agree with
ASAP, including the silent final bin of Microx song 3. This is not a claim
that every short silence or individual PCM sample matches. Examples:

| Subsong / range | One-second RMS correlation | Silent bins native/ASAP |
| --- | ---: | ---: |
| Das Omen, 15 s | 0.993232 | 0/0 |
| Microx song 3, 15 s | 0.986180 | 1/1 |
| Microx song 4, 15 s | 0.999319 | 0/0 |
| Vaxeen Star Pawns, 15 s | 0.790891 | 0/0 |
| Das Omen, full header TIME 251600 ms | 0.974640 | 0/0 |

Full Das Omen produces exactly 12076800 frames, 12545 PLAYER calls, zero
skipped deadlines and zero abandoned calls. All 252 RMS bins are nonzero
in both renderers. The native level is -0.53 dB relative to ASAP without
normalization or fitted gain. The last ten bins correlate only 0.543437,
so waveform accuracy and tail agreement remain open. Explicit requested
TIME is not proof of natural termination or native-loop correctness, and
no public seek support was added for this diagnostic profile.

The three-second injection trace after the fix inherits I=1 at 148 of 150
calls, as in ASAP, and no longer accumulates D200 frames. The original
Sauti CPU's already-accepted IRQ boundary, rather than a guessed clock or
forced flag, explains the earlier failure. Remaining instruction/refresh
phase and PCM differences still rule out default promotion at this stage.

Reproduce the expanded oracle through the same command as above, or set
`SAP_ASAP_SOURCE_DIR` and `SAP_ASAPCONV` when running
`sh tests/run_atari8_sap_tests.sh`. Use the existing comparison tool with
`--frame-restart --stack-service --declared-duration` and an explicit CSV
for bounded or full-header-TIME playback. Artifacts under
`build/sap-irq-boundary-audit/`: `sap-accepted.log/.exit`, `reference/`,
`selected-15s.log`, `omen-full.log`, `pcm-report.json`,
`native-omen-entry.tsv`, `negative-{order,level,reference}.log`, and
`inputs.json`. The five-family goal is still active.


## External LZSS compressed-stream PCM oracle (2026-12-16)

<span style="color: #006A4E;">Added an optional end-to-end compressed
input/PCM/seek oracle using a separately built dmsc/lzss-sap encoder.</span>
No production source, default selection, format family or public ABI changed.
The existing external register oracle can now also invoke the owning stream
probe with `--stream-test`. `LZSS_SAP_ENCODER=/path/to/lzss sh tests/run_atari8_lzss_tests.sh`
enables both checks; without that variable, the self-contained gate retains
its previous behavior. No encoder source/binary or music is bundled.

The external compressor generates LZSS8/12/16, current/legacy, normal/exact
(-e) streams from canonical synthetic SAP-R register data. In addition to
checking every decompressed register and EOF, selected 9/257/800-row cases
are decoded through the streaming codec descriptor with one-byte input
reads. Constant, periodic, random and mixed patterns exercise copy/literal
transitions and history-ring wrapping. Each case renders PAL and NTSC at
8 kHz, FASTPLAY 1; exact frame counts are supplied for both encoder modes.
The reference PCM comes from the original uncompressed SAP-R rows through
Sauti's existing SAP-R renderer. The independent evidence concerns the
compressed representation: this is **not** an independent POKEY analog or
ASAP waveform oracle. Earlier hardware/PCM fidelity limitations remain.

The probe compares all PCM and tests reset, middle/last-frame/exact-end seek,
failed beyond-end seek, the final partial read and EOF. It verifies one
fixed owning allocation and no mapping/full compressed-input copy. A final
nonempty read returns OK according to the existing streaming contract; EOF
appears on the next empty read. The new test initially expected EOF with the
partial prefix and was corrected to this established contract; no playback
change was necessary. Existing WOULD_BLOCK/I/O rollback and unknown-length
cases remain in the ordinary self-contained gate.

Acceptance: the complete LZSS gate passes ASan/UBSan/LeakSanitizer,
including **300 external register/EOF comparisons and 288 compressed-stream
PCM/seek configurations**. The latter cover six wire profiles, both encoder
termination modes, three lengths, four data patterns and two clocks. Removing
the correct renderer clock is rejected at the PCM-length guard by the new
oracle (negative control with ASan/UBSan and leak checking disabled).
No other family gates were repeated for this test-only change; production
sources are unchanged from their previous acceptance.

External reference: dmsc/lzss-sap revision
`64d3542163a52899c1f4d3a23185f3f5395b7e92`, `src/lzss.c` SHA256
`4a5cb226a4510f690f737691276d4686a969b37c5a394d2506ed6499aaf7c6c1`.
Artifacts: `build/lzss-external-pcm-audit/accepted.log`,
`negative-clock.log`, `inputs.json`, `tools.json`. External tools and generated
data remain outside versioned library resources. No full-real-song,
subsong-discovery or new container-framing claim is made by this matrix.


## VGM zero-byte NOP command (2026-12-16)

<span style="color: #006A4E;">Added the defined one-byte 0x00 NOP to
the existing POKEY command subset.</span>
The [VGM 1.71 wire specification](https://github.com/vgmrips/vgmplay-legacy/blob/master/VGMPlay/vgmspec171.txt)
defines 0x00 as a no-operation which players should skip. The shared
command reader now consumes that byte without a register write or elapsed
time. This works for the already accepted declared versions 1.61/1.70/1.71;
it does not enable VGM 1.72, new chips, data blocks or undefined opcodes.
NOP operands do not exist; zero bytes inside another command's operands
remain part of that command. An undefined 0x01 still fails atomically.

NOPs count towards the existing two-million-command budget. Native tests
check the exact accepted boundary and refusal of one extra command, zero
waits and a native-loop pointer landing on NOP. The PCM/control matrix
compares padded and unpadded data through mono/dual rendering, two clocks,
four rates, finite/infinite loop policies, reset and sample-exact seek.
It contains 144 NOP configurations plus the retained 144 reserved-command
configurations, with 153240 identical PCM/core/timeline frames in total.

New `test_atari8_vgm_nop_vgz.py` independently builds both padded and plain
images, adjusts loop/GD3 pointers and compresses the padded one through
Python gzip. The existing public host oracle compares both owned decoders,
all PCM, tags, finite/infinite loops, reset, seek and EOF. Three declared
versions and mono/dual variants use stored/compressed and concatenated gzip
members (the first member ends after a NOP prefix). This adds 24 VGZ/plain
pairs to the ordinary VGM gate. The compressed side contains NOPs; the plain
reference does not, so agreement is not merely decompression of identical
command bytes. Existing malformed-VGZ and allocation tests remain active.

Acceptance: the complete VGM/VGZ gate passes ASan/UBSan/LeakSanitizer,
including the retained extra-header PCM and malformed-gzip coverage. The
288 combined neutrality configurations contain 144 NOP cases; the new
24 public VGZ/plain pairs pass alongside the earlier 145 gzip vectors.
Eight additional public comparisons with extra-header independent clocks
1773447/1512000 Hz also pass for 1.70/1.71, finite/infinite loops, reset,
seek and GD3. The old parser is rejected by the NOP validation test
(negative control with ASan/UBSan, leak checking disabled).
No other family gates were repeated for this local parser addition.

No POKEY/PCM kernel, public ABI, allocator count or production state size
changed. The new operation is parser control flow; no useful arithmetic
kernel was added or mechanically converted to assembler. These tests prove
command neutrality through Sauti, not independent analog waveform accuracy.
The external PCM oracle and the wider five-family objective remain open.

Reproduce: `sh tests/run_atari8_vgm_tests.sh`. Artifacts under
`build/vgm-nop-audit/`: `accepted.log/.exit`, `negative-before.log`,
`separate-lanes-accepted.log`, `inputs.json`, `tools.json`. External/reference
resources and generated images are not bundled in the library.

## Explicit public SAP-D service-stack profile (2026-12-17)

The experimental SAP SDK adapter accepts `sap.scheduler=service-stack`
(case insensitive), only for D with PLAYER. `sap.scheduler.selected`
reports the same value after seek/reset and whole-song repeat. This routes
through the existing instruction-backed stack-service engine and owned
buffered states; it adds no CPU/POKEY timing model or default selection.
The default, frame-restart and auto profiles retain their previous rules;
auto does not select service-stack. Public ABI layouts/version are unchanged.

See `docs/MAKTABASAUTI_API.md` for the option contract and
`docs/RMT_COMPLETENESS_PLAN.md` for acceptance evidence and remaining limits.
Native instruction timing/refresh, IRQ phases and POKEY rendering are not
claimed bitwise equal to ASAP. TIME remains a declared output boundary,
including TIME LOOP; `loop=on` restarts the complete selected stream.

## VGM partial header fields (2026-12-17)

<span style="color: #006A4E;">Completed: VGM header fields retain their
present low bytes and zero only bytes overlapped by command data or the
extra header. Native parsing and public probing accept mono POKEY data
starting at $B3; dual POKEY still needs its fourth clock byte.</span>

The supported versions remain 1.61/1.70/1.71. Partially present nonzero
other-chip clocks and extra-header pointers no longer disappear during
validation. No public ABI, hardware timing or PCM kernel changed.

Acceptance: 441 boundary cases, 144 native configurations / 76,620 exact
PCM frames, and 165 compact/full public comparisons (raw, gzip levels 0/6/9
and concatenated members, mono/dual, loops, GD3, owned input,
reset/seek/EOF and allocation failures). Both complete VGM/VGZ gates pass
ASan/UBSan/LeakSanitizer, with NASM and PORTABLE=1. The old parser and the
old public probe each fail their negative control.

The wire rule follows vgmspec171.txt and libvgm ParseHeader; no reference
code was imported. PCM comparison uses Sauti on two independently built
wire representations and does not establish external waveform fidelity.
See docs/RMT_COMPLETENESS_PLAN.md for sources, reproduction and artifacts
under build/vgm-compact-header-audit/.

## MPT corpus entry audit (2026-12-17)

`tests/probe_atari8_mpt_all_subsongs.py` verifies the two pinned ASAP MPT
INIT wrappers and runs the original-player comparison at every attested
entry. It fails on unknown maps, failed playback or incomplete evidence;
this is an external audit, not native automatic subsong discovery.

The PAL/8 kHz -O2 corpus contains 457 exported MPT images and 551 checked
entry positions: 550 comparisons pass with 11,295,350 identical PCM frames
through 128 PLAY calls each. The overall gate returns 1 for Overmind_8:
its used instrument 31 points outside the loaded module. Treating it as
absent also changes control timing, so strict refusal remains in place.
Twelve real entries and the 144-case synthetic MPT/MPD matrix additionally
pass ASan/UBSan/LeakSanitizer. These are bounded windows on Sauti's CPU and
renderer, not external waveform or full-song completion evidence.

The comparison probe now excludes Core's trailing struct padding while
checking both declared members. Production decoder code is unchanged.
See docs/MPT_COMPLETENESS_PLAN.md for scope, reproduction, hashes and the
remaining memory-model requirement. Artifacts: build/mpt-corpus-audit/.

## Explicit MPT instrument memory and owned SDK resources (2026-12-17)

<span style="color: #006A4E;">Completed: MPT/MPD can use an explicit
immutable guest-memory window for instruments outside the module. The
public maktabasauti_mpt_codec_init constructor owns copies after open.</span>

The original physical pointer and its timing remain intact, including
instruments containing zero bytes. Default parsing/descriptors remain
strict. Windows exclude module/driver/bass overlap, zero page/stack and
I/O; each external instrument needs 48 readable bytes. Pattern/track
pointers retain their previous rules. No implicit RAM or bundled data.
See include/maktabasauti/maktabasauti_mpt.h for the resource lifetime and
docs/MAKTABASAUTI_API.md for the public contract. Existing public ABI
layouts/version are unchanged. MD1/MD2 keep their resource contracts.

Both full MPT family gates pass ASan/UBSan/LeakSanitizer, NASM and portable.
The external-instrument matrix covers 288 native configurations, including
144 public refreshed SDK comparisons, 144 natural STOPs and 1,089,441
exact PCM frames per gate. Original CPU memory is loaded independently
from CLI bytes. Two negative controls detect substituted zero data in
the private view and in the SDK-owned copy. C99/C++17 header checks pass.

Overmind_8 separately passes 5,500 PLAYs / 55,000 ordered writes / 882,458
PCM frames on the native and public SDK paths with ASan/UBSan/LSan,
PAL/8 kHz, explicitly supplied 48 zero bytes at $DBAA, late seek/reset and
sticky LIMIT recovery. This is a bounded 110.30725-second window, not a
natural EOF or external-renderer fidelity claim. Applications must still
supply the memory; default opening of this file remains strict.

Artifacts: build/mpt-instrument-memory-audit/. Full evidence and remaining
subsong/duration/default-profile/hardware-fidelity gaps are documented in
docs/MPT_COMPLETENESS_PLAN.md. Earlier strict corpus reports are retained.


## Custom LZSS POKEY token layouts (2026-12-17)

<span style="color: #006A4E;">Completed: explicit streaming custom layouts,
NASM/portable match kernel and full ASan/UBSan/LeakSanitizer acceptance.</span>

The default registry adds `lzss-pokey-custom-experimental`, selected explicitly.
Required options: `lzss.offset_bits=0..12`, `lzss.length_bits=2..16`,
`lzss.min_match=1..16`, `lzss.clock=pal|ntsc`. The bit sum is at most 16;
wire width rounds up to 8/12/16. Offset >8 in the 12-bit branch is rejected
because the original producer would use a negative shift. All 114 reversible
layouts support current/legacy and normal/exact tails; optional `lzss.profile`
must be `custom`. Existing presets, state sizes and codec behavior are intact.

History is 1–4096 bytes/register; match lengths reach 65551. A new NASM kernel
unpacks tokens and computes lengths, with a portable counterpart. No existing
C kernel was mechanically translated. The adapter uses a 21-byte pull window
and one allocation: 2240-byte control state on the tested x86-64 plus 9*window
for nonseekable input or 18*window for seekable input (max 39104/75968 bytes).
No full compressed/expanded image is allocated. General SDK reader buffers
are additional. Two history banks make seek transactional; a frame commits at
most nine history cells only after all checks. Reader restore failure becomes
sticky I/O. Existing SDK seek errors, including WOULD_BLOCK, require successful
seek/reset to clear; read WOULD_BLOCK remains resumable.

Both NASM and PORTABLE=1 full LZSS gates pass with the original dmsc/lzss-sap
encoder pinned at `64d3542163a52899c1f4d3a23185f3f5395b7e92`:

- 119,537,664 exhaustive word/layout/minimum kernel comparisons per gate.
- 7328 external exact register/EOF comparisons, including real compressed
  matches for every layout/minimum and eight longer history/tail patterns.
- 976 PAL/NTSC 8 kHz FASTPLAY 1 PCM/seek/rollback/stall/loop configurations,
  50,656 PCM frames against uncompressed SAP-R rows per gate.
- Existing 300 preset register/EOF and 288 preset PCM comparisons, plus
  allocation limits/failures, malformed input, atomic errors and reset/seek.
- Full default-registry SDK target passes; mutations truncating match length
  or reusing the active history bank fail assertions. Empty helper evidence
  is rejected even with exit code zero.

Run `LZSS_SAP_ENCODER=/path/to/lzss sh tests/run_atari8_lzss_tests.sh` and
`PORTABLE=1` with distinct `ATARI8_LZSS_OUT`/`ATARI8_LZSS_CUSTOM_OUT`;
`make test-maktabasauti-lzss-custom` exercises the default registry.
See `docs/MAKTABASAUTI_API.md` for options and
`docs/RMT_COMPLETENESS_PLAN.md` for evidence/limits; artifacts are under
`build/lzss-custom-audit/`.

Input remains mono and explicit: 8 MiB input, at most one million register
frames, default 30000, exact `lzss.frames` required for ambiguous `-e` tails;
without exact frames length stays unknown. No checksum or autodetection is
invented. This verifies compressed representation using an independent encoder
and Sauti SAP-R PCM equivalence, not independent analog/hardware fidelity or a
real historical-song corpus. Shared POKEY/PCM and the other four family engines
are unchanged; the full RMT duration audit remains active.

## MPT-family control-cycle analysis (2026-12-17)

Private `atari8_mpt_analyze_control` analyzes fresh MPT/MPD/MD1/MD2
music-control state with a bounded constant-memory Brent walk. It reports
intro/period in PLAY calls or an explicit STOP / selected track0 boundary.
It compares complete semantic channel/timer state, not just order positions.
An insufficient budget or malformed/unsupported continuation leaves output
unchanged. No allocation, sampler, POKEY or PCM is involved; existing order
and pattern kernels remain NASM on supported builds, portable elsewhere.

This is not an audio-period detector and is not wired to public stream
length or EOF. Repeating control states do not imply repeating instrument,
sampler, polynomial or PCM state. The original playback paths are unchanged.
The new history-based test is part of `make test-atari8-mpt`; the optional
`tests/probe_atari8_mpt_control_cycle.c` checks local modules and replays all
events/states across periods. See `docs/MPT_COMPLETENESS_PLAN.md` for the
551-entry corpus, five explicit refusals beyond prior TIME windows, real MD
examples and original-driver evidence. No external music/driver is bundled.

## Exact finite MPT/MPD lengths (2026-12-18)

The next layer uses control analysis only to identify a finite STOP or the
explicit track0 boundary. It then runs the full native PLAY timing planner
without waveform/PCM rendering. This retains instrument state, exact RANDOM
reads, relocated code/table timings, refresh and skipped FASTPLAY deadlines.
Only INIT is rendered to seed the same fractional sample origin as playback.
`atari8_mpt_player_length` returns an exact frame count or an unchanged output
on failure; a control cycle is unsupported as a finite audio length.

The shared planner's RANDOM preview now uses a small shift-chain state and
the new NASM `sauti_mpt_random_jump` affine exponentiation kernel. It keeps
both selector delays and deterministic reset's first clock. Stack-local
matrices provide logarithmic jumps with no heap allocation or global cache;
portable C and scalar/full-POKEY tests remain available. No existing C DSP
kernel was mechanically translated. The live waveform/IRQ/PCM path is intact.

Public MPT/MPD opening publishes a finite `total_frames` when this analysis
completes within `mpt.call_limit`. Loops, unresolved limits and bad later data
retain unknown length and the existing playable prefix/error behavior.
Playback is not clipped by a guessed cycle. No public ABI change, new family,
audio-loop implementation or automatic MD1/MD2 duration is introduced.

## SAP-B/C disconnected-clock SKCTL compatibility (2026-12-18)

The host-scheduled SAP B/C machine now accepts SKCTL `$23` through the
same existing audio-only policy as D/S. Previously INIT or PLAYER faulted
on this write even though ASAP accepted it. This preserves the raw setting,
request counters and mirror/second-chip addressing. Plain machine restrictions
and B/C rejection of unmodeled IRQEN bits remain unchanged; unsupported serial
modes still fault. No SIO transfer or serial-complete IRQ model is added.

Own B/C programs compare `$03` and `$23` PCM, lengths, seek/reset and EOF
in 72 PAL/NTSC/mono/stereo/rate/location pairs. Public adapter tests add
48 pairs with default/explicit subsongs and owned input. The optional
`SAP_ASAPCONV` branch of `tests/run_atari8_sap_tests.sh` generates fresh
fixtures and runs `probe_atari8_sap_skctl_reference.py` against external ASAP.
Its 24 pairs establish equivalence within ASAP, not waveform equality between
Sauti and ASAP. Full SAP sanitizer/CPU-reference regression and controlled
RMT-driver comparisons are documented in `docs/RMT_COMPLETENESS_PLAN.md`.


## Independent VGM POKEY renderer acceptance (2026-12-18)

<span style="color: #006A4E;">Completed: 24 authored VGM/VGZ pairs with
independent libvgm duration checks and public SDK replay acceptance.</span>

NASM/portable ASan/UBSan/LeakSanitizer runs agree on 230344 first-pass
frames each, with owned input, chunked reads, seek/reset and EOF. The full
NASM VGM gate also passes. Set `VGM_LIBVGM_RENDERER` to an external,
separately built `vgm2wav` to enable this optional acceptance in the VGM
gate. PCM correlations are diagnostic and do not pass fidelity; separate
pure-tone probes show matching pitch with almost opposite polarity.
No common POKEY implementation or ABI changed. Real archive coverage is
still missing. See [the audit](../../../../docs/ATARI8_VGM_PCM_AUDIT.md).


## Real VGM POKEY corpus (2026-12-18)

<span style="color: #006A4E;">Completed: 30 real tracks from five pinned
VGMRips packs, 42 full SDK/time/loop configurations at 8 kHz.</span>

The 2024-05-18 public archive supplies mono and dual POKEY. SDK VGM/VGZ
PCM matches exactly through full playback, seek/reset and EOF; independent
libvgm confirms durations. NASM/portable decode every real VGZ byte-for-byte
with sanitizers, plus two real sanitized SDK cases. Full optimized SDK
runs cover 23432760 first-pass frames across both containers. Independent
PCM correlations remain diagnostic; no analog fidelity acceptance or
all-rate/all-archive completion is claimed. No VGM product code changed.
See [the corpus audit](../../../../docs/ATARI8_VGM_REAL_CORPUS.md) and
`tests/vgm_pokey_corpus_sources.json` for pinned external input hashes.


## SAP-D service selection in auto (2026-12-19)

<span style="color: #006A4E;">Completed: auto chooses instruction-backed
service-stack for D+PLAYER after complete bounded TIME preflight.</span>

The default standard policy and explicit policies stay unchanged. Model flags
survive the caller-owned selection cache and SDK tags report the actual model.
Full SAP and final focused ASan/UBSan/LeakSanitizer suites pass, including
52 explicit/auto configurations. All 707 entries in 657 real D+PLAYER files
pass complete execution-only preflight and matching owned PCM prefixes.
This counts 791122728 frames, not a complete PCM render. Full SDK PCM and
seek/reset/declared EOF also pass for Photographic and Microx 3/4. See
[the audit](../../../../docs/ATARI8_SAP_AUTO_SERVICE.md) for rate/ceiling
limits, resumed evidence, source identities and remaining fidelity gaps.

## SAP default follows the format (2026-12-19)

<span style="color: #006A4E;">Completed: absent sap.scheduler now means
format: D+PLAYER selects service-stack without full-song preflight.</span>

This supersedes the earlier default-standard policy above. Explicit standard,
frame-restart, service-stack and auto keep their meaning; private native bool
APIs and the CPU/POKEY/PCM backend are unchanged. Other types retain standard
or register playback. Unknown TIME is playable; TIME 0 is immediate EOF.
Runtime errors are not hidden by fallback. No public ABI layout changes.

Full SAP and the final focused suite pass ASan/UBSan/LeakSanitizer, including
136 configurations / 2622848 first-pass native-reference frames across four
selections, PAL/NTSC, mono/stereo and 8/44.1/48/192 kHz. All 707 real D+PLAYER
entries pass SDK default/format selection, prefix PCM and reset with a zero
preflight ceiling. Full SDK PCM/seek/reset/declared EOF pass Photographic
default and Microx 3 format / 4 default, plus old explicit probe compatibility.
This is adapter acceptance, not independent full-corpus waveform fidelity.
See [the default-selection audit](../../../../docs/ATARI8_SAP_FORMAT_DEFAULT.md).

## MD1/MD2 native corpus and inherited overflow (2026-12-19)

<span style="color: #006A4E;">Completed: legacy sampler streams preserve V
from module INIT 0; 217 recovered native entries pass the declared window
and finite-track policies, with two extraction exceptions kept visible.</span>

ASAP identifies 185 MD sources in 6337 SAP files and recovers 183 module/bank
pairs: 153 MD1 (D8/D15), 30 MD2 (D8). Native metadata exposes 34 additional
entries. All 177 MD1 / 40 MD2 entries pass owning SDK and original-driver CPU
comparisons: MD1 PAL, MD2 PAL/NTSC, 48 kHz, at most 128 PLAYs, explicit track0.
The 257 configurations compare 30779624 public first-pass PCM frames.
Two short MD1 entries finish at 96 PLAYs, checked against original driver RAM;
other MD1 entries hit the explicit budget, not EOF. Full Spirit seek/reset/EOF
and the old synthetic MD1 oracle also pass. NASM/portable MD1, MD2 and startup
gates pass ASan/UBSan/LeakSanitizer, with separate real sanitized cases.

Somemuz/Vanity exposed inherited P=$67 versus an incorrectly cleared V.
The final INIT 0 ADC sets V according to module address; later sampler INIT
must retain it. The shared rule has an original CPU oracle across all low
address bytes and a rejected V=0 mutant. No public ABI or common POKEY change.
This does not prove an audible timbre change or independent analog PCM.
Artic_2/Jogurt conversion failures, the cancelled full-MD2 audit and earlier
strict-bound failures remain in the evidence. See [the corpus report](../../../../docs/ATARI8_MPT_SAMPLE_CORPUS.md).

## Timer IRQ pad acknowledgement (2026-12-19)

<span style="color: #006A4E;">Completed: IRQEN clears IRQST immediately
while retaining an asserted physical IRQ pad until the next master clock.</span>

The shared POKEY core now distinguishes status from its CPU-facing line.
Reads, zero clocks and repeated same-clock writes do not shorten the hold;
other pending sources, re-enable, copied state and reset retain their rules.
No timer-event delay, supported mask, public ABI or analog mixer change.
A reference-driven 1280-case matrix, 160 standalone cases and 12 actual CPU
bus cases cover the boundary; a compiled old-core control is rejected.
C012294 was recovered byte-for-byte from a pinned AAE commit, matching prior
oracle hashes; only provenance metadata is tracked. Family gates include
NASM/portable MPT and sanitizers. Full Photographic SDK push/seek/reset/EOF
also passes, without a new independent waveform or natural-end claim.
See [the IRQ audit](../../../../docs/ATARI8_POKEY_IRQ_PAD.md). Earlier RMT/ASAP
phase and analog fidelity differences remain open.


## Simultaneous pair split and slow-clock selection (2026-12-19)

<span style="color: #006A4E;">Completed: retain nonterminal countdowns
when AUDCTL unlinks a fast pair and selects slow clocks in one write.</span>
An in-flight old-routing slow pulse must not decrement either new timer.
No SDK startup, public ABI or analog mixer change. Register-only diagnostic
initialization replaces manual phase injection for this new external audit.
Across 3874 real RMT windows (1937 entries, both write schedules, up to 5 s),
C012294 agreement rises from 3702 to 3850: 148 repaired, no newly failing
cases, 24 still failing. Combined Dimos remains unavailable separately.
A complete synthetic sweep repairs 1954 cases but still fails strict;
231 selected reference-only goldens protect the fix in PAL/NTSC. All family
sanitizer gates pass, MPT separately NASM/portable. Four-module ASAP PCM A/B
does not show general audible-fidelity improvement; this is a digital
counter correction. See [the audit](../../../../docs/ATARI8_RMT_REGISTER_INIT.md).


## Captured pair reload on split (2026-12-19)

<span style="color: #006A4E;">Completed: preserve both previously sampled
AUDF bytes and a high output due on the next clock when unlinking a fast
pair onto slow clocks.</span>
The shared core uses existing countdown and deferred-output state. No ABI,
SDK startup or mixer change. An independent 229824-case sweep repairs 3977
cases with no new failing cases/categories, while broad strict still fails.
Real RMT coverage rises to 3853/3874 windows: three repaired, no regressions.
All five family sanitizer gates pass, MPT separately NASM/portable. Three
real SDK modules pass 20-second windows with chunking, checkpoint seeks,
reset and explicit-duration EOF. No general analog fidelity claim; see
[the captured reload audit](../../../../docs/ATARI8_POKEY_SPLIT_RELOAD.md).


## Pending high borrow on pair split (2026-12-19)

<span style="color: #006A4E;">Completed: preserve the wrapped low count
and the high AUDF capture/output deadline when a fast pair splits onto
slow timers with two or three clocks of its high borrow remaining.</span>
Existing state fields handle the event; no ABI, startup or mixer change.
The independent sweep repairs 8068 cases with no new failing cases or
signal categories, while strict still fails. The complete real RMT audit
now has 3865/3874 matching windows: 12 repaired, nine still failing.
All five family sanitizer gates pass, MPT separately NASM/portable.
Seven Perplexity entries pass SDK PCM/chunk/reset/seek/explicit-time EOF;
576 copied-state replays also pass sanitizers. No independent analog PCM
claim. The separate filter prototype is excluded from production.
See [the pending high audit](../../../../docs/ATARI8_POKEY_PENDING_HIGH.md).


## Fast-linked low-channel high-pass timing (2026-12-19)

<span style="color: #006A4E;">Completed: channel 3 samples high-pass 1
before its fast-linked raw output, retaining a committed pre-STIMER event.</span>
No new fields, allocations, ABI, SDK startup or mixer change. An independent
145920-case repeated-STIMER matrix has zero differences. Reference-only
fingerprints cover 291840 PAL/NTSC cases and 19407360 clocks; the old core
fails. The broad split sweep repairs 58451 cases without new failures but
still has 1541 differences. Full RMT coverage is now 3867/3874 matching
windows, fixing both Giana schedules without new failed cases/categories.
All five family sanitizer gates pass, MPT separately NASM/portable. Full
Giana TIME97.551s passes SDK routes/chunks/reset/seek/explicit-time EOF.
No analog fidelity claim. See [the filter audit](../../../../docs/ATARI8_POKEY_FAST_FILTER.md).


## Terminal low borrow at the next slow edge (2026-12-19)

<span style="color: #006A4E;">Completed: preserve a terminal low borrow,
wrapped low count and high byte when a fast pair splits at the next slow
edge without changing the divider.</span>
No ABI, allocation, startup or mixer change. A register-driven reachable
state scan covers 13056 transitions: 11387 repaired, no new failures.
Selection observes the native predicate without injecting state; reference
outputs remain independent. Simultaneous divider changes retain the old
results, including their known failures. PAL/NTSC goldens and all five
family sanitizer gates pass, MPT separately NASM/portable. Real RMT now
matches 3870/3874 windows: three repaired, no new failed cases/categories.
Full declaredTIME SDK checks of Cantaloopatari and Code Name Chips Challenge
pass shared PCM/chunks/reset/seek/EOF. Five-second ASAP A/B leaves their
renderer-default PCM unchanged; no analog fidelity claim. See
[the terminal borrow audit](../../../../docs/ATARI8_POKEY_WRAP_EDGE.md).


## Independent clock and divider writes (2026-12-19)

<span style="color: #006A4E;">Completed: use the old divider's pending
pulse when selecting an independent fast clock, and mask queued mux pulses
when a retained fast borrow reloads after returning to slow clock.</span>
No ABI, allocation, startup or mixer change. Two independent 700416-case
matrices repair 63482 and 3985 cases with no new failures/categories;
the reverse matrix still has 28830 differences. Reference-only PAL/NTSC
regressions and all five family sanitizer gates pass, MPT separately
NASM/portable. Real RMT now matches 3871/3874 windows, fixing Sadeness
without new failed cases/categories. Full Sadeness TIME139.267s passes
SDK PCM/chunks/reset/seek/checkpoint/explicit-time EOF in both simultaneous
and staggered schedules. The new optional staggered host probe reuses the
existing SDK acceptance checks. No independent analog fidelity claim;
see [the divider audit](../../../../docs/ATARI8_POKEY_FAST_DIVIDER.md).


## Pending low borrow at the next slow edge (2026-12-19)

<span style="color: #006A4E;">Completed: retain a low borrow already
2..4 clocks from output when a fast pair splits at the next slow edge
without a divider change; retain the high byte and mask the old pulse.</span>
No ABI, allocation, startup or mixer change. All 3874 real RMT windows
now match the independent digital POKEY model after the explicit register
preamble: three repaired, no new failed cases or signal categories.
Combined Dimos remains separately unavailable. The reachable scan repairs
43732 of 51072 transitions without new failures; the broad split matrix
repairs 82 but still has 1411 failures. Reference-only PAL/NTSC goldens
and all five family sanitizer gates pass, MPT separately NASM/portable.
Three complete declaredTIME SDK checks pass in both write schedules,
including PCM/chunks/reset/seek/checkpoint/explicit-time EOF. ASAP A/B
leaves renderer-default PCM unchanged; independent analog fidelity and
the full goal remain open. See [the pending-low audit](../../../../docs/ATARI8_POKEY_LOW_PENDING.md).


## Optional original ASAP register-write capture (2026-12-19)

`tests/probe_atari8_asap_writes.py` observes a pinned external ASAP copy at
register dispatch, including indexed/indirect/RMW and host writes. It keeps
INIT and playback separate and requires unchanged PCM against a plain build;
an optional asapconv comparison adds a separate executable control. Targeted
PAL/mono and NTSC/stereo tests pass. Three real RMT/SAP pairs match original
playback traces; 9000 native staggered writes match values/order. Clock-origin
conventions and native INIT remain open, with no decoder/default change.
See [the capture report](../../../../docs/ATARI8_ASAP_WRITE_TRACE.md).


## RMT completed-cycle writes and pending borrow ownership (2026-12-19)

<span style="color: #006A4E;">Staggered write clocks now match original ASAP
completed-cycle timestamps; POKEY retains low wrap, high counter ownership
and pending waveform/filter events across join/split/selector changes.</span>
Rapid follow-ups and STIMER have independent regression coverage. All 3874
controlled short RMT windows match, with combined Dimos separately unavailable.
New reference-only goldens cover 1328 PAL/NTSC runs; all five sanitizer gates
pass, MPT both NASM/portable. Five real modules complete declared TIME through
both SDK write schedules, including PCM/seek/reset/explicit-time EOF.
The private POKEY state grows from 504 to 508 bytes on the tested x86-64 build;
public ABI and the simultaneous schedule stay unchanged. Broad split and
follow-up matrices still have 447 and 5610 failures respectively; independent
analog fidelity and actual startup remain open. Work is paused after this
stage at the user's request. See [the audit](../../../../docs/ATARI8_RMT_WRITE_DEADLINES.md).

### Default SAP physical STIMER (2026-12-21)

Normal SAP CPU playback now selects physical STIMER before INIT, including
buffer construction/fresh seek and complete scheduler preflight. This is
three call-site changes in SAP; the shared POKEY reset default and RMT,
SAP-R, LZSS, VGM and MPT are unchanged. Explicit low-level
`atari8_sapb_open_model(..., 0)` remains a legacy diagnostic.

The full current SAP ASan/UBSan gate passes with LSan disabled. A new
16-configuration owned-buffer/PCM/seek/reset test detects both the old
normal model and a buffer-only reversion. The separate complete 707-entry
preflight and eight full SDK TIME comparisons remain different evidence
scopes. See [the acceptance report](../../../../docs/ATARI8_SAP_PHYSICAL_STIMER_CANDIDATE.md).
This does not establish independent analog PCM conformance.

### Historical v0 diagnostic write dispatch (2026-12-21)

The optional RMT timed-write schedule now accounts for the original v0
absolute AUDCTL loads; v1 uses immediate operands. All 2448 ordered
cycle/address/value observations match original-player captures: three
historical SAPs plus authored mono/stereo PAL engine 1–4 and NTSC engine
1–2 cases. The tracer has an explicit `--ntsc` flag with the old CLI
unchanged. Default playback, shared POKEY and v1 timing are unchanged.
The RMT gate excluding the unchanged shared clock suite passed ASan/UBSan;
selected NTSC cases have additional focused coverage. This is emulator
dispatch timing, not hardware startup or analog PCM acceptance. See
[the v0 report](../../../../docs/ATARI8_RMT_HISTORICAL_V0.md).
