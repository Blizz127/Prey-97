#!/usr/bin/env python3
"""Makes the game's sound files with ElevenLabs from the prompts in sounds.json.

    python3 tools/generate_sounds.py             make what is missing or whose prompt changed
    python3 tools/generate_sounds.py --list      show the prompts and the total length, make nothing
    python3 tools/generate_sounds.py --only shot step      make these again

The key comes from ELEVENLABS_API_KEY, or is asked for without being shown. It is
sent to ElevenLabs only and never written anywhere. The files go to sounds/, which
Git ignores: the ElevenLabs terms do not allow passing them on by themselves, and
this repository is public. Using them inside the game is allowed.
"""
import argparse
import array
import getpass
import hashlib
import json
import os
import shutil
import subprocess
import sys
import urllib.error
import urllib.request
import wave
from pathlib import Path

RATE = 22050
MODEL = 'eleven_text_to_sound_v3'
HERE = Path(__file__).resolve().parent


class ApiError(Exception):
    def __init__(self, status, text):
        super().__init__(f'ElevenLabs answered {status}: {text[:300]}')
        self.status, self.text = status, text


def request(api, key, sound, output_format):
    body = {'text': sound['text'], 'duration_seconds': sound['seconds'], 'loop': sound.get('loop', False),
            'prompt_influence': sound.get('influence', 0.4), 'model_id': MODEL}
    r = urllib.request.Request(f'{api}/v1/sound-generation?output_format={output_format}', json.dumps(body).encode(),
                               {'xi-api-key': key, 'Content-Type': 'application/json'})
    try:
        with urllib.request.urlopen(r, timeout=180) as answer:
            return answer.read()
    except urllib.error.HTTPError as e:
        raise ApiError(e.code, e.read().decode('utf-8', 'replace')) from None


def little_endian(raw):
    samples = array.array('h', raw[:len(raw) // 2 * 2])
    if sys.byteorder == 'big':
        samples.byteswap()
    return samples


def fetch(api, key, sound):
    """Mono 16-bit samples at RATE."""
    try:
        samples = little_endian(request(api, key, sound, f'pcm_{RATE}'))
    except ApiError as e:
        # Some plans may not offer raw samples. Anything else is a real error.
        if e.status not in (400, 403, 422) or 'format' not in e.text.lower():
            raise
        if not shutil.which('ffmpeg'):
            raise ApiError(e.status, 'this plan only gives MP3, and converting that needs ffmpeg') from None
        mp3 = request(api, key, sound, 'mp3_44100_128')
        done = subprocess.run(['ffmpeg', '-v', 'error', '-i', '-', '-f', 's16le', '-ac', '1', '-ar', str(RATE), '-'],
                              input=mp3, capture_output=True)
        if done.returncode:
            raise ApiError(200, 'ffmpeg cannot read the answer: ' + done.stderr.decode()[:200]) from None
        return little_endian(done.stdout)
    # Raw samples do not say how many channels they have, but the length does.
    if len(samples) > 1.5 * sound['seconds'] * RATE:
        samples = array.array('h', ((samples[i] + samples[i + 1]) // 2 for i in range(0, len(samples) - 1, 2)))
    return samples


def tidy(samples, loop):
    """Even loudness, and no silence before the sound starts, or shots would lag."""
    peak = max((abs(x) for x in samples), default=0)
    if peak < 100:
        raise ValueError('the result is silent')
    if not loop:
        first = next(i for i, x in enumerate(samples) if abs(x) > peak * 0.03)
        samples = samples[max(0, first - RATE // 500):]
        last = next(i for i in range(len(samples) - 1, -1, -1) if abs(samples[i]) > peak * 0.005)
        samples = samples[:last + 1]
        for i in range(min(200, len(samples))):  # do not end with a click
            samples[-1 - i] = samples[-1 - i] * i // 200
    return array.array('h', (int(x * 29500 / peak) for x in samples))


def save(path, samples):
    if sys.byteorder == 'big':
        samples = array.array('h', samples)
        samples.byteswap()
    part = path.with_suffix('.part')
    with wave.open(str(part), 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(samples.tobytes())
    part.replace(path)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--list', action='store_true')
    p.add_argument('--only', nargs='+', default=[], metavar='NAME')
    p.add_argument('--out', type=Path, help='default: sounds/ beside the tools folder')
    p.add_argument('--prompts', type=Path, default=HERE / 'sounds.json')
    p.add_argument('--api', default='https://api.elevenlabs.io', help=argparse.SUPPRESS)  # for tests
    a = p.parse_args()
    out = a.out or HERE.parent / 'sounds'
    sounds = json.loads(a.prompts.read_text(encoding='utf-8'))
    unknown = set(a.only) - set(sounds)
    if unknown:
        sys.exit('unknown sound: ' + ', '.join(sorted(unknown)))

    log = out / 'made.json'
    made = json.loads(log.read_text()) if log.exists() else {}
    stamp = {n: hashlib.sha256((MODEL + json.dumps(s, sort_keys=True)).encode()).hexdigest() for n, s in sounds.items()}
    todo = a.only or [n for n in sounds if made.get(n) != stamp[n] or not (out / f'{n}.wav').exists()]
    if a.list:
        for n, s in sounds.items():
            print(f'{"to make" if n in todo else "done":8} {n:12} {s["seconds"]:5} s  {s["text"]}')
    print(f'{len(todo)} of {len(sounds)} sounds to make, {sum(sounds[n]["seconds"] for n in todo):.0f} seconds in total')
    if a.list or not todo:
        return
    key = os.environ.get('ELEVENLABS_API_KEY') or getpass.getpass('ElevenLabs API key (not shown): ')
    if not key.strip():
        sys.exit('no key given')
    out.mkdir(parents=True, exist_ok=True)
    failed = []
    for n in todo:
        try:
            samples = tidy(fetch(a.api, key.strip(), sounds[n]), sounds[n].get('loop', False))
            save(out / f'{n}.wav', samples)
        except (ApiError, ValueError, OSError) as e:
            print(f'{n}: {e}')
            failed.append(n)
            if isinstance(e, ApiError) and e.status in (401, 402):
                sys.exit('stopped: the key was refused or the plan has no credits left')
            continue
        made[n] = stamp[n]
        log.write_text(json.dumps(made, indent=1))  # after each one, so nothing is paid for twice
        print(f'{n}: {len(samples) / RATE:.2f} s')
    if failed:
        sys.exit(f'{len(failed)} failed. Run this again to retry only those.')
    print(f'done. The game loads them from {out}')


if __name__ == '__main__':
    main()
