"""Runs the voice generator against a stand-in for the ElevenLabs API."""
import array, base64, json, math, re, subprocess, sys, tempfile, threading, wave
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path

root = Path(__file__).resolve().parents[1]
calls, mode = [], {'fail': None}


class Api(BaseHTTPRequestHandler):
    def log_message(self, *a): pass

    def do_POST(self):
        body = json.loads(self.rfile.read(int(self.headers['Content-Length'])))
        calls.append((self.path, body))
        status, answer = 200, b'{}'
        if self.headers['xi-api-key'] != 'good':
            status = 401
        elif self.path == '/v1/text-to-voice/design':
            assert 100 <= len(body['text']) <= 1000 and 20 <= len(body['voice_description']) <= 1000
            answer = json.dumps({'previews': [{'audio_base_64': base64.b64encode(b'mp3').decode(), 'generated_voice_id': f'gen{i}'} for i in range(3)]}).encode()
        elif self.path == '/v1/text-to-voice':
            answer = json.dumps({'voice_id': 'made' + body['generated_voice_id'] + 'xxxx'}).encode()
        elif self.path.startswith('/v1/text-to-speech/'):
            if mode['fail'] and mode['fail'] in body['text']:
                status = 500
            else:
                answer = array.array('h', [int(9000 * math.sin(i * .1)) for i in range(11025)]).tobytes()
        else:
            status = 404
        self.send_response(status)
        self.end_headers()
        self.wfile.write(answer)


server = HTTPServer(('127.0.0.1', 0), Api)
threading.Thread(target=server.serve_forever, daemon=True).start()
work = Path(tempfile.mkdtemp())
out = work / 'out'


def run(*args, key='good', answers=''):
    calls.clear()
    return subprocess.run([sys.executable, str(root / 'tools/generate_voices.py'), '--out', str(out), '--api', f'http://127.0.0.1:{server.server_port}', *args],
                          capture_output=True, text=True, input=answers, env={'ELEVENLABS_API_KEY': key, 'PATH': '/usr/bin:/bin'})


script = json.loads((root / 'tools/voices.json').read_text())
sys.path.insert(0, str(root / 'tools'))
from generate_voices import story  # noqa: E402
told = story(root / 'game/maps', script['voices'])
lines = {**told, **script['lines']}
assert len(told) > 60 and len(script['lines']) > 70 and all(n.startswith('line_') for n in told)
assert not any(who == 'grandfather' for who, _ in lines.values())  # only heard as recorded in 1998
assert run('--list').returncode == 0 and not calls
r = run(key='secret')
assert r.returncode and 'secret' not in r.stdout + r.stderr
mode['fail'] = lines['new_talon_kill_guard_5'][1]
r = run(answers='2\n\n3\n')  # the second Talon, the first elder, the third Mary
assert r.returncode and '1 failed' in r.stderr, r.stderr
made = json.loads((out / 'made.json').read_text())
assert made['voices'] == {'talon': 'madegen1xxxx', 'elder': 'madegen0xxxx', 'mary': 'madegen2xxxx'}
assert (out / 'auditions/talon_3.mp3').read_bytes() == b'mp3'
assert 'good' not in (out / 'made.json').read_text()  # never the key
mode['fail'] = None
r = run()
assert r.returncode == 0 and len(calls) == 1 and calls[0][0] == '/v1/text-to-speech/madegen1xxxx?output_format=pcm_22050', calls
assert run().returncode == 0 and not calls  # nothing is made twice
r = run('--use', 'mary=OtherVoice1234')
assert r.returncode == 0 and len(calls) == sum(l[0] == 'mary' for l in lines.values())
assert run('--use', 'mary=../x').returncode and run('--only', 'nothing').returncode and not calls
for n in lines:
    with wave.open(str(out / f'{n}.wav')) as w:
        assert (w.getnchannels(), w.getframerate()) == (1, 22050)

# Every remark is in the game's script, and every new line in the script exists.
cfg = (root / 'game/voices.cfg').read_text()
assert set(re.findall(r'(new_\w+)\.wav', cfg)) == set(script['lines'])
print('voice generator: PASS')
