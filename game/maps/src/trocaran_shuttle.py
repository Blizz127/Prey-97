#!/usr/bin/env python3
"""Writes game/maps/trocaran_shuttle.p98map, the first level of Chapter 2.

    python3 game/maps/src/trocaran_shuttle.py [output file]

[reconstructed] Level CH2L1 of the gameflow paper of 14 July 1998, which gives a list of places with
what happens in each. Built here, in its order: the loading room with crates, a guard and a beast;
the hallway with a way down to the service conduits; the electrical service bay with its weapons
locker; the double door, where gas fills the room until a port is shot out, the override switch is
destroyed and the second door opens; the cells with Mary and the captives, the door controls and
the hidden panel; the stairs up; the hallway to the bridge; the bridge, whose door bursts open, and
Talon's capture. Not built, all optional in the paper: the storage room, the service shuttle, the
Keeper's sanctum, the recharge room and the specimen room. The floor plans, the looks and all of
the words are ours. The walls are pictures of 1997-98 ([Textures] in docs/EVIDENCE.md).
"""
import math

import p98build
from p98build import *

say('# Written by game/maps/src/trocaran_shuttle.py. Change that, not this.')
say('# [reconstructed] Chapter 2: the Trocaran shuttle. Places and events after the 1998 gameflow, plans and words ours.')
say('version 1')
materials('''shelf - 1 1 1 metal .42 .43 .46
frame - 1 .5 1 metal .30 .32 .34
beam bracednot2sah.bmp 1.2 2.4 1.2 metal .34 .32 .28
galvanized pipe_galvanizedsah.BMP 1 1 .8 metal .52 .50 .46
grate floor_grating01.bmp .6 2.4 1.3 metal .42 .32 .24
grate_wide floor_grated03s.bmp 1.2 2.4 1.3 metal .40 .30 .22
diamond floor_diam1sah.bmp .8 .8 1.2 metal .42 .42 .36
floor_plate floor_octa2sah.bmp 1.5 3 1.2 metal .44 .32 .22
wires a51_wirerun1sah.bmp 1.2 2.4 1.2 metal .34 .33 .30
wall_vent wall_tech01sah.bmp 1.5 3 1.1 corrugated .46 .36 .28
wall_ribs wall_tech03sah.bmp 1.2 2.4 1.1 corrugated .46 .36 .28
wall_fan wall_tech05sah.bmp 1.5 3 1.1 panel .46 .36 .28
wall_brace wall_braced01sa.bmp 2.4 2.4 1.2 panel .42 .26 .20
wall_shelf WALL_H~4.bmp 2.4 2.4 1.5 panel .22 .26 .22
wall_mural WALL_H~8.bmp 3.2 3.2 1.4 organic .56 .36 .18
wall_green METAL_~7.bmp 1.6 3.2 1.5 panel .24 .32 .28
wall_plate metalGray5sah.bmp 1.6 3.2 1.5 panel .30 .38 .34
trim_eye detail13bsah.bmp 1.2 .3 1.3 metal .46 .38 .26
slots detail30dsah.bmp 0 0 1.3 metal .44 .40 .34
screens tech_monitor3sm.bmp 0 0 1 plaster .20 .30 .26
screens_on tech_monitordisplay3sm.bmp 0 0 1.4 plaster .45 .70 .30
screen_big tech_monitor4sm.bmp 0 0 1.1 plaster .25 .28 .34
readout tech_crtdispsm.bmp 0 0 1.4 metal .24 .38 .26
hazard_paint - 1 1 1 hazard .8 .8 .8
space - 4 4 1 plaster .012 .014 .030
port_glass - 2 2 1 plaster .10 .17 .19
red_light - 1 1 1 plaster .75 .10 .07
cell_bar - .6 1.2 1 plaster .27 .285 .30''')

# Set by measuring against the screenshots of 1997: (light, reach)
GAIN = {'loading': (1.9, 1.3), 'hall': (1.9, 1.2), 'conduit': (1.6, 1.2), 'electric': (1.5, 1.1), 'lock': (2.1, 1.25), 'cells': (3.0, 1.45),
        'back': (3.0, 1.35), 'upper': (1.7, 1.15), 'bridge': (1.8, 1.45)}


def go(name, floor=0.0):
    set_room(name, floor)


