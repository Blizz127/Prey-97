#!/usr/bin/env python3
"""Writes game/maps/canyon.p98map, the end of Chapter 1: the canyon with the shuttle.

    python3 game/maps/src/canyon.py [output file]

[reconstructed] The gameflow paper of 14 July 1998 ends the chapter outside, at a canyon where a
Trocaran shuttle waits, and Chapter 2 begins aboard it. It says no more than that. The canyon, the
shape of the shuttle, who guards it and all words are ours.
"""
import math
import random

import p98build
from p98build import *

p98build.set_room('canyon', 0)
R = 'canyon'
W, H = 46, 60

say('# Written by game/maps/src/canyon.py. Change that, not this.')
say('# [reconstructed] Chapter 1: the canyon and the shuttle. The place after the 1998 gameflow, the rest ours.')
say('version 1')
say(f'sector {R} slate 0 0 0 {W} {H} 26')
materials('''desert - 3 3 1 dirt .72 .48 .32
cliff - 3.2 3.2 1 rock .86 .50 .34
rock_near - 1.9 1.9 1 rock .70 .42 .30
hull metalGray5sah.bmp 2.2 4.4 1.5 panel .34 .38 .40
hull_dark METAL_~7.bmp 2.2 4.4 1.3 panel .22 .27 .26
hull_rib wall_tech03sah.bmp 1.2 2.4 1.1 corrugated .40 .34 .30
hull_floor floor_octa2sah.bmp 1.5 3 1.2 metal .44 .32 .22
wall_brace wall_braced01sa.bmp 2.4 2.4 1.2 panel .42 .26 .20
beam bracednot2sah.bmp 1.2 2.4 1.2 metal .36 .32 .28
frame - 1 .5 1 metal .40 .41 .44
drum_paint - 0 0 1 metal .30 .42 .34''')
say(f'look {R} none desert none')
say('unarmed')
say(f'sky {R}  .012 .016 .050  .12 .08 .12  .12 .10 .15  1.85 1.62 1.32')

say('\n# --- the walls of the canyon')
random.seed(77)


def rock(x, y, w, d, h, lean, side):
    cliff(round(x, 3), round(y, 3), round(w, 3), round(d, 3), round(h, 3), lean, side)


for y in range(0, H, 5):  # two uneven walls that come close in the middle
    pinch = 7 * math.exp(-((y - 24) / 9) ** 2)
    for side, sign in (('e', 1), ('w', -1)):
        deep = 7 + pinch + random.uniform(-1.4, 1.4)
        h = random.uniform(11, 21)
        x = deep / 2 if sign > 0 else W - deep / 2
        rock(x, y + 2.5, deep, 5, h, random.uniform(5, 14), side)
        low = random.uniform(1.4, 3.0)  # rubble at its foot
        if random.random() < .7:
            rock(deep + low / 2 - .3 if sign > 0 else W - deep - low / 2 + .3, y + random.uniform(1.6, 3.4), low, random.uniform(1.8, 3), random.uniform(.8, 2.6), 24, side)
rock(23, 1.6, 34, 3.2, 14, 10, 'n')
rock(23, 58.4, 34, 3.2, 17, 10, 's')
# where the cave from the base comes out
box(21.6, 3.0, 0, 22.0, 4.6, 2.9, 'rock_near')
box(24.4, 3.0, 0, 24.8, 4.6, 2.9, 'rock_near')
box(21.4, 3.0, 2.7, 25.0, 4.7, 3.3, 'rock_near')
box(22.0, 3.0, 0, 24.4, 3.6, 2.7, 'hull_dark')
light(23.2, 4.4, 2.3, .08, .42, .22, 5)
for x, y, r, h in ((20.0, 17.0, 1.3, 2.4), (27.4, 20.4, 1.6, 3.0), (19.8, 27.2, 1.1, 1.8), (26.0, 30.0, .9, 1.5)):
    pillar(x, y, 0, h, r, 'rock_near', 6, (random.uniform(-.3, .3), random.uniform(-.3, .3)), r * .35)

say('\n# --- the shuttle')
SX, SY = 23.0, 46.0
Z = 1.9


