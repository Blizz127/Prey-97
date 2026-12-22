#!/usr/bin/env python3
"""Makes new spoken lines with ElevenLabs, in voices designed from a description.

    python3 tools/generate_voices.py             pick the voices, then make the lines that are missing
    python3 tools/generate_voices.py --list      show voices and lines, make nothing
    python3 tools/generate_voices.py --only new_talon_kill_1       make these again
    python3 tools/generate_voices.py --recast talon                choose another voice for someone
    python3 tools/generate_voices.py --use talon=VOICE_ID          use a voice from your ElevenLabs library

The lines of the story are read from the levels in game/maps, the remarks and the voices from
tools/voices.json. The voices are new: nobody's real voice is copied. ElevenLabs wants the consent of the person before a voice is cloned, and the actors
of 1998 have not given it. With --use you can put in a licensed voice, or the voice of an
actor you have hired.

The key comes from ELEVENLABS_API_KEY, or is asked for without being shown. It is sent to
ElevenLabs only and never written anywhere. It needs access to voices (write), voice
generation and text to speech. The files go to voices/, which Git ignores.
"""
import argparse
import base64
import getpass
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import urllib.error
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import generate_sounds as sounds  # noqa: E402  (needs the line above)

VOICE_ID = re.compile(r'^[A-Za-z0-9]{8,64}$')


def post(api, key, path, body):
    r = urllib.request.Request(api + path, json.dumps(body).encode(), {'xi-api-key': key, 'Content-Type': 'application/json'})
    try:
        with urllib.request.urlopen(r, timeout=180) as answer:
            return answer.read()
    except urllib.error.HTTPError as e:
        raise sounds.ApiError(e.code, e.read().decode('utf-8', 'replace')) from None


def story(maps, voices):
    """The lines that the levels speak, for the voices that we make: {file name: [who, words]}."""
    found = {}
    for level in sorted(maps.glob('*.p98map')):
        for text in level.read_text(encoding='utf-8').splitlines():
            m = re.match(r'on .+? (?:speak|aside) (\w+) (\w+) (?:rec=\w+ )?(.+)$', text)
            if not m or m[2] not in voices:
                continue
            name, line = 'line_' + m[1], [m[2], m[3]]
            if found.setdefault(name, line) != line:
                sys.exit(f'{level.name}: {m[1]} is said in two ways')
    return found


def player():
    """A program that can play the auditions, if there is one."""
    for command in (['mpv', '--no-video', '--really-quiet'], ['ffplay', '-nodisp', '-autoexit', '-loglevel', 'quiet']):
        if shutil.which(command[0]):
            return command
    return None


def cast(api, key, who, voice, out, choose):
    """Has a few voices designed, lets the user pick one, and returns its id."""
    answer = json.loads(post(api, key, '/v1/text-to-voice/design', {'voice_description': voice['description'], 'text': voice['sample']}))
    previews = answer['previews']
    if not previews:
        raise sounds.ApiError(200, 'no voice came back')
    folder = out / 'auditions'
    folder.mkdir(parents=True, exist_ok=True)
    print(f'\n{who}: {len(previews)} voices to choose from. Listen to them:')
    for i, p in enumerate(previews, 1):
        file = folder / f'{who}_{i}.mp3'
        file.write_bytes(base64.b64decode(p['audio_base_64']))
        print(f'  {i}: {file}')
        if sys.stdin.isatty() and player():
            subprocess.run([*player(), str(file)], check=False)
    pick = choose(who, len(previews))
    made = json.loads(post(api, key, '/v1/text-to-voice', {'voice_name': voice['name'], 'voice_description': voice['description'],
                                                            'generated_voice_id': previews[pick - 1]['generated_voice_id']}))
    if not VOICE_ID.match(made.get('voice_id', '')):
        raise sounds.ApiError(200, 'no voice id came back')
    return made['voice_id']