def glow(x, y, z, r, g, b, radius):
    k, far = GAIN.get(p98build.R, (1, 1))
    light(x, y, z, r * k, g * k, b * k, radius * far)


def tube(x0, y0, z0, x1, y1, z1, facing, r, g, b, radius, wide=.12):
    k, far = GAIN.get(p98build.R, (1, 1))
    say(f'strip {p98build.R} {f(x0, y0, z0, x1, y1, z1)}  {f(*facing)}  {f(wide)}  {f(r * k, g * k, b * k)}  {f(radius * far)}')


def gate(name, side, at, z=0.0, mat='wall_green', locked=False, size=2.4, far=False):
    """A door leaf in this room, before the opening in its wall. It turns into the room, about
    the lower end of its place along the wall, or the other end if `far`."""
    x0, y0, _, x1, y1, _ = ROOMS[p98build.R]
    a, b, lo, hi = at - size / 2, at + size / 2, z + .005, z + size
    box_, hinge, way = {
        'n': ((a, y1 - .16, lo, b, y1 - .08, hi), (a, y1 - .16), 'right'), 's': ((a, y0 + .08, lo, b, y0 + .16, hi), (a, y0 + .16), 'left'),
        'e': ((x1 - .16, a, lo, x1 - .08, b, hi), (x1 - .16, a), 'left'), 'w': ((x0 + .08, a, lo, x0 + .16, b, hi), (x0 + .16, a), 'right')}[side]
    if far:
        hinge = (b, hinge[1]) if side in 'ns' else (hinge[0], b)
        way = 'left' if way == 'right' else 'right'
    say(f'door {p98build.R} {name} {f(*box_)} {f(*hinge)} {way} {mat}')
    if locked:
        say(f'lock {name}')


def surround(side, at, z=0.0, size=2.4):
    """The heavy frame around an opening."""
    x0, y0, _, x1, y1, _ = ROOMS[p98build.R]
    a, b = at - size / 2, at + size / 2
    for u0, u1, lo, hi in ((a - .3, a, z, z + size + .3), (b, b + .3, z, z + size + .3), (a, b, z + size, z + size + .3)):
        if side in 'ns':
            v0, v1 = (y1 - .22, y1) if side == 'n' else (y0, y0 + .22)
            box(u0, v0, lo, u1, v1, hi, 'trim_eye')
        else:
            v0, v1 = (x1 - .22, x1) if side == 'e' else (x0, x0 + .22)
            box(v0, u0, lo, v1, u1, hi, 'trim_eye')


def crate(name, x, y, z, w, d, h, shots=5):
    breakable(name, x, y, z, x + w, y + d, z + h, 'wall_brace', shots, 'wall_brace')


def ribs(axis_from, axis_to, step, high, deep=.45, lamp=(.30, .42, .36)):
    """Ribs along a hallway that runs in x, each with a pale lamp at its foot."""
    x0, y0, _, x1, y1, _ = ROOMS[p98build.R]
    x = axis_from
    while x < axis_to:
        for lo, hi, side in ((y0, y0 + deep, 1), (y1 - deep, y1, -1)):
            box(x, lo, 0, x + .6, hi, high, 'beam')
            foot = hi if side > 0 else lo
            tube(x + .3, foot, .35, x + .3, foot, .9, (0, side, 0), *lamp, 4.5, .18)
        box(x, y0 + deep, high - .25, x + .6, y1 - deep, high, 'beam')
        x += step


# ------------------------------------------------------------------ PP1: the loading room
say('\n# --- the loading room, past the airlock')
room('loading', 'slate', 0, 0, 0, 18, 14, 5.2, 'wall_plate', 'floor_plate', 'wall_vent')
go('loading')
box(6.6, 0, 0, 11.4, .25, 3.2, 'wall_brace', n='wall_green')  # the ramp, folded up
box(6.3, 0, 0, 6.6, .4, 3.5, 'hazard_paint')
box(11.4, 0, 0, 11.7, .4, 3.5, 'hazard_paint')
box(6.3, 0, 3.2, 11.7, .4, 3.5, 'hazard_paint')
for x in (4.2, 9.0, 13.8):
    box(x - .3, 0, 4.7, x + .3, 14, 5.2, 'beam')
for y in (3.5, 10.5):
    for x0, x1 in ((0, .4), (17.6, 18)):
        box(x0, y - .35, 0, x1, y + .35, 4.7, 'beam')
