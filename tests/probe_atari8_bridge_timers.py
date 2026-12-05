#!/usr/bin/env python3
"""External AltirraBridge probe. Run with the external SDK on PYTHONPATH.
No emulator implementation or SDK code is bundled with Sauti.
"""
import argparse
from altirra_bridge import AltirraBridge


def step(a, n):
    if n:
        a.cycles(n)
        c = a.clock()
        if not c["step_completed"] or c["step_elapsed"] != n:
            raise RuntimeError(f"Incomplete cycle step: {c}")


def write(a, reg, value):
    a.hwpoke(0xD200 + reg, value)


def ack(a, mask):
    write(a, 14, 0)
    write(a, 14, mask)


def wait_irq(a, mask, limit):
    for t in range(1, limit + 1):
        step(a, 1)
        if not a.peek(0xD20E, 1)[0] & mask:
            return t
    raise RuntimeError(f"No IRQ mask={mask} within {limit} cycles")


def setup(a, ctl, low, freq, joined=False):
    write(a, 14, 0)
    write(a, 15, 3)
    write(a, 8, ctl)
    for ch in range(4):
        write(a, 2 * ch, 0)
        write(a, 2 * ch + 1, 0)
    write(a, 2 * low, freq & 255)
    if joined:
        write(a, 2 * low + 2, freq >> 8)
        write(a, 2 * low + 3, 0xAF)
    else:
        write(a, 2 * low + 1, 0xAF)
    write(a, 9, 0)


def slow_boundary(a):
    print("=== Slow divider: boundary relative to prior IRQ ===", flush=True)
    for ctl, div in [(0, 28), (1, 114)]:
        period = 4 * div
        setup(a, ctl, 0, 3)
        step(a, 2 * period + 8)
        for delay in range(div - 10, div - 3):
            ack(a, 1)
            wait_irq(a, 1, period + 10)
            ack(a, 1)
            step(a, delay)
            write(a, 9, 0)
            first = wait_irq(a, 1, period + div + 10)
            print(f"DIV={div:3} DELAY={delay:3} IRQ={first:4}", flush=True)


def joined_timers(a):
    print("=== Joined high timer: first IRQ and steady intervals ===", flush=True)
    for low, link, fast, mask in [(0, 0x10, 0x40, 2), (2, 0x08, 0x20, 4)]:
        for div, values in [(1, [0, 1, 64, 255, 256, 320]),
                            (28, [3]), (114, [3])]:
            ctl = link | (fast if div == 1 else int(div == 114))
            for freq in values:
                period = freq + 7 if div == 1 else (freq + 1) * div
                setup(a, ctl, low, freq, joined=True)
                step(a, 2 * period + 8)
                ack(a, mask)
                write(a, 9, 0)
                intervals = []
                for _ in range(4):
                    intervals.append(wait_irq(a, mask, 2 * period + div + 16))
                    ack(a, mask)
                steady = intervals[2:] == [period, period]
                print(f"PAIR={low+1}+{low+2} DIV={div:3} N={freq:3} "
                      f"EXPECTED={period:4} IRQ_GAPS={intervals} "
                      f"STEADY={'MATCH' if steady else 'DIFF'}", flush=True)


def absolute_phase(a):
    print("=== SKCTL release: first slow IRQ ===", flush=True)
    for ctl, div in [(0, 28), (1, 114)]:
        for freq in [0, 1, 3]:
            setup(a, ctl, 0, freq)
            write(a, 15, 0)
            write(a, 9, 0)
            step(a, 400)
            ack(a, 1)
            write(a, 15, 3)
            first = wait_irq(a, 1, (freq + 2) * div + 16)
            print(f"DIV={div:3} AUDF={freq} FIRST={first}", flush=True)


