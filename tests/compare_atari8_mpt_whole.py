"""Measure full-song spectral similarity and any material past ASAP's duration."""
import io
import subprocess
import wave
import numpy as np


def reference(tool, path, *options):
    data = subprocess.check_output([tool, '-s', '0', '-R', '48000', *options, '-o', '-.wav', path])
    with wave.open(io.BytesIO(data)) as wav:
        if (wav.getframerate(), wav.getnchannels(), wav.getsampwidth()) != (48000, 1, 2):
            raise ValueError(f'Unexpected ASAP format for {path}')
        return np.frombuffer(wav.readframes(wav.getnframes()), dtype='<i2')


def rms(x):
    return float(np.std(x)) if len(x) else 0.


def spectrum(x):
    blocks = x[:len(x)//4096*4096].reshape(-1, 4096)
    return np.abs(np.fft.rfft(blocks * np.hanning(4096)))[:, 1:].mean(axis=0)


def compare(probe, tool, path, bank):
    pcm = np.frombuffer(subprocess.check_output([probe, 'compare', path, *bank]), dtype=np.int16)
    ref = reference(tool, path)
    end = len(ref)
    if len(pcm) > end:
        seconds = (len(pcm)+47999)//48000
        ref = reference(tool, path, '-t', f'{seconds//60:02}:{seconds%60:02}')
    if len(ref) < len(pcm) or len(pcm) < 4096:
        raise ValueError(f'Incomplete PCM for {path}')
    ref = ref[:len(pcm)]
    # Accumulate average spectra in bounded windows, including the last partial second.
    a = np.zeros(2048)
    b = np.zeros(2048)
    for start in range(0, len(pcm), 4096*128):
        stop = min(start+4096*128, len(pcm))
        for total, data in [(a, pcm), (b, ref)]:
            samples = data[start:stop]
            padded = np.pad(samples, (0, -len(samples) % 4096))
            total += spectrum(padded) * (len(padded)//4096)
    if not np.linalg.norm(a) or not np.linalg.norm(b):
        raise ValueError(f'Silent input: {path}')
    similarity = np.dot(a, b) / (np.linalg.norm(a)*np.linalg.norm(b))
    print(f'{path.name} frames={len(pcm)} asap={end} cosine={similarity:.5f} '
          f'tail_std={rms(pcm[end:]):.2f}/{rms(ref[end:]):.2f}', flush=True)
    return len(pcm)