crate('crate1', 3.4, 3.4, 0, 1.6, 1.6, 1.5)
crate('crate2', 3.7, 3.6, 1.5, 1.1, 1.1, 1.0, 4)
crate('crate3', 6.8, 5.8, 0, 1.6, 1.2, 1.3)
crate('crate4', 11.4, 4.4, 0, 1.5, 1.5, 1.5)
crate('crate5', 13.1, 4.6, 0, 1.1, 1.1, 1.0, 4)
crate('crate6', 2.2, 8.6, 0, 1.6, 1.4, 1.4)
crate('crate7', 8.8, 9.4, 0, 1.8, 1.2, 1.2)
crate('crate8', 15.6, 8.6, 0, 1.6, 1.6, 1.5)
crate('crate9', 15.8, 8.8, 1.5, 1.1, 1.1, 1.0, 4)
tube(0.02, 6.2, 3.4, 0.02, 7.8, 3.4, (1, 0, 0), .55, .72, .50, 10, .16)
tube(17.98, 5.4, 3.4, 17.98, 7.0, 3.4, (-1, 0, 0), .55, .72, .50, 10, .16)
tube(12.9, 13.76, 3.2, 14.0, 13.76, 3.2, (0, -1, 0), .75, .26, .12, 7, .14)
glow(9, 2.2, 3.4, .16, .40, .30, 7)
say('health loading 0 1.8 1.45 1 0 0')
say('switch loading load_panel 0 11.4 1.0 .3 12.6 2.0')
box(0, 11.5, 1.05, .16, 12.5, 1.95, 'frame', e='screens_on')
glow(.8, 12, 1.7, .16, .40, .14, 3)
surround('n', 14.8)
gate('load_door', 'n', 14.8, locked=True, far=True)

# ------------------------------------------------------------------ PP2: the hallway
say('\n# --- the hallway')
room('hall', 'slate', 100, 0, 0, 128, 4, 3.6, 'wall_ribs', 'grate_wide', 'wires')
go('hall')
join('loading', 'n', 14.8, 0, 'hall', 's', 103, 0)
ribs(105.2, 126, 5.0, 3.6)
for i in range(4):
    x = 106.8 + i * 5
    tube(x, .02, 2.7, x + 2.4, .02, 2.7, (0, 1, 0), .06, .42, .24, 6, .1)
pipe('x', 100, 128, .35, 3.1, .16, 'galvanized')
# a loose grating, and behind it the way down to the conduits
say('# the way into the conduits')
breakable('grating', 112.0, 3.86, 0, 114.0, 3.96, 2.0, 'grate', 2, 'grate')
glow(113, 3.2, .6, .42, .26, .10, 2.6)
box(127.78, .5, 0, 128, .8, 2.7, 'trim_eye')
box(127.78, 3.2, 0, 128, 3.5, 2.7, 'trim_eye')
box(127.78, .8, 2.4, 128, 3.2, 2.7, 'trim_eye')
gate('first_door', 'e', 2, locked=True)
say('switch hall door_panel 124.6 0 1.0 125.5 .3 1.9')
box(124.7, 0, 1.05, 125.4, .14, 1.8, 'frame', n='readout')
glow(125, .7, 1.7, .16, .40, .14, 2.6)

# ------------------------------------------------------------------ PP3, PP4: service conduits and the electrical bay
say('\n# --- the service conduits')
room('conduit', 'rust', 200, 0, 0, 202.4, 20, 2.3, 'wires', 'grate', 'wires')
go('conduit')
join('hall', 'n', 113, 0, 'conduit', 's', 201.2, 0, 2.0)
pipe('y', 0, 20, 200.2, 1.5, .14, 'galvanized')
pipe('y', 0, 20, 200.2, .5, .16, 'galvanized')
pipe('y', 0, 20, 202.22, 1.9, .13, 'galvanized')
for y in (4, 10, 16):
    glow(201.4, y, 1.9, .34, .20, .08, 4)
say('\n# --- the electrical service bay')
room('electric', 'rust', 300, 0, 0, 309, 8, 3.6, 'wall_shelf', 'diamond', 'wires')
go('electric')
join('conduit', 'n', 201.2, 0, 'electric', 's', 302, 0, 2.0)
for x in (304.4, 306.2):
    box(x, 6.9, 0, x + 1.3, 8, 2.6, 'frame', s='wall_fan', e='slots', w='slots')