def ask(who, count):
    while True:
        text = input(f'Which one for {who}? 1-{count}, or Enter for 1: ').strip() or '1'
        if text.isdigit() and 1 <= int(text) <= count:
            return int(text)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--list', action='store_true')
    p.add_argument('--only', nargs='+', default=[], metavar='LINE')
    p.add_argument('--recast', nargs='+', default=[], metavar='WHO')
    p.add_argument('--use', nargs='+', default=[], metavar='WHO=ID')
    p.add_argument('--out', type=Path, help='default: voices/ beside the tools folder')
    p.add_argument('--maps', type=Path, default=HERE.parent / 'game/maps')
    p.add_argument('--script', type=Path, default=HERE / 'voices.json')
    p.add_argument('--api', default='https://api.elevenlabs.io', help=argparse.SUPPRESS)  # for tests
    a = p.parse_args()
    out = a.out or HERE.parent / 'voices'
    script = json.loads(a.script.read_text(encoding='utf-8'))
    voices = script['voices']
    lines = {**story(a.maps, voices), **script['lines']}
    given = dict(u.split('=', 1) if '=' in u else (u, '') for u in a.use)
    unknown = (set(a.only) - set(lines)) | (set(a.recast) | set(given)) - set(voices)
    if unknown:
        sys.exit('unknown: ' + ', '.join(sorted(unknown)))
    for who, voice_id in given.items():
        if not VOICE_ID.match(voice_id):
            sys.exit(f'{who}: that does not look like a voice id')

    log = out / 'made.json'
    made = json.loads(log.read_text()) if log.exists() else {}
    chosen = made.setdefault('voices', {})
    done = made.setdefault('lines', {})
    chosen.update(given)
    for who in a.recast:
        chosen.pop(who, None)

    def voice_of(who):  # small parts have one of ElevenLabs' own voices, which needs no choice and no room
        return chosen.get(who) or voices[who].get('id')

    def stamp(name):
        who, text = lines[name]
        return hashlib.sha256(json.dumps([script['model'], voice_of(who), voices[who]['settings'], text]).encode()).hexdigest()

    def todo():
        return a.only or [n for n in lines if done.get(n) != stamp(n) or not (out / f'{n}.wav').exists()]

    if a.list:
        for who, v in voices.items():
            print(f'{who}: {voice_of(who) or "not chosen yet"}\n    {v["description"]}')
        for n in lines:
            print(f'{"to make" if n in todo() else "done":8} {n:22} {lines[n][0]:12} {lines[n][1]}')
    print(f'{len(todo())} of {len(lines)} lines to make, {sum(len(lines[n][1]) for n in todo())} characters')
    if a.list or not todo():
        return
    key = (os.environ.get('ELEVENLABS_API_KEY') or getpass.getpass('ElevenLabs API key (not shown): ')).strip()
    if not key:
        sys.exit('no key given')
    out.mkdir(parents=True, exist_ok=True)

    def keep():
        log.write_text(json.dumps(made, indent=1))  # after each step, so nothing is paid for twice

    for who in voices:
        if voice_of(who) or not any(lines[n][0] == who for n in todo()):
            continue
        try:
            chosen[who] = cast(a.api, key, who, voices[who], out, ask)
        except sounds.ApiError as e:
            sys.exit(f'{who}: {e}')
        keep()
    failed = 0
    for n in todo():
        who, text = lines[n]
        try:
            raw = post(a.api, key, f'/v1/text-to-speech/{voice_of(who)}?output_format=pcm_{sounds.RATE}',
                       {'text': text, 'model_id': script['model'], 'voice_settings': voices[who]['settings']})
            samples = sounds.tidy(sounds.little_endian(raw), False)
            sounds.save(out / f'{n}.wav', samples)
        except (sounds.ApiError, ValueError, OSError) as e:
            print(f'{n}: {e}')
            failed += 1
            if isinstance(e, sounds.ApiError) and e.status in (401, 402):
                sys.exit('stopped: the key was refused, lacks a permission, or the plan has no credits left')
            continue
        done[n] = stamp(n)
        keep()
        print(f'{n}: {len(samples) / sounds.RATE:.2f} s  {text}')
    if failed:
        sys.exit(f'{failed} failed. Run this again to retry only those.')
    print(f'done. The game loads them from {out}')


if __name__ == '__main__':
    main()
