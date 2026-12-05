#!/usr/bin/env python3
"""AAC FLV regression using FFmpeg only as an independent muxer (no re-encoding).

Each FLV decode must equal the original MP4 decode byte for byte, with MP4
gapless trimming disabled because FLV does not carry its edit list.
"""
import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
CASES = (
    ("LC-960", "lc960_st.m4a"),
    ("Main-960", "main960_st.m4a"),
    ("HE-AAC-960", "he960_stereo.m4a"),
    ("HE-AAC-v2-960", "he960_ps.m4a"),
    ("AAC-LD-480", "ld_480_st.m4a"),
    ("AAC-ELD-SBR", "eldsbr_dual.m4a"),
    ("USAC-SBR-2:1", "usac_r3.m4a"),
    ("USAC-SBR-8:3", "usac_x5.m4a"),
    ("USAC-SBR-4:1", "usac_x8.m4a"),
)


def run(args):
    result = subprocess.run(args, cwd=ROOT, capture_output=True, text=True, timeout=120)
    if result.returncode:
        raise RuntimeError(f"{args[0]} exited {result.returncode}: {result.stdout}{result.stderr}")
    return result.stdout.strip()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", type=Path, default=ROOT / "build/maktabasauti_cli")
    args = parser.parse_args()
    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg or not args.cli.is_file():
        parser.error("requires ffmpeg and a built maktabasauti_cli; no comparison was performed")
    with tempfile.TemporaryDirectory(prefix="sauti-flv-profiles-") as temporary:
        work = Path(temporary)
        for label, name in CASES:
            source = ROOT / "tests/data" / name
            flv, original, decoded = work / "audio.flv", work / "original.f32", work / "flv.f32"
            run([ffmpeg, "-v", "error", "-y", "-i", str(source), "-map", "0:a:0", "-c:a", "copy", "-f", "flv", str(flv)])
            run([str(args.cli), str(source), str(original), "--nongapless"])
            description = run([str(args.cli), str(flv), str(decoded), "--nongapless"])
            if not original.stat().st_size or original.read_bytes() != decoded.read_bytes():
                raise RuntimeError(f"{label}: PCM mismatch between MP4 and FLV")
            if " in flv " not in description:
                raise RuntimeError(f"{label}: wrong container reported: {description}")
            run([str(args.cli), str(flv), str(decoded), "--nongapless", "--opt", "aac.flv.timestamps=strict"])
            if original.read_bytes() != decoded.read_bytes():
                raise RuntimeError(f"{label}: strict timestamps changed PCM")
            print(f"PASS {label}: identical PCM, default and strict timestamps ({original.stat().st_size} bytes)", flush=True)
    print(f"PASS AAC in FLV: {len(CASES)} cases, independently muxed, without transcoding")


if __name__ == "__main__":
    main()