box(308.2, 1.0, 0, 309, 4.6, 2.2, 'frame', w='wall_vent')
box(300, 5.2, 0, .9 + 300, 7.2, 1.0, 'shelf')
box(300, 5.2, 1.7, .5 + 300, 7.2, 2.3, 'shelf', e='slots')
say('item electric energy_gun blaster 300.45 6.2 1.02 80 item_blaster')
breakable('map_screen', 303.2, 7.86, 1.2, 304.2, 7.98, 2.0, 'frame', 2, 'frame', s='screen_big')
tube(303.4, 4.0, 3.58, 305.6, 4.0, 3.58, (0, 0, -1), .60, .60, .42, 8, .16)
glow(300.9, 6.2, 2.0, .16, .44, .34, 3.5)
say('health electric 309 6.2 1.45 -1 0 0')

# ------------------------------------------------------------------ PP6: the double door
say('\n# --- between the two doors')
room('lock', 'slate', 400, 0, 0, 409, 7, 3.6, 'wall_green', 'diamond', 'wall_vent')
go('lock')
join('hall', 'e', 2, 0, 'lock', 'w', 3.5, 0)
for x in (402.6, 406.6):
    box(x, 0, 0, x + .5, .35, 3.6, 'beam')
    box(x, 6.65, 0, x + .5, 7, 3.6, 'beam')
# the port: glass before the black outside
box(403.4, 6.97, 1.0, 406.2, 7, 2.5, 'space')
box(403.2, 6.7, .8, 406.4, 7, 1.0, 'frame')
box(403.2, 6.7, 2.5, 406.4, 7, 2.7, 'frame')
box(403.2, 6.7, 1.0, 403.4, 7, 2.5, 'frame')
box(406.2, 6.7, 1.0, 406.4, 7, 2.5, 'frame')
for i in range(2):
    breakable(f'port{i}', 403.4 + 1.4 * i, 6.84, 1.0, 404.8 + 1.4 * i, 6.88, 2.5, 'port_glass', 2, 'port_glass', hard='')
for x in (401.6, 408.0):  # where the gas comes from
    for y0, y1, face in ((0, .1, 'n'), (6.9, 7, 's')):
        box(x - .4, y0, .2, x + .4, y1, .8, 'frame', **{face: 'slots'})
box(408.9, 1.5 - .3, 0, 409, 1.5, 2.7, 'trim_eye')
surround('e', 2.7)
gate('second_door', 'e', 2.7, mat='wall_vent', locked=True)
breakable('override', 408.78, 5.4, 1.2, 409, 6.2, 1.9, 'frame', 1, 'frame', w='readout')
say(f'door lock shield {f(408.6, 5.25, 1.05, 408.66, 6.35, 2.05)} {f(408.6, 6.35)} right hazard_paint')
say('lock shield')
tube(403.6, 3.5, 3.58, 405.4, 3.5, 3.58, (0, 0, -1), .62, .30, .14, 7.5, .16)
glow(404.8, 6.2, 1.8, .10, .20, .34, 3.5)
glow(408.2, 5.8, 2.3, .50, .12, .06, 3)

# ------------------------------------------------------------------ PP7: the cells
say('\n# --- the cells')
room('cells', 'slate', 500, 0, 0, 526, 9, 4, 'wall_brace', 'floor_plate', 'wall_vent')
go('cells')
join('lock', 'e', 2.7, 0, 'cells', 'w', 4.5, 0)


def bars(x0, x1, y, leave=()):
    x = x0
    while x < x1:
        if not any(a < x < b for a, b in leave):
            box(x - .025, y - .025, 0, x + .025, y + .025, 2.8, 'cell_bar')
        x += .30
    box(x0, y - .06, 2.8, x1, y + .06, 3.0, 'frame')


for y0, y1, face in ((0, 2.9, 2.9), (6.1, 9, 6.1)):
    for x in (503.0, 510.0, 517.0, 524.0):
        box(x - .15, y0, 0, x + .15, y1, 4, 'wall_vent')
    box(502.85, face - .1, 3.0, 524.15, face + .1, 4, 'wall_vent')
