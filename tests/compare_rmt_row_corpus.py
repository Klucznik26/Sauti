"""Compare register dumps from C and NASM builds, counting partial traces separately."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import tempfile
from collections import Counter
from pathlib import Path
import subprocess


def full_comparison(args):
    """Use checked entry lines and counts, including packed SAP members."""
    from probe_rmt_original_drivers import images
    from summarize_rmt_play import summarize

    manifest = Path(__file__).with_name('rmt_original_drivers.json')
    full, original = [json.loads(p.read_bytes()) for p in args.play_reports]
    total = summarize(full, original, manifest)
    cases = json.loads(manifest.read_bytes())
    special = {key.replace('/', '__').replace('.sap', '.rmt'): key for key in cases}

    def checked(path, expected):
        blob = path.read_bytes()
        if hashlib.sha256(blob).hexdigest() != expected:
            raise ValueError(f'wrong image: {path}')
        return blob

    def verified_task(path, line, ticks, ms, scanlines, blob, diagnostic):
        # Both tools can agree on a truncated stereo trace. Verify chip
        # count against the actual XEX member, including packed modules.
        width = {b'RMT4': 10, b'RMT8': 20}.get(blob[6:10])
        if not width or len(diagnostic.splitlines()) != width + 1:
            raise ValueError(f'wrong PLAY register count: {path}, line {line}')
        # PAL PLAY dispatch includes clock zero and excludes the TIME boundary.
        if (not 0 <= line <= 255 or not 1 <= scanlines <= 32767 or ms <= 0
                or ticks != 1+(ms*1773447-1)//(114000*scanlines)):
            raise ValueError(f'invalid PLAY window: {path}, line {line}')
        return path, line, ticks

    def compare(task):
        path, line, ticks = task
        command = [path, str(ticks), '--start-line', str(line), '--per-play', '--skctl']
        try:
            a, b = [subprocess.run([exe, *command], capture_output=True, timeout=60)
                    for exe in (args.portable, args.native)]
        except subprocess.TimeoutExpired:
            return 'timeout'
        if a.returncode or b.returncode or a.stdout.count(b'\n') != ticks or b.stdout.count(b'\n') != ticks:
            return 'incomplete'
        if a.stdout != b.stdout or a.stderr != b.stderr:
            return 'different'
        return 'complete'

    with tempfile.TemporaryDirectory() as directory:
        tasks = []
        for module in full['modules']:
            name = module['module']
            if Path(name).name != name:
                raise ValueError('expected flat corpus names')
            path = args.corpus/name
            blob = checked(path, module['sha256'])
            if name not in special:
                tasks.extend(verified_task(path, s['start_line'], s['requested_rows'],
                                           s['duration_ms'], s['scanlines_per_row'], blob, s['diagnostic'])
                             for s in module['songs'])
                continue
            key = special[name]
            case = cases[key]
            sap = checked(args.asma/key, case['sap_sha256'])
            members = images(blob, sap, case['entries'])
            for entry in original['entries']:
                if entry['name'] != key:
                    continue
                member = Path(directory)/f"{name}-{entry['base']:04X}.rmt"
                member.write_bytes(members[entry['base']])
                part = checked(member, entry['member_sha256'])
                tasks.append(verified_task(member, entry['line'], entry['ticks'],
                                           entry['duration_ms'], entry['scanlines'], part, entry['result']))
        if not tasks or len(tasks) != total['entries'] or sum(t[2] for t in tasks) != total['play']:
            raise ValueError('incomplete PLAY coverage')
        counts = Counter()
        ticks = 0
        with ThreadPoolExecutor(max_workers=args.jobs) as pool:
            for task, result in zip(tasks, pool.map(compare, tasks)):
                counts[result] += 1
                if result == 'complete':
                    ticks += task[2]
                else:
                    print(result, *task)
        print(total['modules'], 'modules', dict(counts), ticks, 'matching PLAY rows')
        return int(counts['complete'] != len(tasks))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("corpus", type=Path)
    parser.add_argument("portable", type=Path)
    parser.add_argument("native", type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--ticks", type=int, default=1000)
    mode.add_argument("--play-reports", type=Path, nargs=2, metavar=("FULL", "ORIGINAL"))
    parser.add_argument("--asma", type=Path, help="directory with original SAP files")
    parser.add_argument("--jobs", type=int, default=2, choices=range(1, 17))
    args = parser.parse_args()
    if args.ticks <= 0 or args.portable.samefile(args.native):
        parser.error("use positive ticks and two distinct dump_atari8_rmt_registers binaries")
    if args.play_reports:
        if not args.asma:
            parser.error("--play-reports requires --asma")
        return full_comparison(args)
    counts = Counter()
    for path in sorted(args.corpus.rglob("*.rmt")):
        results = [subprocess.run([exe, path, str(args.ticks), "--auto-start", "--skctl", "--logical"],
                                  capture_output=True, timeout=30)
                   for exe in (args.portable, args.native)]
        a, b = results
        if a.returncode < 0 or (a.returncode, a.stdout, a.stderr) != (b.returncode, b.stdout, b.stderr):
            print("Mismatch or crash:", path, a.returncode, b.returncode)
            counts["failed"] += 1
        elif a.returncode or a.stdout.count(b"\n") != args.ticks:
            print("Incomplete:", path, a.returncode, a.stdout.count(b"\n"))
            counts["incomplete"] += 1
        else:
            counts["complete"] += 1
    print(dict(counts), "ticks per trace:", args.ticks)
    return int(not counts["complete"] or counts["failed"] != 0 or counts["incomplete"] != 0)


if __name__ == "__main__":
    raise SystemExit(main())