def deck(z0, z1, pts, mat, top=None, bottom=None):
    """A slab with this outline, counter-clockwise."""
    planes = []
    for (ax, ay), (bx, by) in zip(pts, pts[1:] + pts[:1]):
        dx, dy = bx - ax, by - ay
        n = math.hypot(dx, dy)
        n = (round(dy / n, 6), round(-dx / n, 6), 0)
        planes.append((n, n[0] * ax + n[1] * ay, mat))
    planes += [((0, 0, 1), z1, top or mat), ((0, 0, -1), -z0, bottom or mat)]
    brush(planes)


def shape(k, back=0.0):
    pts = [(-2.2, -8.2), (2.2, -8.2), (4.6, -3.0), (5.2, 4.0), (3.4, 8.4), (-3.4, 8.4), (-5.2, 4.0), (-4.6, -3.0)]
    return [(SX + x * k, SY + y * k + back) for x, y in pts]


deck(Z, Z + .5, shape(1.0), 'hull_dark', 'hull_floor', 'hull_rib')
deck(Z + 3.4, Z + 4.2, shape(1.0), 'hull', bottom='hull_rib')
deck(Z + 4.2, Z + 5.0, shape(.78, .6), 'hull_dark')
deck(Z + 5.0, Z + 5.5, shape(.45, 1.8), 'hull_rib')
# sides, open towards the cave
for a, b in ((1, 2), (2, 3), (3, 4), (4, 5), (5, 6), (6, 7), (7, 0)):
    (ax, ay), (bx, by) = shape(1.0)[a], shape(1.0)[b]
    dx, dy = bx - ax, by - ay
    n = math.hypot(dx, dy)
    ox, oy = -dy / n * .35, dx / n * .35
    deck(Z + .5, Z + 3.4, [(ax, ay), (bx, by), (bx + ox, by + oy), (ax + ox, ay + oy)], 'hull')
# engines and legs
for s in (-1, 1):
    pipe('y', SY + 5.5, SY + 9.6, SX + s * 4.4, Z + 1.6, .95, 'hull_rib')
    box(SX + s * 4.4 - .5, SY + 9.6, Z + 1.1, SX + s * 4.4 + .5, SY + 9.64, Z + 2.1, 'trim')
    light(SX + s * 4.4, SY + 10.2, Z + 1.6, .16, .50, .80, 6)
    for dy in (-4.5, 4.5):
        pillar(SX + s * 3.4, SY + dy, 0, Z, .28, 'beam', 8)
        pillar(SX + s * 3.4, SY + dy, 0, .2, .7, 'beam', 8)
# the ramp: 1.9 m up in shallow steps
for i in range(6):
    z = .4 * (i + 1)
    box(SX - 1.5, SY - 13.4 + i * .9, max(0, z - .35), SX + 1.5, SY - 12.5 + i * .9, z, 'hull_floor')
# light inside, and along the hull
light(SX, SY - 4, Z + 2.8, .85, .95, .70, 9)
light(SX, SY + 3, Z + 2.6, .70, .26, .12, 7)
for s in (-1, 1):
    say(f'strip {R} {f(SX + s * 1.75, SY - 8.22, Z + .8, SX + s * 1.75, SY - 8.22, Z + 3.0)}  0 -1 0  .14  .20 1.05 .55  9')
# running lights, so that it is a ship from far away
for s in (-1, 1):
    say(f'strip {R} {f(SX + s * .5, SY - 8.24, Z + 3.8, SX + s * 2.0, SY - 8.24, Z + 3.8)}  0 -1 0  .10  .20 1.05 .60  9')
    say(f'strip {R} {f(SX + s * 1.6, SY - 5.84, Z + 4.6, SX + s * .5, SY - 5.84, Z + 4.6)}  0 -1 0  .08  1.05 .22 .10  6')
    light(SX + s * 4.6, SY - 9.0, 1.2, .10, .42, .34, 8)