bars(503.3, 509.9, 2.9, [(505.4, 506.95)])
say(f'door cells cell_a {f(505.5, 2.86, .005, 506.85, 2.94, 2.79)} {f(505.5, 2.86)} right grate_wide')
say('lock cell_a')
bars(510.3, 516.9, 2.9)
bars(517.3, 523.9, 2.9, [(519.4, 521.0)])  # two bars are gone from the last one
box(519.5, 2.6, 0, 519.56, 2.66, .7, 'frame')
bars(503.3, 509.9, 6.1)
bars(510.3, 516.9, 6.1)
bars(517.3, 523.9, 6.1)
for x, y in ((504.0, .5), (511.0, .5), (504.0, 7.7), (511.0, 7.7), (518.0, 7.7)):  # bunks
    box(x, y, .42, x + 1.9, y + .8, .5, 'shelf')
    for u in (x + .1, x + 1.75):
        box(u, y + .1, 0, u + .06, y + .7, .42, 'frame')
say('body cells 512.6 7.0 .01 130 mechanic')
say('body cells 513.4 1.6 .01 -40 guard')
say('person cells keeper 523.4 4.4 0 185 keeper_away waits thing')
say('person cells mary 519.6 7.3 0 -110 mary')
say('person cells man_a 505.0 1.6 0 80 mechanic')
say('person cells man_b 508.0 1.4 0 110 mechanic')
breakable('controls', 525.8, 4.0, 1.1, 526, 5.0, 1.9, 'frame', 2, 'frame', w='screens_on')
glow(525.3, 4.5, 2.1, .18, .42, .14, 3)
for x in (506.5, 513.5, 520.5):
    tube(x - .8, 4.5, 3.98, x + .8, 4.5, 3.98, (0, 0, -1), .58, .24, .12, 7, .16)
for x, y in ((506.5, .1), (520.5, 8.9), (513.5, 8.9), (520.5, .1)):
    glow(x, 1.2 if y < 1 else 7.8, 2.8, .12, .24, .22, 4.5)
# the hidden panel, in the last cell on the right
breakable('hidden_panel', 521.0, .04, 0, 523.4, .12, 2.4, 'wall_brace', 3, 'wall_brace')

# ------------------------------------------------------------------ PP8: the back way, and stairs up
say('\n# --- the back way and the stairs')
room('back', 'rust', 600, 0, 0, 605, 14, 6.4, 'wall_ribs', 'grate_wide', 'wires')
go('back')
join('cells', 's', 522.2, 0, 'back', 'n', 602.5, 0)
box(600, 0, 0, 605, 4.4, 2.8, 'wall_vent', t='grate_wide')
flight(602.5, 4.4, 2.8, 'n', 6, .4, .8, 5, 'grate', .12)
glow(602.5, 11.5, 2.4, .46, .24, .10, 6)
tube(600.02, 2.2, 5.6, 600.02, 3.4, 5.6, (1, 0, 0), .40, .52, .42, 8, .14)
say('health back 605 2.4 4.25 -1 0 0')
pipe('y', 0, 14, 604.7, 5.8, .2, 'galvanized')

# ------------------------------------------------------------------ PP10: the hallway to the bridge
say('\n# --- the hallway to the bridge')
room('upper', 'slate', 700, 0, 0, 732, 7, 4.4, 'wall_plate', 'floor_plate', 'wall_vent')
go('upper')
join('back', 'w', 1.6, 2.8, 'upper', 'w', 3.5, 0)
ribs(704.0, 731, 5.4, 4.4, .55, (.30, .44, .40))
for i in range(5):
    x = 705.6 + i * 5.4
    if x + 3 < 732:
        for y, side in ((.02, 1), (6.98, -1)):
            tube(x, y, 2.8, x + 3.0, y, 2.8, (0, side, 0), .06, .34, .30, 6.5, .1)
crate('stack1', 708.0, 4.4, 0, 1.2, 1.3, 1.2, 7)
crate('stack2', 713.4, 1.2, 0, 1.2, 1.3, 1.2, 7)
crate('stack3', 719.0, 4.6, 0, 1.2, 1.3, 1.2, 7)
say('health upper 706.9 0 1.5 0 1 0')