def pair_lag(a):
    print("=== Joined 1+2: low/high IRQ lag ===", flush=True)
    for div in [1, 28, 114]:
        ctl = 0x10 | (0x40 if div == 1 else int(div == 114))
        for freq in [0, 1, 3, 64]:
            setup(a, ctl, 0, freq, joined=True)
            period = freq + 7 if div == 1 else (freq + 1) * div
            step(a, 3 * period + 16)
            ack(a, 3)
            low, high = [], []
            for cycle in range(1, 5 * period + 16):
                step(a, 1)
                bits = ~a.peek(0xD20E, 1)[0] & 3
                if bits & 1:
                    low.append(cycle)
                if bits & 2:
                    high.append(cycle)
                if bits:
                    # Acknowledge only the sources that fired.
                    write(a, 14, 3 & ~bits)
                    write(a, 14, 3)
            lags = [t - max(x for x in low if x <= t)
                    for t in high if any(x <= t for x in low)]
            print(f"DIV={div:3} N={freq:3} LOW={low[:5]} "
                  f"HIGH={high[:5]} LAG={lags[:5]}", flush=True)


def audf_reload(a):
    print("=== AUDF capture relative to first CH2 IRQ ===", flush=True)
    mask = 2

    def reset(ctl, freq):
        write(a, 14, 0)
        write(a, 15, 0)
        write(a, 8, ctl)
        for ch in range(4):
            write(a, 2 * ch, freq)
            write(a, 2 * ch + 1, 0xA3 if ch < 2 else 0xA0)
        write(a, 9, 0)
        step(a, 400)
        ack(a, mask)
        write(a, 15, 3)

    def pending():
        return not (a.peek(0xD20E, 1)[0] & mask)

    for ctl, div, freq in [(0, 28, 3), (0, 28, 12),
                           (1, 114, 3), (1, 114, 12)]:
        period = (freq + 1) * div
        reset(ctl, freq)
        start = (25 if div == 28 else 84) + freq * div - 12
        step(a, start)
        if pending():
            raise RuntimeError("Baseline IRQ arrived before search window")
        first_ref = start + wait_irq(a, mask, 24)
        print(f"DIV={div} AUDF={freq} baseline={first_ref} "
              f"period={period}", flush=True)
        for offset in range(-5, 6):
            delay = first_ref + offset
            reset(ctl, freq)
            t = first_ref - 12
            step(a, t)
            if pending():
                raise RuntimeError("IRQ arrived before search window")
            first = None
            while t <= first_ref + 8:
                if pending() and first is None:
                    first = t
                    ack(a, mask)
                if t == delay:
                    write(a, 2, 2 * freq + 1)
                if first is not None and t >= delay:
                    break
                step(a, 1)
                t += 1
            if first is None:
                raise RuntimeError("First IRQ missing")
            # The second IRQ should occur near either the old or new
            # period. Skip only the quiet spans; verify the IRQ latch
            # before each search window so an earlier event cannot hide.
            second = None
            for gap in (period, 2 * period):
                target = first + gap - 8
                if target < t:
                    raise RuntimeError("Overlapping IRQ search windows")
                step(a, target - t)
                t = target
                if pending():
                    raise RuntimeError("Unexpected early second IRQ")
                for _ in range(16):
                    step(a, 1)
                    t += 1
                    if pending():
                        second = t
                        break
                if second is not None:
                    break
            if second is None:
                raise RuntimeError("Second IRQ missing")
            print(f"  delay={delay:4} offset={offset:+3} "
                  f"first={first:4} gap={second-first:4}", flush=True)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("token_file")
    p.add_argument("--phase", action="store_true",
                   help="probe SKCTL release and joined low/high IRQ lag")
    p.add_argument("--audf-reload", action="store_true")
    args = p.parse_args()
    with AltirraBridge.from_token_file(args.token_file) as a:
        a.pause()
        a.boot_bare()
        if args.audf_reload:
            audf_reload(a)
        elif args.phase:
            absolute_phase(a)
            pair_lag(a)
        else:
            slow_boundary(a)
            joined_timers(a)


if __name__ == "__main__":
    main()
