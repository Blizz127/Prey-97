"""Runs the sound generator against a stand-in for the ElevenLabs API."""
import array, json, math, subprocess, sys, tempfile, threading, wave
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path

root = Path(__file__).resolve().parents[1]
tool = root / 'tools/generate_sounds.py'
calls, mode = [], {'fail': None, 'stereo': False}


class Api(BaseHTTPRequestHandler):
    def log_message(self, *a): pass

    def do_POST(self):
        body = json.loads(self.rfile.read(int(self.headers['Content-Length'])))
        calls.append((self.path, self.headers['xi-api-key'], body))
        status, answer = 200, b''
        if self.headers['xi-api-key'] != 'good':
            status, answer = 401, b'{"detail":"invalid key"}'
        elif mode['fail'] and mode['fail'] in body['text']:
            status, answer = 500, b'busy'
        else:
            quiet = 2000  # silence first, as real results often have
            n = int(body['duration_seconds'] * 22050)
            tone = [0 if i < quiet else int(9000 * math.sin(i * 0.1)) for i in range(n)]
            answer = array.array('h', [x for x in tone for _ in range(2 if mode['stereo'] else 1)]).tobytes()
        self.send_response(status)
        self.end_headers()
        self.wfile.write(answer)


server = HTTPServer(('127.0.0.1', 0), Api)
threading.Thread(target=server.serve_forever, daemon=True).start()
work = Path(tempfile.mkdtemp())
prompts = work / 'p.json'
prompts.write_text(json.dumps({'shot': {'seconds': 1, 'text': 'bang'}, 'ambience': {'seconds': 2, 'loop': True, 'text': 'rumble'}}))


def run(*args, key='good'):
    calls.clear()
    return subprocess.run([sys.executable, str(tool), '--out', str(work / 'out'), '--prompts', str(prompts),
                           '--api', f'http://127.0.0.1:{server.server_port}', *args],
                          capture_output=True, text=True, env={'ELEVENLABS_API_KEY': key, 'PATH': '/usr/bin:/bin'})


def read(name):
    with wave.open(str(work / 'out' / f'{name}.wav')) as w:
        assert (w.getnchannels(), w.getsampwidth(), w.getframerate()) == (1, 2, 22050)
        return array.array('h', w.readframes(w.getnframes()))


assert run('--list').returncode == 0 and not calls
r = run(key='bad')
assert r.returncode and 'refused' in r.stderr and len(calls) == 1 and 'bad' not in r.stdout + r.stderr

mode['fail'] = 'rumble'
r = run()
assert r.returncode and len(calls) == 2 and 'ambience: ElevenLabs answered 500' in r.stdout
mode['fail'] = None
r = run()
assert r.returncode == 0 and [c[2]['text'] for c in calls] == ['rumble'], r.stderr  # only what failed
assert calls[0][2]['loop'] is True and 'output_format=pcm_22050' in calls[0][0]
assert run().returncode == 0 and not calls  # nothing left to pay for

shot, loop = read('shot'), read('ambience')
assert max(map(abs, shot[:300])) > 1000 and 29000 < max(shot) <= 29500  # silence cut, level raised
assert len(loop) == 2 * 22050  # loops keep their exact length
mode['stereo'] = True
assert run('--only', 'shot').returncode == 0 and len(calls) == 1
assert abs(len(read('shot')) - len(shot)) < 5
assert not any('good' in f.read_text(errors='ignore') for f in (work / 'out').iterdir() if f.suffix == '.json')

# The prompts cover exactly the sounds the game knows.
names = (root / 'engine/core/sound.hpp').read_text().split('kSoundNames = {')[1].split('}')[0]
assert set(json.loads((root / 'tools/sounds.json').read_text())) == {n.strip(' "\n') for n in names.split(',')}
assert all(0.5 <= s['seconds'] <= 30 for s in json.loads((root / 'tools/sounds.json').read_text()).values())
print('sound generator: PASS')