# ------------------------------------------------------------------ PP11: the bridge
say('\n# --- the bridge')
room('bridge', 'slate', 800, 0, 0, 818, 14, 6, 'wall_green', 'floor_plate', 'wall_vent')
go('bridge')
join('upper', 'e', 3.5, 0, 'bridge', 'w', 7, 0)
surround('w', 7)
gate('bridge_door', 'w', 7, mat='wall_brace')
# the front, open to space
box(817.9, 1.4, 1.2, 818, 12.6, 4.9, 'space')
for y in (1.1, 3.95, 6.85, 9.75, 12.6):
    box(817.5, y, 1.0, 818, y + .3, 5.1, 'beam')
box(817.5, 1.1, .9, 818, 12.9, 1.2, 'frame')
box(817.5, 1.1, 4.9, 818, 12.9, 5.2, 'frame')
for i, (y0, y1, pic) in enumerate(((1.6, 4.4, 'screens_on'), (5.6, 8.4, 'screen_big'), (9.6, 12.4, 'screens'))):
    box(814.6, y0, 0, 815.6, y1, .95, 'wall_shelf', t='frame')
    breakable(f'console{i}', 815.0, y0 + .2, .95, 815.3, y1 - .2, 1.6, 'frame', 2, 'frame', w=pic)
    glow(814.2, (y0 + y1) / 2, 1.5, .10, .34, .26, 3.6)
for y in (3.0, 11.0):
    pillar(808.5, y, 0, 6, .5, 'beam', 8)
    pillar(808.5, y, 0, .4, .8, 'frame', 8)
box(809.6, 6.2, 0, 811.2, 7.8, .5, 'wall_shelf')
box(809.9, 6.5, .5, 810.9, 7.5, .62, 'shelf')
box(809.7, 6.4, .62, 809.95, 7.6, 1.9, 'wall_vent')
say('switch bridge seal 800 9.0 1.0 .3 10.0 1.9'.replace(' .3 10.0', ' 800.3 10.0'))
box(800, 9.05, 1.05, 800.14, 9.95, 1.85, 'frame', e='readout')
glow(800.8, 9.5, 1.8, .16, .40, .14, 3)
tube(805.0, 7, 5.98, 807.4, 7, 5.98, (0, 0, -1), .55, .62, .52, 11, .18)
glow(816.6, 7, 3.0, .10, .16, .34, 8)
# ------------------------------------------------------------------ where he wakes, for a moment
say('\n# --- the table')
room('table', 'slate', 900, 0, 0, 908, 7, 3.8, 'wall_vent', 'floor_plate', 'wall_vent')
go('table')
box(903.0, 2.62, .74, 905.1, 3.38, .84, 'shelf')
box(903.8, 2.8, 0, 904.3, 3.2, .74, 'frame')
box(903.5, 4.35, .74, 905.5, 5.15, .84, 'shelf')
box(904.2, 4.55, 0, 904.7, 4.95, .74, 'frame')
prop('limbs', 904.5, 4.75, .84, 180)
tube(903.6, 3.0, 3.74, 904.9, 3.0, 3.74, (0, 0, -1), 1.5, 1.62, 1.6, 9, .3)
glow(904.0, 3.0, 1.25, .34, .36, .36, 1.6)
glow(904.6, 4.75, 2.6, .75, .80, .80, 3.4)
say('person table grey_a 903.9 3.50 0 -80 grey')
say('person table grey_b 904.12 2.46 0 98 grey')
say('person table saw 904.35 3.0 2.95 0 saw thing')
say('person bridge friend_a 801.6 6.4 0 0 mechanic waits')
say('person bridge friend_b 801.6 7.6 0 0 mechanic waits')

# ------------------------------------------------------------------ what happens
say('\n# --- what happens')
for g, waits in (('load_pack', 0), ('load_beast', 1), ('hall_beasts', 1), ('hall_guards', 0), ('bay', 0), ('alarm', 1), ('near_bridge', 1), ('last_pack', 1), ('swarm', 1)):
    say(f'group {g}' + (' waits' if waits else ''))
for r, x, y, yaw, pack in (('loading', 12.6, 11.4, -100, 'load_pack'), ('hall', 121.0, 1.4, 180, 'hall_guards'), ('hall', 123.2, 2.7, 180, 'hall_guards'),
                           ('electric', 306.2, 3.6, 150, 'bay'), ('cells', 514.0, 4.0, 180, 'alarm'), ('cells', 520.0, 5.0, 180, 'alarm'),
                           ('upper', 720.4, 2.4, 180, 'near_bridge'), ('upper', 722.4, 5.0, 180, 'near_bridge'), ('upper', 729.0, 3.4, 180, 'last_pack'),
                           ('bridge', 802.0, 5.2, 0, 'swarm'), ('bridge', 802.0, 8.8, 0, 'swarm'), ('bridge', 803.2, 7.0, 0, 'swarm'),
                           ('bridge', 802.2, 3.4, 30, 'swarm'), ('bridge', 802.2, 10.8, -30, 'swarm')):
    say(f'guard {r} {f(x, y, 0, yaw)} {pack}')
