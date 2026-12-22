#!/usr/bin/env python3
"""Speaks every line with a free voice on this computer, so that nothing is silent until the real
voices are made with tools/generate_voices.py. Needs no account and sends nothing anywhere.

    pip install kokoro-onnx soundfile
    python3 tools/standin_voices.py --model kokoro-v1.0.onnx --voices voices-v1.0.bin --out standin

The model is Kokoro 82M (Apache 2.0): github.com/thewh1teagle/kokoro-onnx, release
model-files-v1.0. The game uses these files only for lines that nobody else speaks: put the
folder last in $PREY_VOICES.
"""
import argparse
import json
import sys
import zlib
from pathlib import Path

import numpy as np
import soundfile
from kokoro_onnx import Kokoro

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from generate_voices import story  # noqa: E402

RATE = 22050
# Who sounds like which mix of the model's voices; how fast; and how much deeper (1: as it is).
CAST = {'talon': ({'am_fenrir': .55, 'am_michael': .45}, 1.04, .94),
        'elder': ({'bm_lewis': .35, 'am_onyx': .65}, .80, .87),
        'machine': ({'am_onyx': 1.0}, .85, .84),
        'ray': ({'am_puck': 1.0}, 1.0, 1.0),
        'thomas': ({'am_eric': .5, 'bm_lewis': .5}, .9, .95),
        'mary': ({'af_bella': .6, 'af_sarah': .4}, 1.1, 1.0)}
SAY = {'Kiev': 'Key-ev', 'Naturally.': 'Naturally!'}


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--model', required=True)
    p.add_argument('--voices', required=True)
    p.add_argument('--out', type=Path, required=True)
    p.add_argument('--only', nargs='+', default=[])
    a = p.parse_args()
    a.out.mkdir(parents=True, exist_ok=True)
    speaker = Kokoro(a.model, a.voices)
    mixes = {who: sum(speaker.get_voice_style(v) * part for v, part in mix.items()) for who, (mix, _, _) in CAST.items()}
    lines = {**story(HERE.parent / 'game/maps', CAST), **json.loads((HERE / 'voices.json').read_text())['lines']}
    for name, (who, text) in lines.items():
        if a.only and name not in a.only:
            continue
        for word, instead in SAY.items():
            text = text.replace(word, instead)
        _, speed, deep = CAST[who]
        speed *= 1 + (zlib.crc32(name.encode()) % 100 - 50) / 900  # nobody says everything at one pace
        x, rate = speaker.create(text, voice=mixes[who], speed=speed / deep, lang='en-us')
        # Played slower it is deeper and longer; the speed above makes up for the length.
        at = np.arange(0, len(x) - 1, rate * deep / RATE)
        x = np.interp(at, np.arange(len(x)), x)
        loud = np.flatnonzero(np.abs(x) > .01)
        x = x[max(loud[0] - RATE // 50, 0):loud[-1] + RATE // 8]
        # Voices of the time were squeezed, to be heard over the guns.
        x = np.tanh(x / np.sqrt(np.mean(x[np.abs(x) > .02] ** 2)) * .33) * .85
        x[-400:] *= np.linspace(1, 0, 400)
        soundfile.write(a.out / f'{name}.wav', x.astype(np.float32), RATE, subtype='PCM_16')
        print(f'{name}: {len(x) / RATE:.1f} s')


if __name__ == '__main__':
    main()
