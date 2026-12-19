#!/usr/bin/env python3
"""Recover external MPD/MD1/MD2 and sample banks using original ASAP.

Recognition comes from ASAPInfo_GetOriginalModuleExt, not a filename guess.
This inventories source coverage; extraction is not playback acceptance.
The caller supplies an ASAP shared library and matching asapconv binary.
No music, player image or third-party source is bundled.
"""
import argparse
from collections import Counter
import ctypes as c
import hashlib
import json
from pathlib import Path
import subprocess


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=Path)
    parser.add_argument('library', type=Path)
    parser.add_argument('converter', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    archive = args.archive.resolve(strict=True)
    library, converter = args.library.resolve(strict=True), args.converter.resolve(strict=True)
    args.output.mkdir(parents=True, exist_ok=False)
    native = args.output/'modules'
    native.mkdir()
    lib = c.CDLL(str(library))
    signatures = {
        'ASAPInfo_New': (c.c_void_p, []),
        'ASAPInfo_Delete': (None, [c.c_void_p]),
        'ASAPInfo_Load': (c.c_bool, [c.c_void_p, c.c_char_p, c.c_char_p, c.c_int]),
        'ASAPInfo_GetOriginalModuleExt': (c.c_char_p, [c.c_void_p]),
        'ASAPInfo_GetSongs': (c.c_int, [c.c_void_p]),
        'ASAPInfo_GetDefaultSong': (c.c_int, [c.c_void_p]),
        'ASAPInfo_GetPlayerRateScanlines': (c.c_int, [c.c_void_p]),
        'ASAPInfo_IsNtsc': (c.c_bool, [c.c_void_p]),
        'ASAPInfo_GetDuration': (c.c_int, [c.c_void_p, c.c_int]),
    }
    for name, (result, arguments) in signatures.items():
        fn = getattr(lib, name)
        fn.restype, fn.argtypes = result, arguments

    def info(path, data):
        state = lib.ASAPInfo_New()
        if not state:
            raise MemoryError('ASAPInfo_New')
        try:
            if not lib.ASAPInfo_Load(state, str(path).encode(), data, len(data)):
                return None
            ext = lib.ASAPInfo_GetOriginalModuleExt(state)
            songs = lib.ASAPInfo_GetSongs(state)
            return {'extension': ext.decode('ascii') if ext else None,
                    'songs': songs, 'default_song': lib.ASAPInfo_GetDefaultSong(state),
                    'scanlines': lib.ASAPInfo_GetPlayerRateScanlines(state),
                    'ntsc': lib.ASAPInfo_IsNtsc(state),
                    'duration_ms': [lib.ASAPInfo_GetDuration(state, i) for i in range(songs)]}
        finally:
            lib.ASAPInfo_Delete(state)

    rows, errors, scanned = [], [], 0
    for path in sorted(archive.rglob('*')):
        if not path.is_file() or path.suffix.lower() != '.sap':
            continue
        if not path.resolve().is_relative_to(archive):
            raise ValueError('input escapes archive')
        data = path.read_bytes()
        scanned += 1
        metadata = info(path, data)
        if metadata is None:
            errors.append(str(path.relative_to(archive)))
            continue
        family = metadata['extension']
        if family not in ('mpd', 'md1', 'md2'):
            continue
        index = len(rows)
        target = (native/f'{index:04d}.{family}').resolve()
        command = [str(converter), '-o', str(target), str(path)]
        result = subprocess.run(command, capture_output=True, text=True, timeout=30)
        log = args.output/f'{index:04d}.log'
        log.write_text(result.stdout+result.stderr)
        row = {'index': index, 'source': str(path.relative_to(archive)),
               'source_sha256': hashlib.sha256(data).hexdigest(), 'family': family,
               'metadata': metadata, 'command': command, 'exit': result.returncode,
               'status': 'failure', 'outputs': []}
        outputs = [target]+sorted(target.parent.glob(target.stem+'.d*'))
        for output in outputs:
            if output.is_file():
                row['outputs'].append({'path': str(output), 'size': output.stat().st_size,
                                       'sha256': sha(output)})
        if result.returncode == 0 and target.is_file():
            extracted = info(target, target.read_bytes())
            banks = [p for p in outputs[1:] if p.is_file()]
            row['native_metadata'] = extracted
            row['metadata_differences'] = {
                key: {'sap': metadata[key], 'native': extracted[key]}
                for key in metadata if extracted and metadata[key] != extracted[key]}
            if (extracted and extracted['extension'] == family and
                    extracted['scanlines'] == metadata['scanlines'] and
                    (family == 'mpd' or len(banks) == 1)):
                row['status'] = 'extracted'
        rows.append(row)
    report = {'scope': __doc__, 'archive': str(archive), 'scanned_sap': scanned,
              'library_sha256': sha(library), 'converter_sha256': sha(converter),
              'script_sha256': sha(Path(__file__)), 'recognition_errors': errors,
              'summary': dict(Counter(row['status'] for row in rows)),
              'families': dict(Counter(row['family'] for row in rows)), 'rows': rows}
    (args.output/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    print(json.dumps({key: report[key] for key in ('scanned_sap', 'summary', 'families', 'recognition_errors')}))
    if errors or not rows or any(row['status'] != 'extracted' for row in rows):
        raise SystemExit(1)


if __name__ == '__main__':
    main()
