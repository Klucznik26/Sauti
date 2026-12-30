"""Export validated opaque RMT v2 segments using scan_atari8_rmt_v2."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import tempfile


def sha(data):
    return hashlib.sha256(data).hexdigest()


def extract(scanner, module, output):
    limit = 8 * 1024 * 1024
    with module.open('rb') as source:
        data = source.read(limit + 1)
    if len(data) > limit:
        raise ValueError('Module exceeds 8 MiB')
    # Scan exactly the bytes used for extraction, even if the original changes.
    with tempfile.TemporaryDirectory() as work:
        snapshot = Path(work) / 'module.rmt'
        snapshot.write_bytes(data)
        with tempfile.TemporaryFile() as report:
            subprocess.run([scanner, snapshot.name], cwd=work, stdout=report, check=True)
            report.seek(0)
            if report.readline() != b'v2\tmodule.rmt\n':
                raise ValueError('Expected a structurally valid RMT v2 module')
            entries = []
            end = 0
            for line in report:
                if len(entries) >= 4096:
                    raise ValueError('Export limited to 4096 segments')
                match = re.fullmatch(rb'([A-Z]{3}[0-9])\t(\d+)\t(\d+)\tmodule\.rmt\n', line)
                if not match:
                    raise ValueError('Malformed scanner output')
                tag, start, size = match.groups()
                start, size = int(start), int(size)
                if start < end + 8 or start + size > len(data) or data[start-4:start] != tag:
                    raise ValueError('Inconsistent segment bounds or tag')
                end = start + size
                name = f'{len(entries):04d}-{tag.decode()}.bin'
                entries.append(dict(tag=tag.decode(), offset=start, size=size,
                                    file=name, sha256=sha(data[start:end])))
    if not entries or end != len(data):
        raise ValueError('No extensions or incomplete scanner output')
    manifest = dict(module_sha256=sha(data), module_size=len(data), segments=entries)
    output.mkdir(mode=0o700)
    created = []
    try:
        for entry in entries:
            start = entry['offset']
            path = output / entry['file']
            with path.open('xb') as out:
                created.append(path)
                out.write(data[start:start+entry['size']])
        path = output / 'manifest.json'
        with path.open('x', encoding='utf8') as out:
            created.append(path)
            json.dump(manifest, out, indent=2)
            out.write('\n')
    except BaseException:
        for path in created:
            path.unlink(missing_ok=True)
        output.rmdir()
        raise
    return len(entries)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('scanner', type=Path, help='trusted scanner executable')
    parser.add_argument('module', type=Path)
    parser.add_argument('output', type=Path, help='new directory')
    args = parser.parse_args()
    try:
        print(extract(args.scanner.resolve(), args.module, args.output), 'segments')
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f'{error}\n')