light(SX, SY - 12.5, Z + 8.0, .30, .62, .56, 15)
breakable('board1', SX - 3.6, SY + 5.0, Z + .5, SX - 2.2, SY + 6.4, Z + 1.7, 'wall_brace', 6, 'wall_brace')
breakable('board2', SX + 2.0, SY + 4.6, Z + .5, SX + 3.4, SY + 6.0, Z + 1.7, 'wall_brace', 6, 'wall_brace')
for i, (x, y) in enumerate(((17.6, 34.4), (18.3, 34.9), (28.8, 36.0))):
    drum(f'fuel{i}', x, y, 0, 5)
breakable('box1', 27.2, 33.0, 0, 28.6, 34.4, 1.2, 'wall_brace', 8, 'wall_brace')
breakable('box2', 17.0, 31.4, 0, 18.4, 32.8, 1.2, 'wall_brace', 8, 'wall_brace')

say('\n# --- what happens')
say(f'person {R} shuttle {f(23.0, 6.0, 12.0, 90)} shuttle thing')
for g in ('path', 'guards', 'late'):
    say(f'group {g}' + ' waits')
say(f'beast {R} {f(24.6, 27.0, 0, -90)} path')
say(f'beast {R} {f(21.6, 29.0, 0, -90)} path')
say(f'guard {R} {f(22.2, 39.4, 1.6, -90)} guards')
say(f'guard {R} {f(23.6, 41.4, Z + .5, -90)} guards')
say(f'guard {R} {f(23.0, 45.0, Z + .5, -90)} late')
for name, x, y, model in (('c_guard', 23.9, 28.6, 'guard'), ('c_man', 23.2, 26.9, 'mechanic'), ('c_old', 23.3, 25.7, 'old_man'), ('c_mary', 23.0, 24.4, 'mary'), ('c_last', 22.4, 22.9, 'guard')):
    say(f'person {R} {name} {f(x, y, 0, 90)} {model}')
say(f'trigger narrow {R} {f(15, 14, 0, 31, 17, 4)}')
say(f'trigger ramp {R} {f(SX - 1.6, SY - 13.5, 0, SX + 1.6, SY - 11.0, 4)}')
say(f'trigger aboard {R} {f(SX - 2.4, SY - 4.6, Z, SX + 2.4, SY - 1.0, Z + 3.2)}')
say("""on start camera canyon 6.6 23.0 9.0 8.0 23.0 40.0 5.0 23.0 21.0 4.4 23.0 42.0 3.4
on start glide shuttle 23.0 47.0 9.6 5.5
on start after 6.4 landed
on landed gone shuttle
on start after 6.4 line
on line camera canyon 6.0 27.6 30.6 1.3 23.2 33.6 1.5 27.3 31.6 1.35 23.0 36.4 2.5
on line run c_guard 23.4 32.2 0
on line after 1.34 up_c_guard
on up_c_guard run c_guard 23 45 2.4
on line run c_man 23 32.2 0
on line after 1.93 up_c_man
on up_c_man run c_man 23 45.2 2.4
on line run c_old 23 32.2 0
on line after 2.34 up_c_old
on up_c_old run c_old 23 45.4 2.4
on line run c_mary 23 32.2 0
on line after 2.79 up_c_mary
on up_c_mary run c_mary 23 45.6 2.4
on line run c_last 22.7 32.2 0
on line after 3.31 up_c_last
on up_c_last run c_last 23 45.8 2.4
on line after .3 there
on line after 5.9 aboard_all
on aboard_all gone c_guard
on aboard_all gone c_man
on aboard_all gone c_old
on aboard_all gone c_mary
on aboard_all gone c_last
on there speak canyon_start talon There. That's how they came. And that's how they took her.
on narrow bring path
on dead path after 1.5 out
on out bring guards
on out speak canyon_out talon rec=TBCompete01 One of me. A whole ship of them. Fair enough.
on ramp bring late
on aboard text The end of Chapter 1.
on aboard camera canyon 6.0 28.6 27.0 1.1 23.0 43.0 3.6 28.0 26.0 1.0 23.0 44.0 5.0
on aboard after 5.6 away
on away leave trocaran_shuttle""")
say(f'health {R} {f(24.4, 4.0, 1.4)} -1 0 0')
say(f'spawn {R} {f(23.2, 5.2, 1.7, 90)}')
write('canyon')
