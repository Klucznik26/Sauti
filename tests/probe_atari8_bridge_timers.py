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


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("token_file")
    args = p.parse_args()
    with AltirraBridge.from_token_file(args.token_file) as a:
        a.pause()
        a.boot_bare()
        slow_boundary(a)
        joined_timers(a)


if __name__ == "__main__":
    main()
