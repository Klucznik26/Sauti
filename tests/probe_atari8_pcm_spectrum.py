#!/usr/bin/env python3
"""Diagnose captured RMT PCM using sample, spectrum and envelope comparisons.

Optional offline tool; requires NumPy and an existing report from
probe_atari8_rmt_startup_events.py. No delay, polarity, clock or gain fitting.
Spectral similarity is scale invariant; absolute RMS is reported separately.
Results are diagnostic, never an independent PCM-conformance gate.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path

import numpy as np

RATE = 48000
NFFT = 4096
HOP = 1024
RMS_BIN = 960


def require(condition, message):
    if not condition:
        raise ValueError(message)


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def cosine(a, b):
    norm_a, norm_b = float(np.linalg.norm(a)), float(np.linalg.norm(b))
    return float(np.vdot(a, b).real / (norm_a * norm_b)) if norm_a and norm_b else None


def correlation(a, b):
    return cosine(a - a.mean(), b - b.mean())


def spectrum(values):
    window = np.hanning(NFFT)
    frames = np.lib.stride_tricks.sliding_window_view(values, NFFT)[::HOP]
    frames = frames - frames.mean(axis=1, keepdims=True)
    power = np.abs(np.fft.rfft(frames * window, axis=1)) ** 2
    power /= RATE * float(window @ window)
    power[:, 1:-1] *= 2
    return power


def envelope(values):
    frames = values[:len(values) // RMS_BIN * RMS_BIN].reshape(-1, RMS_BIN)
    return np.sqrt(np.mean((frames - frames.mean(axis=1, keepdims=True)) ** 2, axis=1))


def measure(native, reference):
    require(len(native) == len(reference) and len(native) >= NFFT, 'PCM shape/length mismatch')
    native, reference = native.astype(np.float64), reference.astype(np.float64)
    native_psd, reference_psd = spectrum(native), spectrum(reference)
    frequencies = np.fft.rfftfreq(NFFT, 1 / RATE)
    selected = frequencies >= 50
    native_envelope, reference_envelope = envelope(native), envelope(reference)
    native_rms = float(np.sqrt(np.mean((native - native.mean()) ** 2)))
    reference_rms = float(np.sqrt(np.mean((reference - reference.mean()) ** 2)))
    native_variation = float(native_envelope.std() / native_envelope.mean()) if native_envelope.mean() else None
    reference_variation = float(reference_envelope.std() / reference_envelope.mean()) if reference_envelope.mean() else None
    varying = (native_variation is not None and reference_variation is not None
               and native_variation > 1e-10 and reference_variation > 1e-10)
    mean_native, mean_reference = native_psd.mean(axis=0), reference_psd.mean(axis=0)
    return {
        'sample_correlation': correlation(native, reference),
        'ac_rms_native': native_rms,
        'ac_rms_reference': reference_rms,
        'rms_ratio_db': 20 * math.log10(native_rms / reference_rms) if native_rms and reference_rms else None,
        'rms_20ms_correlation': correlation(native_envelope, reference_envelope) if varying else None,
        'rms_20ms_relative_stddev_native': native_variation,
        'rms_20ms_relative_stddev_reference': reference_variation,
        'mean_psd_cosine_above_50hz': cosine(mean_native[selected], mean_reference[selected]),
        'stft_power_cosine_above_50hz': cosine(native_psd[:, selected].ravel(), reference_psd[:, selected].ravel()),
        'dominant_bin_native_hz': float(frequencies[selected][np.argmax(mean_native[selected])]) if np.any(mean_native[selected]) else None,
        'dominant_bin_reference_hz': float(frequencies[selected][np.argmax(mean_reference[selected])]) if np.any(mean_reference[selected]) else None,
        'fft_windows': len(native_psd),
        'fft_covered_frames': NFFT + (len(native_psd) - 1) * HOP,
        'rms_windows': len(native_envelope),
    }


def controls():
    time = np.arange(RATE) / RATE
    tone = 10000 * np.sin(2 * np.pi * (85 * RATE / NFFT) * time)
    opposite = measure(tone, -tone)
    detuned = measure(tone, 10000 * np.sin(2 * np.pi * (107 * RATE / NFFT) * time))
    silent = measure(np.zeros(RATE), np.zeros(RATE))
    require(opposite['sample_correlation'] < -0.999999, 'opposite-phase control failed')
    require(opposite['mean_psd_cosine_above_50hz'] > 0.999999
            and opposite['stft_power_cosine_above_50hz'] > 0.999999, 'phase-invariant spectrum control failed')
    require(detuned['mean_psd_cosine_above_50hz'] < 0.01
            and abs(detuned['dominant_bin_native_hz'] - detuned['dominant_bin_reference_hz']) > 200,
            'different-frequency control failed')
    require(all(silent[key] is None for key in ('sample_correlation', 'mean_psd_cosine_above_50hz',
                                               'dominant_bin_native_hz', 'dominant_bin_reference_hz')),
            'silence must not have a correlation or a dominant frequency')
    return {'opposite_phase_same_frequency': opposite, 'different_frequency': detuned, 'silence': silent}


def diagnose(measurement, output):
    require(not output.exists(), 'output must be a new directory')
    tool_path = Path(__file__).resolve()
    tool_hash = sha(tool_path)
    checked = {measurement: sha(measurement)}
    prior = json.loads(measurement.read_text())
    require(prior.get('diagnostic_only') and prior.get('independent_pcm_conformance') is False,
            'expected a startup-events diagnostic report')
    require(bool(prior['rows']), 'measurement must contain captured PCM')
    control_results = controls()
    rows = []
    for index, row in enumerate(prior['rows']):
        require(bool(row['variants']), 'measurement row must contain PCM variants')
        capture_path = Path(row['capture_report'])
        require(sha(capture_path) == row['capture_report_sha256'], 'capture report changed')
        checked[capture_path] = sha(capture_path)
        capture = json.loads(capture_path.read_text())
        require(capture.get('hooked_plain_pcm_identical') and capture.get('converter_pcm_identical'),
                'capture must confirm hooked/plain/asapconv PCM identity')
        require(capture['sample_rate'] == RATE and capture['channels'] == row['channels']
                and capture['song'] == row['song'], 'capture selection/rate mismatch')
        modules = [entry for entry in capture['sources'] if Path(entry['path']).suffix.lower() == '.rmt']
        require(len(modules) == 1 and modules[0]['sha256'] == row['module_sha256'], 'module identity mismatch')
        sources = [entry for entry in capture['sources'] if Path(entry['path']).name in ('asap.c', 'asap.h')]
        require(len(sources) == 2, 'capture must pin independent ASAP sources')
        artifacts = {}
        for name in ('trace.tsv', 'plain.raw', 'hooked.raw'):
            entries = [entry for entry in capture['artifacts'] if Path(entry['path']).name == name]
            require(len(entries) == 1, 'capture lacks an unambiguous ' + name)
            artifacts[name] = entries[0]
        for entry in sources + modules + list(artifacts.values()):
            path = Path(entry['path'])
            require(sha(path) == entry['sha256'], 'capture artifact changed: ' + str(path))
            checked[path] = entry['sha256']
        reference_path = Path(artifacts['plain.raw']['path'])
        require(reference_path.read_bytes() == Path(artifacts['hooked.raw']['path']).read_bytes(),
                'hooked/plain PCM identity failed')
        require(artifacts['trace.tsv']['sha256'] == row['trace_sha256'], 'trace identity mismatch')
        channels = row['channels']
        reference = np.fromfile(reference_path, dtype='<i2').reshape(-1, channels)
        frames = row['seconds'] * RATE
        require(len(reference) == frames == capture['pcm_frames'], 'reference PCM shape mismatch')
        for name, variant in row['variants'].items():
            native_path = measurement.parent / f'{index}-{name}.raw'
            require(sha(native_path) == variant['pcm_sha256'], 'native PCM changed: ' + str(native_path))
            checked[native_path] = variant['pcm_sha256']
            native = np.fromfile(native_path, dtype='<i2').reshape(-1, channels)
            require(len(native) == frames == variant['frames'], 'native PCM shape mismatch')
            scores = [measure(native[:, ch], reference[:, ch]) for ch in range(channels)]
            for ch, score in enumerate(scores):
                old = variant['sample_correlation'][ch]
                require((old is None and score['sample_correlation'] is None)
                        or (old is not None and score['sample_correlation'] is not None
                            and abs(old - score['sample_correlation']) < 1e-12), 'sample-correlation crosscheck failed')
            rows.append({'module': row['module'], 'module_sha256': row['module_sha256'], 'variant': name,
                         'frames': frames, 'channels': scores, 'native_sha256': sha(native_path),
                         'reference_sha256': sha(reference_path)})
    for path, digest in checked.items():
        require(sha(path) == digest, 'input changed during analysis: ' + str(path))
    require(sha(tool_path) == tool_hash, 'diagnostic tool changed during analysis')
    result = {
        'diagnostic_only': True, 'independent_pcm_conformance': False,
        'scope': ('Selected captured PCM only. No delay, polarity, clock or gain fitting and no conformance '
                  'thresholds. Dominant bins are mixture peaks, not individual instrument pitch.'),
        'settings': {'sample_rate': RATE, 'nfft': NFFT, 'hop': HOP,
                     'window': 'Hann symmetric; per-window mean removed; one-sided power density',
                     'similarity_min_hz': 50, 'frequency_resolution_hz': RATE / NFFT,
                     'rms_bin_frames': RMS_BIN, 'rms_bin_ms': 1000 * RMS_BIN / RATE,
                     'cosine_scale_invariant': True, 'absolute_rms_reported_separately': True},
        'controls': control_results, 'script_sha256': tool_hash, 'numpy_version': np.__version__,
        'source_inputs': [{'path': str(path), 'sha256': digest} for path, digest in checked.items()], 'rows': rows,
    }
    encoded = json.dumps(result, indent=2, allow_nan=False) + '\n'
    output.mkdir(parents=True, exist_ok=False)
    (output / 'report.json').write_text(encoded)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('measurement', type=Path, nargs='?')
    parser.add_argument('output', type=Path, nargs='?')
    parser.add_argument('--self-test', action='store_true')
    args = parser.parse_args()
    if args.self_test:
        if args.measurement or args.output:
            parser.error('--self-test takes no paths')
        controls()
        print('PASS: opposite phase, different frequency and silence diagnostic controls')
        return
    if args.measurement is None or args.output is None:
        parser.error('measurement and output paths are required')
    result = diagnose(args.measurement.resolve(strict=True), args.output.resolve())
    print(f'DIAGNOSTIC: {len(result["rows"])} variants, independent PCM conformance remains unproven')


if __name__ == '__main__':
    main()
