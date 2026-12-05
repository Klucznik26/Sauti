#!/usr/bin/env python3
"""Independent PAL POKEY pure-tone mute-phase probe via AltirraSDL."""
import argparse
import tempfile
from pathlib import Path

from altirra_bridge import AltirraBridge
from probe_atari8_bridge_audio_phase import capture, exact_step, volume


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("token_file",type=Path)
    args=parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-altirra-mute-") as tmp:
        wav=Path(tmp)/"probe.wav"
        with AltirraBridge.from_token_file(str(args.token_file)) as emulator:
            emulator.pause()
            emulator.config("video","pal")
            emulator.boot_bare()
            for frequency in (6,12,31,60,100):
                for hold in (1,2,4,8):
                    emulator.hwpoke(0xd20e,0)
                    emulator.hwpoke(0xd20f,0)
                    emulator.hwpoke(0xd208,0)
                    for ch in range(4):
                        emulator.hwpoke(0xd200+2*ch,frequency)
                        volume(emulator,ch,3 if ch<2 else 0)
                    emulator.hwpoke(0xd209,0)
                    emulator.hwpoke(0xd20f,3)
                    exact_step(emulator,2*312*114)
                    before=capture(emulator,wav,expected_pal=True)
                    volume(emulator,1,0)
                    exact_step(emulator,hold*312*114)
                    volume(emulator,1,3)
                    after=capture(emulator,wav,expected_pal=True)
                    volume(emulator,1,0)
                    single=capture(emulator,wav,expected_pal=True)
                    if single<1:
                        raise RuntimeError("single-channel signal is silent")
                    print(f"AUDF={frequency} hold={hold} before={before/(2*single):.6f} "
                          f"after={after/(2*single):.6f}",flush=True)


if __name__=="__main__":
    main()