for r, x, y, yaw, pack in (('loading', 16.6, 11.6, 200, 'load_beast'), ('hall', 109.0, 2.2, 180, 'hall_beasts'), ('hall', 117.5, 2.0, 180, 'hall_beasts'),
                           ('upper', 726.0, 2.0, 180, 'last_pack')):
    say(f'beast {r} {f(x, y, 0, yaw)} {pack}')
say('trigger hall_in hall 101.2 .8 0 104.8 4 3')
say('trigger behind_grating conduit 200 1.5 0 202.4 4 2.2')
say('trigger bay_in electric 300.4 .6 0 304 3 3')
say('trigger lock_in lock 401.6 .4 0 406 6.6 3')
say('trigger cells_in cells 501.2 3 0 503 6 3')
say('trigger by_mary cells 517.6 3 0 522 6 3')
say('trigger upper_in upper 703 0 0 706 7 3')
say('trigger halfway upper 711.5 0 0 714.5 7 3')
say('trigger at_bridge upper 727 0 0 732 7 3')
say('trigger bridge_in bridge 802.8 4 0 806 10 3')
say('switch electric use_map 303.2 7.86 1.2 304.2 7.98 2 again quiet')
say('switch bridge use_bridge 814.9 1.8 .9 815.3 12.2 1.7 again quiet')
say("""on start camera loading 4.6 10.6 5.6 1.1 at talon 9.7 4.5 1.5 at talon
on start after .8 inside
on inside speak ship_start talon rec=TBSameShit01 The ramp's shut. Only way now is through the ship.
on dead load_pack bring load_beast
on dead load_beast unless load_panel speak ship_panel talon That panel has to work the door. Please don't need a card.
on load_panel open load_door
on load_panel speak ship_open talon There we go.
on hall_in bring hall_beasts
on dead hall_guards speak ship_doors talon Two doors, one after the other. Paranoid, aren't they?
on behind_grating speak ship_pipes talon Pipes and cables. Light years from home, and somebody still used duct tape.
on energy_gun speak ship_plan talon Full charge. And a floor plan. Two doors, a window, and cells behind it.
on door_panel open first_door
on door_panel speak ship_first talon First door's open.
on lock_in shut first_door
on lock_in lock first_door
on lock_in after 1.2 gas_comes
on gas_comes gas lock fills
on gas_comes speak ship_gas talon Gas! The window. Shoot out the window!
on broken port0 port_gone
on broken port1 port_gone""".replace('on broken port0 port_gone\non broken port1 port_gone', '\n'.join(
    f"""on broken port{i} gas lock clears
on broken port{i} open shield
on broken port{i} speak ship_air talon Air's clearing. And that shutter let go. Whatever's behind it holds the door.
on bounced port{i} speak ship_bounce talon Bounces right off! The old Colt, then!""" for i in range(2))))
say("""on broken override open second_door
on broken override speak ship_second talon Second door. And now the whole ship knows I'm here. Hi, everybody.
on cells_in camera cells 3.4 514.6 5.5 1.7 519.6 4.4 1.25 515.4 5.3 1.6 521.6 5.4 1.3
on cells_in place keeper 519.6 4.4 0 180
on cells_in after 1.0 it_sees
on it_sees glide keeper 525.0 8.0 0 2.1
on cells_in after 3.3 alarm_now
on alarm_now gone keeper
on alarm_now bring alarm
on use_map unless map_screen aside ship_map talon You are here. Yeah. Thanks.
on use_bridge unless seal aside ship_wheel talon No wheel. No pedals. No cup holder.
on dead alarm unless by_mary speak ship_people talon There are people in here.
on by_mary stand cells 518.4 4.1 0 65
on by_mary camera cells 6.2 518.95 4.9 1.55 at mary 519.25 5.7 1.5 at mary
on by_mary speak ship_mary mary Talon! The bars are bent, but I can't get through. Get the others out. Go!
on by_mary after 6 answer
on answer camera cells 3.0 519.95 6.7 1.5 at talon
on answer speak ship_answer talon I'm coming back for you.
on broken controls open cell_a
on broken controls speak ship_controls talon rec=TBInterface01 Let's see what this one opens.
on broken controls after 2.4 men_leave
on men_leave run man_a 506.2 2.2 0
on men_leave run man_b 506.6 1.2 0
on men_leave camera cells 3.4 503.6 5.5 1.7 506.0 2.4 1.0 503.9 5.2 1.6 506.4 3.8 1.2
on men_leave speak ship_run talon rec=TBGoNowShort01 Go! Run!
on men_leave after 1.4 step
on step run man_a 506.2 4.6 0
on step run man_b 506.3 3.7 0
on men_leave after 1.5 bus_guy
on bus_guy speak ship_bus ray You're the bus guy.
on men_leave after 2.6 bus_guy2
on bus_guy2 speak ship_bus2 talon Yeah. I'm the bus guy.
on men_leave after 7 hint
on hint unless hidden_panel speak ship_hint talon The last cell, where the bars are gone. There's something behind that wall.
on hint after 1 follow
on follow run man_a 518.4 4.4 0
on follow run man_b 516.8 4.0 0
on broken hidden_panel speak ship_stairs talon Stairs. The bridge has to be up there.
on broken hidden_panel after 6 ahead
on ahead gone man_a
on ahead gone man_b
on upper_in bring near_bridge
on halfway bring last_pack
on dead last_pack speak ship_bridge talon The bridge. Right behind that door.
on at_bridge open bridge_door
on bridge_in run friend_a 813.6 5.4 0
on bridge_in run friend_b 813.6 10.2 0
on bridge_in camera bridge 4.6 803.0 1.4 3.4 813.0 7.4 1.8 805.6 1.6 2.9 815.0 7.4 2.0
on bridge_in speak ship_shut talon This is it. That panel by the door has to shut it.
on seal shut bridge_door
on seal lock bridge_door
on seal speak ship_steer talon That'll hold them. Okay. Where's the clutch on this thing?
on seal after 4.4 sky
on sky speak ship_sky thomas That's not a ship. That's a sky.
on seal after 9 noise
on noise speak ship_noise talon Something's at the door.
on noise after 3 burst
on burst camera bridge 2.6 809.4 11.4 1.3 801.0 7.0 1.5 808.8 11.0 1.4 801.0 7.0 1.5
on burst blast bridge 801.0 7 1.2 3
on burst open bridge_door
on burst after 0.3 swarm_in
on swarm_in bring swarm
on swarm_in after 1.6 hit_a
on hit_a fall friend_a
on swarm_in after 2.4 hit_b
on hit_b fall friend_b
on swarm_in spare
on swarm_in after 16 taken_alive
on beaten after .01 captured
on taken_alive unless beaten after .01 captured
on captured camera bridge 12 809.6 12.4 4.6 at talon 808.8 11.2 3.0 at talon
on captured after 1.5 last_words
on last_words speak ship_end grandfather rec=GrandF_Naago01 My brave son. Do not let them make you their prey.
on captured after 7 night
on night dark
on night after 3.2 table_top
on table_top gone friend_a
on table_top camera table 6.2 904.0 3.0 1.12 904.25 3.02 3.4 904.0 3.0 1.12 904.2 3.05 3.4
on table_top wake
on table_top glide saw 904.35 3.0 1.75 5.4
on table_top after 2.0 untie
on untie speak ship_untie talon rec=TBEnoughGames02 Get off me. Untie me!
on table_top after 5.2 cut
on cut dark
on cut sound swing table 904 3 1.5
on cut after 3.4 quiet
on quiet gone grey_a
on quiet gone grey_b
on quiet gone saw
on quiet camera table 6.4 904.0 3.0 1.16 904.6 3.4 3.4 904.1 3.2 1.62 904.45 4.7 .86
on quiet wake
on quiet after 5.0 scream
on scream sound death table 904 3 1.2
on quiet after 6.0 black
on black dark
on black after 2.6 the_end
on the_end text The end of Chapter 2. Chapter 3 is still to be built.""")
say(f'spawn loading {f(9.0, 1.6, 1.7, 90)}')
write('trocaran_shuttle')
