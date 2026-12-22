#!/usr/bin/env python3
"""Plays with a controller made of a script, without a screen: walks, aims, fires, saves, uses the menu."""
import os, subprocess, sys, tempfile, pathlib

program, root = sys.argv[1], pathlib.Path(__file__).resolve().parent.parent
env = dict(os.environ, SDL_VIDEO_DRIVER='offscreen', SDL_AUDIO_DRIVER='dummy')
failures = 0


def check(what, ok):
    global failures
    if not ok:
        failures += 1
        print('FAILED:', what)


def play(scene, *moves):
    """moves: (second, button or axis, value); a button without a value is pressed for a tenth of a second."""
    with tempfile.TemporaryDirectory() as folder:
        script = pathlib.Path(folder, 'moves')
        lines = []
        for m in moves:
            lines += [(m[0], m[1], m[2])] if len(m) == 3 else [(m[0], m[1], 1), (m[0] + .1, m[1], 0)]
        script.write_text(''.join(f'{a} {b} {c}\n' for a, b, c in sorted(lines, key=lambda l: l[0])))
        saves = pathlib.Path(folder, 'saves')
        done = subprocess.run([program, f'--game={root / "game"}', f'--scene={scene}', f'--saves={saves}', '--internal-height=100', f'--pad-script={script}'],
                              env=env, capture_output=True, text=True, timeout=120)
        settings = dict(l.split() for l in (saves / 'controls.cfg').read_text().splitlines()) if (saves / 'controls.cfg').exists() else {}
        return done, settings, (saves / 'quick.save').exists()


leave = lambda at: [(at, 'start'), (at + .3, 'dpup'), (at + .6, 'a')]  # the last line of the menu is "Quit"

done, settings, saved = play('combat_lab', (1, 'lefttrigger', 1), (1.5, 'righttrigger', 1), (1.7, 'righttrigger', 0), (1.8, 'lefttrigger', 0), (2.6, 'rightshoulder'), (3.2, 'dpdown'),
                             (3.6, 'start'), (3.9, 'dpdown'), (4.2, 'dpdown'), (4.5, 'dpdown'), (4.8, 'dpright'), (5.1, 'dpdown'), (5.4, 'dpdown'), (5.7, 'a'), (6, 'b'), *leave(6.5))
check('the menu quits: ' + done.stderr[-300:], done.returncode == 0)
check('the controller is found', 'controller: Scripted controller' in done.stdout)
check('firing alarms somebody', 'guard alerted' in done.stdout)
check('a mine is thrown', 'mine armed' in done.stdout)
check('the cross saves', saved and 'text: Saved.' in done.stdout)
check('settings are kept', settings.get('look') == '6' and settings.get('invert') == '1' and settings.get('mouse') == '5')

# The opening plays on after one press, and is skipped by a second one soon after.
once, _, _ = play('talon_house', (2, 'a'), *leave(7))
twice, _, _ = play('talon_house', (2, 'a'), (2.6, 'a'), *leave(7))
check('leaving the opening works', once.returncode == 0 and twice.returncode == 0)
check('one press does not skip it', 'scene skipped' not in once.stdout)
check('two presses do', 'scene skipped' in twice.stdout)

print('controller:', 'FAIL' if failures else 'PASS')
sys.exit(failures != 0)
