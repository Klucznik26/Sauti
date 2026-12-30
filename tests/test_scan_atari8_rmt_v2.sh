#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
d=$(mktemp -d)
trap 'rm -f "$d/scan" "$d/fixture" "$d/base.rmt"; rmdir "$d"' EXIT
flags="-std=c11 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie"
${CC:-cc} $flags tests/scan_atari8_rmt_v2.c src/decoders/retro/atari8/atari8_rmt.c -o "$d/scan"
${CC:-cc} $flags -x c -o "$d/fixture" - <<'C'
#include "tests/rmt_v2_song_fixture.h"
int main(void){
    uint8_t bytes[512];
    size_t n=rmt_v2_song_fixture(bytes,4,1,0);
    return fwrite(bytes,1,n,stdout)!=n;
}
C
"$d/fixture" > "$d/base.rmt"
python3 - "$d" <<'PY'
from pathlib import Path
import struct
import subprocess
import sys
root = Path(sys.argv[1])
path = root / 'base.rmt'
base = path.read_bytes()

def scan(data):
    path.write_bytes(data)
    result = subprocess.check_output([root / 'scan', path], text=True)
    return [line.rsplit('\t', 1)[0] for line in result.splitlines()]

assert scan(base) == ['v2']
expected = ['v2']
data = base
for tag, body in [(b'TUN0', b'PLR1'), (b'PLR9', bytes(range(256))),
                  (b'XYZ2', b'TUN1'), (b'TUN0', b'\x00\xff')]:
    offset = len(data) + 8
    data += struct.pack('<HH', 0xe000, 0xe003 + len(body)) + tag + body
    expected.append(f'{tag.decode()}\t{offset}\t{len(body)}')
    assert scan(data) == expected
    assert data[offset:offset+len(body)] == body
    rejected = scan(data[:-1])
    assert len(rejected) == 1 and rejected[0].startswith('v2-unverified-')
assert scan(b'PLR1TUN1') == ['other']
assert scan(base[:13] + b'\x01' + data[14:]) == ['header-1']
import hashlib
import json
import tempfile
with tempfile.TemporaryDirectory() as tmp:
    target = Path(tmp) / 'result'
    command = [sys.executable, 'tests/extract_atari8_rmt_v2.py', root / 'scan', path, target]
    def export(content, status):
        path.write_bytes(content)
        result = subprocess.run(command, capture_output=True)
        assert result.returncode == status, result.stderr
        assert b'AddressSanitizer' not in result.stderr and b'runtime error' not in result.stderr
    for invalid in [base, data[:-1], b'PLR1TUN1']:
        export(invalid, 1)
        assert not target.exists()
    full = data + struct.pack('<HH', 0xe000, 0xe003) + b'PLR0'
    from unittest.mock import patch
    import runpy
    extract = runpy.run_path('tests/extract_atari8_rmt_v2.py')['extract']
    path.write_bytes(full)
    original_open = Path.open
    def fail_second(self, *args, **kwargs):
        if self.name == '0001-PLR9.bin':
            raise OSError('simulated write failure')
        return original_open(self, *args, **kwargs)
    with patch.object(Path, 'open', fail_second):
        try:
            extract((root / 'scan').resolve(), path, target)
        except OSError as error:
            assert str(error) == 'simulated write failure'
        else:
            raise AssertionError('expected failed export')
    assert not target.exists()
    export(full, 0)
    export(data, 1)
    manifest = json.loads((target / 'manifest.json').read_text())
    assert manifest['module_sha256'] == hashlib.sha256(full).hexdigest()
    assert [row['tag'] for row in manifest['segments']] == ['TUN0','PLR9','XYZ2','TUN0','PLR0']
    assert len(list(target.iterdir())) == 6
    for row in manifest['segments']:
        body = (target / row['file']).read_bytes()
        start = row['offset']
        assert body == full[start:start+row['size']]
        assert hashlib.sha256(body).hexdigest() == row['sha256']
print('PASS: opaque export, hashes, empty payload, collision and invalid input')
print('PASS: RMT v2 extension boundaries, duplicates, unknown tags and truncated tails')
PY
