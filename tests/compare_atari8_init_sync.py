#!/usr/bin/env python3
"""Compare the diagnostic post-INIT timer sync against baseline and ASAP."""
import argparse
import subprocess
from pathlib import Path

from compare_atari8_phase_transition import store, segment, phase, relative, fixture


def initial_fixture(channel, freq, delay):
    init = b"\xea" * delay + b"".join([
        store(15, 3), store(8, 0),
        store(0, 12), store(1, 0xab if channel == 0 else 0xa0),
        store(2, freq), store(3, 0xab if channel == 1 else 0xa0),
        store(9, 0), b"\x60",
    ])
    player = bytes.fromhex("CE 00 22 D0 05") + store(2, 12) + b"\x60"
    return (b"SAP\r\nTYPE B\r\nNTSC\r\nINIT 2000\r\nPLAYER 2100\r\nTIME 00:04\r\n"
            b"\xff\xff" + segment(0x2000, init)
            + segment(0x2100, player) + segment(0x2200, bytes([60])))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--asap", type=Path, required=True)
    p.add_argument("--renderer", type=Path, default=Path("build/render_atari8_sapb"))
    p.add_argument("--out", type=Path, default=Path("build/pokey-init-sync"))
    a = p.parse_args()
    a.out.mkdir(parents=True, exist_ok=True)
    cases = [(f"init-{f}-{n}", [initial_fixture(ch, f, n) for ch in (0, 1)])
             for f, n in [(12, 0), (13, 0), (14, 0), (19, 0), (31, 0),
                          (31, 14), (31, 28), (31, 56), (31, 112)]]
    cases += [(f"excursion-{hold}", [fixture(ch, hold) for ch in (0, 1)])
              for hold in (1, 2, 3, 10, 30, 60)]
    print("case | baseline | synced | ASAP | synced error (deg)", flush=True)
    for name, inputs in cases:
        result = {}
        for label, clock in (("baseline", 1789773), ("synced", 1789773),
                             ("ASAP", 1789633.338)):
            phases = []
            for channel, data in enumerate(inputs):
                sap = a.out / f"{name}-{channel}.sap"
                sap.write_bytes(data)
                wav = sap.with_suffix(f".{label}.wav")
                if label == "ASAP":
                    cmd = [str(a.asap.resolve()), "-o", str(wav), "-t", "00:04",
                           "-R", "48000", "-s", "0", str(sap)]
                else:
                    cmd = [str(a.renderer.resolve()), str(sap), str(wav),
                           "4", "0", "--frame-restart"]
                    if label == "synced":
                        cmd.append("--sync-init-timers")
                run = subprocess.run(cmd, timeout=60, capture_output=True, text=True)
                if run.returncode:
                    raise RuntimeError(f"{cmd}: {run.stderr}")
                phases.append(phase(wav, clock, 96000, 48000))
            result[label] = relative(phases)
        err = (result["synced"] - result["ASAP"] + 180) % 360 - 180
        print(f"{name:14} | {result['baseline']:+8.2f} | {result['synced']:+8.2f}"
              f" | {result['ASAP']:+8.2f} | {err:+8.2f}", flush=True)


if __name__ == "__main__":
    main()
