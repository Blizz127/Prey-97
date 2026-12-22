#!/usr/bin/env python3
"""Writes game/maps/missile_base.p98map, the third level: the Nike missile base.

    python3 game/maps/src/missile_base.py [output file]

[reconstructed] The gameflow paper of 14 July 1998 has level CH1L3 as a list of places only: the
Chevy truck, outside the base, the missile silo, the human or old section, the old alien section
and the new alien section, then outside to the canyon. That order is followed. No plan, enemy or
event was written down, so all of those are ours. The walls, floors and screens are pictures of
1997-98 ([Textures] in docs/EVIDENCE.md).
"""
import math
import random

import p98build
from p98build import *

say('# Written by game/maps/src/missile_base.py. Change that, not this.')
say('# [reconstructed] Chapter 1: the missile base. Order of places after the 1998 gameflow, the rest ours.')
say('version 1')
materials(VEHICLES)
materials('''desert - 3 3 1 dirt .72 .48 .32
cliff - 3.5 3.5 1 rock .86 .50 .34
asphalt - 2.4 2.4 1 dirt .30 .275 .245
rock_near - 1.9 1.9 1 rock .60 .40 .30
concrete - 3 3 1 plaster .50 .50 .47
block_wall - 2.4 2.4 1 stone .60 .60 .56
block_dark - 2.4 2.4 1 stone .40 .40 .38
check_floor - 1.6 1.6 1 checker .80 .78 .72
steel_wall - 1.6 1.6 1 corrugated .46 .46 .42
hazard_paint - 1 1 1 hazard 1 1 1
frame - 1 .5 1 metal .40 .41 .44
beam bracednot2sah.bmp 1.2 2.4 1.2 metal .36 .32 .28
shelf - 1 1 1 metal .42 .43 .46
white_trim - 1 1 1 plaster .85 .83 .78
dark_wood - 1.2 .8 1 wood .46 .25 .14
missile_skin - 2.4 2.4 1 plaster .80 .80 .76
missile_band - 1 1 1 plaster .60 .12 .10
galvanized pipe_galvanizedsah.BMP 1 1 .8 metal .62 .60 .58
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
grown_wall - 3.4 3.4 1 organic .46 .42 .34
grown_dark - 2.4 2.4 1 organic .30 .32 .26
drum_paint - 0 0 1 metal .56 .44 .10
red_boards - 1.2 .6 1 planks .52 .24 .19
door_steel - 0 0 1 metal .38 .40 .42
hull - 3 3 1 panel .42 .44 .50''')
say('unarmed')


# Set by measuring pictures of each room against the screenshots of 1997, whose darker rooms have
# an average brightness of 28 to 45 out of 255: (light, reach)
GAIN = {'stairs': (1.0, 1), 'control': (1.35, 1.1), 'silo': (1.15, 1.6), 'tunnel': (1.9, 1.15), 'old_alien': (2.6, 1.6),
        'new_alien': (1.7, 1.1), 'way_out': (2.2, 1.2)}


def tube(name, x0, y0, z0, x1, y1, z1, facing, r, g, b, radius, wide=.12):
    k, far = GAIN.get(name, (1, 1))
    r, g, b, radius = r * k, g * k, b * k, radius * far
    say(f'strip {name} {f(x0, y0, z0, x1, y1, z1)}  {f(*facing)}  {f(wide)}  {f(r, g, b)}  {f(radius)}')


def go(name, floor):
    set_room(name, floor)


def glow(x, y, z, r, g, b, radius):
    k, far = GAIN.get(p98build.R, (1, 1))
    light(x, y, z, r * k, g * k, b * k, radius * far)


# ------------------------------------------------------------------ outside
say('\n# --- outside the base')
room('outside', 'slate', 0, 0, 0, 46, 36, 15, 'none', 'desert', 'none')
say('sky outside  .010 .014 .040  .15 .10 .10  .13 .11 .15  .78 .84 1.20')
go('outside', 0)
box(0, 9, 0, 30, 14.5, .02, 'asphalt')
box(24, 14.5, 0, 30, 30, .02, 'asphalt')
pickup(3.0, 11.8)
# the fence, its gate lies flat
for x in (6, 9, 12, 15, 18, 21, 24, 30, 33, 36, 39, 42):
    box(x - .04, 17.96, 0, x + .04, 18.04, 2.6, 'frame')
for a, b in ((4, 24), (30, 42)):
    for z in (.9, 1.7, 2.5):
        box(a, 17.98, z, b, 18.02, z + .04, 'frame')
box(4, 17.985, .1, 24, 18.0, .92, 'steel_wall')
box(30, 17.985, .1, 42, 18.0, .92, 'steel_wall')
box(24.4, 18.6, .02, 27.6, 21.0, .08, 'steel_wall')
# guard hut
wall('x', 14.9, 15.05, 19.6, 22.6, 0, 2.6, 'concrete', 'concrete', [(20.3, 21.9, 1.1, 2.0)], 'frame')
wall('x', 17.35, 17.5, 19.6, 22.6, 0, 2.6, 'concrete', 'concrete', [], 'frame')
wall('y', 19.6, 19.75, 15.05, 17.35, 0, 2.6, 'concrete', 'concrete', [], 'frame')
wall('y', 22.45, 22.6, 15.05, 17.35, 0, 2.6, 'concrete', 'concrete', [(15.7, 16.65, 0, 2.1)], 'frame')
box(19.4, 14.7, 2.6, 22.8, 17.7, 2.75, 'concrete')
breakable('hut_desk', 19.8, 15.1, .75, 22.0, 15.7, .82, 'shelf', 2, 'shelf')
breakable('hut_screen', 20.6, 15.15, .82, 21.3, 15.55, 1.3, 'frame', 1, 'frame', n='screens')
say('body outside 21.4 16.6 .01 170')
say('health outside 22.25 14.9 1.45 0 -1 0')
glow(22.25, 14.2, 2.2, .22, .34, .30, 3)
glow(21.1, 16.2, 2.3, .45, .40, .28, 4)
# the bunker: a slope of concrete with the way in
box(17, 31.2, 0, 26.8, 36, 5.2, 'block_dark')
box(29.2, 31.2, 0, 38, 36, 5.2, 'block_dark')
box(26.8, 31.2, 2.4, 29.2, 36, 5.2, 'block_dark')
box(16.6, 30.8, 5.2, 38.4, 36, 5.6, 'concrete')
for a in (26.62, 29.2):
    box(a, 31.12, 0, a + .18, 31.2, 2.6, 'hazard_paint')
box(26.62, 31.12, 2.4, 29.38, 31.2, 2.6, 'hazard_paint')
tube('outside', 27.2, 31.16, 2.95, 28.8, 31.16, 2.95, (0, -1, 0), .80, .95, .70, 9, .16)
for x in (18.5, 36.5):
    box(x - .1, 27.9, 0, x + .1, 28.1, 6.5, 'frame')
    tube('outside', x - .5, 28.0, 6.5 - .02, x + .5, 28.0, 6.5 - .02, (0, 0, -1), 1.3, 1.25, 1.0, 13, .2)
    box(x - .6, 27.85, 6.5, x + .6, 28.15, 6.6, 'frame')
for i, (x, y) in enumerate(((32.5, 29.6), (33.2, 29.9), (22.8, 30.2))):
    drum(f'drum_out{i}', x, y, 0, 4 if i == 0 else 0)
breakable('crate_out1', 34.6, 26.0, 0, 35.8, 27.2, 1.1, 'red_boards', 4, 'red_boards')
breakable('crate_out2', 34.8, 24.7, 0, 35.8, 25.7, .9, 'red_boards', 4, 'red_boards')
cliffs(46, 36, 31, (5, 11), gaps=(('e', 8, 15.5), ('s', 15, 40)))

# ------------------------------------------------------------------ stairs down
say('\n# --- the stairs down')
room('stairs', 'slate', 100, 0, -4.4, 103, 15, 3, 'block_wall', 'block_dark', 'concrete')
go('stairs', -4.4)
join('outside', 'n', 28, 0, 'stairs', 's', 101.5, 0)
box(100, 0, -.2, 103, 2, 0, 'diamond')
flight(101.5, 2, 0, 'n', 10, .4, .9, 3, 'concrete', .4)
pipe('y', 0, 15, 100.25, 2.3, .12, 'galvanized')
pipe('y', 0, 15, 100.25, 1.95, .08, 'galvanized')
tube('stairs', 102.96, 3.5, 1.6, 102.96, 5.0, 1.6, (-1, 0, 0), .55, .60, .48, 7)
tube('stairs', 102.96, 11.4, -1.6, 102.96, 12.9, -1.6, (-1, 0, 0), .85, .16, .10, 7)

# ------------------------------------------------------------------ control room
say('\n# --- the control room')
room('control', 'slate', 200, 0, 0, 215, 11, 3.6, 'block_wall', 'check_floor', 'concrete')
go('control', 0)
join('stairs', 'n', 101.5, -4.4, 'control', 's', 203, 0)
box(200, 0, 0, 200.02, 11, 1.1, 'steel_wall')
box(214.98, 0, 0, 215, 11, 1.1, 'steel_wall')
for i in range(4):  # consoles along the east half
    x = 206.4 + i * 1.75
    breakable(f'console{i}', x, 8.9, 0, x + 1.7, 9.6, .95, 'shelf', 4, 'shelf', s='slots', t='readout')
    breakable(f'monitor{i}', x + .1, 9.15, .95, x + 1.6, 9.65, 1.7, 'frame', 1, 'frame', s='screens' if i != 1 else 'screens_on')
breakable('wall_screen', 208.0, 10.86, 1.75, 211.4, 10.98, 3.3, 'frame', 3, 'frame', s='screen_big')
for i in range(3):
    breakable(f'rack{i}', 214.2, 2.0 + i * 1.3, 0, 214.96, 3.2 + i * 1.3, 2.3, 'frame', 5, 'frame', w='wires')
table('chart_table', 204.6, 3.4, 207.0, 4.9, .8, .08, 'shelf')
say('body control 209.6 6.6 .01 35')
say('body control 212.4 4.2 .01 200')
# the switch for the silo door
box(205.0, 10.9, 1.05, 205.5, 11, 1.65, 'hazard_paint')
box(205.12, 10.84, 1.15, 205.38, 10.9, 1.55, 'missile_band')
say('switch control power 204.9 10.6 1.0 205.6 11 1.8')
say('health control 200.0 5.5 1.45 1 0 0')
tube('control', 203.2, 5.5, 3.58, 204.8, 5.5, 3.58, (0, 0, -1), .50, .60, .56, 7, .2)
tube('control', 209.4, 5.0, 3.58, 211.0, 5.0, 3.58, (0, 0, -1), .34, .42, .40, 7, .2)
glow(209.6, 8.2, 1.6, .16, .26, .20, 3.5)
box(201.6, 10.7, 0, 201.8, 11, 2.6, 'hazard_paint')
box(204.2, 10.7, 0, 204.4, 11, 2.6, 'hazard_paint')
box(201.6, 10.7, 2.4, 204.4, 11, 2.7, 'hazard_paint')
say('door control silo_door 201.8 10.78 .005 204.2 10.86 2.395 201.8 10.78 right door_steel')
say('lock silo_door')

# ------------------------------------------------------------------ the silo
say('\n# --- the silo')
room('silo', 'slate', 300, 0, 0, 320, 20, 27, 'block_wall', 'diamond', 'concrete')
go('silo', 0)
join('control', 'n', 203, 0, 'silo', 's', 310, 12)
# corners cut off
for cx, cy, sx, sy in ((300, 0, 1, 1), (320, 0, -1, 1), (320, 20, -1, -1), (300, 20, 1, -1)):
    n = (round(sx * math.sqrt(.5), 6), round(sy * math.sqrt(.5), 6), 0)
    brush([(n, n[0] * (cx + sx * 4) + n[1] * cy, 'block_wall'), ((-sx, 0, 0), -sx * cx, 'block_wall'), ((0, -sy, 0), -sy * cy, 'block_wall'),
           ((0, 0, 1), 27, 'concrete'), ((0, 0, -1), 0, 'concrete')])
# the missile
MX, MY = 310, 10.6
pillar(MX, MY, .9, 15.5, 1.35, 'missile_skin', 10)
pillar(MX, MY, 15.5, 16.0, 1.38, 'missile_band', 10)
pillar(MX, MY, 16.0, 20.2, 1.35, 'missile_skin', 10, taper=1.2)
pillar(MX, MY, 5.6, 6.0, 1.38, 'missile_band', 10)
pillar(MX, MY, 0, .9, 1.0, 'beam', 10)
for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
    a, b = sorted((MX + dx * 1.3, MX + dx * 2.3 + (.06 if dx == 0 else 0)))
    c, d = sorted((MY + dy * 1.3, MY + dy * 2.3 + (.06 if dy == 0 else 0)))
    box(a if dx else MX - .06, c if dy else MY - .06, .7, b if dx else MX + .06, d if dy else MY + .06, 3.2, 'missile_band')
# landing at the door, then stairs around the wall: south, east, north, west
box(306.5, 0, 11.8, 313.6, 2.2, 12, 'grate_wide')


def rail(x0, y0, x1, y1, z):
    if abs(x1 - x0) > abs(y1 - y0):
        box(min(x0, x1), y0 - .03, z + .95, max(x0, x1), y0 + .03, z + 1.0, 'frame')
        for x in (x0, (x0 + x1) / 2, x1):
            box(x - .03, y0 - .03, z - .1, x + .03, y0 + .03, z + .95, 'frame')
    else:
        box(x0 - .03, min(y0, y1), z + .95, x0 + .03, max(y0, y1), z + 1.0, 'frame')
        for y in (y0, (y0 + y1) / 2, y1):
            box(x0 - .03, y - .03, z - .1, x0 + .03, y + .03, z + .95, 'frame')


rail(306.5, 2.2, 313.6, 2.2, 12)
box(306.4, 0, 12, 306.5, 2.2, 13.0, 'frame')
# 12 -> 9.6 eastwards is short of room, so: down the east wall
box(313.6, 0, 11.8, 316.2, 4.2, 12, 'grate_wide')
box(316.2, 1.6, 11.8, 318.4, 4.2, 12, 'grate_wide')
box(317.6, 3.2, 11.8, 320, 5.0, 12, 'grate_wide')
rail(313.6, 4.2, 317.6, 4.2, 12)
flight(318.8, 5.0, 12, 'n', 10, .4, .95, 2.2, 'grate', .12)
rail(317.66, 5.0, 317.66, 5.1, 12)
box(316.0, 14.5, 7.8, 320, 20, 8, 'grate_wide')
box(312.5, 16.4, 7.8, 316.0, 20, 8, 'grate_wide')
rail(312.6, 16.4, 316.0, 16.4, 8)
rail(316.0, 14.5, 316.0, 16.4, 8)
flight(312.5, 18.6, 8, 'w', 10, .4, .85, 2.2, 'grate', .12)
box(300, 14.5, 3.8, 304.0, 20, 4, 'grate_wide')
rail(304.0, 14.5, 304.0, 17.4, 4)
flight(301.2, 14.5, 4, 's', 9, .4, .95, 2.2, 'grate', .12)
for z in (4, 8, 12):  # beams under the platforms
    pass
for z in (3.2, 9.8, 16.4, 22.6):
    pipe('y', 4, 16, 319.6, z, .16, 'galvanized')
    pipe('x', 304, 316, .3, z + .6, .16, 'galvanized')
tube('silo', 309.0, .06, 14.9, 311.0, .06, 14.9, (0, 1, 0), .70, .16, .10, 9, .14)
tube('silo', 319.94, 9.0, 11.6, 319.94, 11.0, 11.6, (-1, 0, 0), .55, .66, .60, 10, .14)
tube('silo', 309.0, 19.94, 7.9 + 2.2, 311.0, 19.94, 7.9 + 2.2, (0, -1, 0), .50, .60, .55, 10, .14)
tube('silo', 300.06, 9.0, 4.6, 300.06, 11.0, 4.6, (1, 0, 0), .50, .60, .55, 10, .14)
tube('silo', 305.6, .06, 2.2, 307.4, .06, 2.2, (0, 1, 0), .85, .55, .20, 9, .14)
glow(310, 10.6, 25.2, .30, .34, .42, 14)
for i, (x, y) in enumerate(((316.8, 3.6), (316.2, 4.2), (305.2, 16.6), (315.4, 16.0))):
    drum(f'drum_silo{i}', x, y, 0, 4.5 if i in (1, 2) else 0)
breakable('crate_silo1', 304.6, 3.6, 0, 305.8, 4.8, 1.1, 'red_boards', 4, 'red_boards')
breakable('crate_silo2', 313.0, 16.9, 0, 314.2, 18.1, 1.1, 'red_boards', 4, 'red_boards')
say('health silo 311.5 19.98 1.45 0 -1 0')

# ------------------------------------------------------------------ pipe tunnel
say('\n# --- the tunnel with the pipes')
room('tunnel', 'slate', 400, 0, 0, 404, 26, 3.2, 'block_wall', 'grate_wide', 'concrete')
go('tunnel', 0)
join('silo', 'n', 307.5, 0, 'tunnel', 's', 402, 0)
pipe('y', 0, 26, 400.5, 2.7, .3, 'galvanized')
pipe('y', 0, 26, 403.55, 2.55, .22, 'galvanized')
pipe('y', 0, 26, 403.6, .45, .26, 'galvanized')
for y in range(2, 26, 4):
    box(400, y, 0, 400.12, y + .3, 3.2, 'beam')
    box(403.88, y, 0, 404, y + .3, 3.2, 'beam')
    box(400, y, 3.05, 404, y + .3, 3.2, 'beam')
tube('tunnel', 402.0, 6.4, 3.18, 402.0, 7.6, 3.18, (0, 0, -1), .55, .40, .18, 6.5, .12)
tube('tunnel', 402.0, 16.4, 3.18, 402.0, 17.6, 3.18, (0, 0, -1), .40, .29, .13, 6.5, .12)
# a wall was put up here in a hurry; the drums in front of it are full
for i in range(4):
    for j in range(3):
        breakable(f'weak{i}{j}', 400 + i, 23.4, j * 3.2 / 3, 401 + i, 23.8, (j + 1) * 3.2 / 3, 'block_dark', 12, 'block_dark')
for i, (x, y) in enumerate(((401.4, 22.9), (402.1, 23.0), (402.8, 22.8))):
    drum(f'drum_wall{i}', x, y, 0, 5)
box(400.2, 21.0, .001, 403.8, 21.3, .012, 'hazard_paint')

# ------------------------------------------------------------------ the old alien section
say('\n# --- the old alien section')
room('old_alien', 'rust', 500, 0, 0, 520, 18, 8, 'wall_mural', 'floor_plate', 'grown_wall')
go('old_alien', 0)
join('tunnel', 'n', 402, 0, 'old_alien', 's', 504, 0)
random.seed(5)
for x, y, lx, ly in ((503.2, 5.2, .9, .4), (516.4, 4.4, -.8, .6), (503.6, 13.4, .7, -.8), (516.0, 13.6, -.9, -.6), (510.0, 15.6, 0, -.7)):
    pillar(x, y, 0, 8, .85, 'grown_dark', 7, (lx, ly), .25)
    pillar(x, y, 0, .7, 1.25, 'grown_dark', 7, (0, 0), .45)
for x0, x1, y0, y1 in ((500, 520, 0, .12), (500, 520, 17.88, 18), (500, .12 + 500, .12, 17.88), (519.88, 520, .12, 17.88)):
    if y0 == 0:
        box(505.2, y0, 0, x1, y1, 1.4, 'wall_brace')
        box(x0, y0, 0, 502.8, y1, 1.4, 'wall_brace')
    elif x0 == 519.88:
        box(x0, y0, 0, x1, 7.8, 1.4, 'wall_brace')
        box(x0, 10.2, 0, x1, y1, 1.4, 'wall_brace')
    else:
        box(x0, y0, 0, x1, y1, 1.4, 'wall_brace')
# an altar in the middle, with what lies on it
pillar(510, 9, 0, .35, 2.6, 'floor_plate', 8)
pillar(510, 9, .35, .7, 1.8, 'floor_plate', 8)
pillar(510, 9, .7, 1.35, .42, 'grown_dark', 8)
say(f'item old_alien energy_gun blaster 510 9 1.36 30 item_blaster')
# somebody was here in 1962, and did not come back
prop('jacket', 500.13, 3.4, 2.0, 0)
box(500.13, 4.3, 0, 501.1, 5.1, .82, 'red_boards')
box(500.35, 4.5, .82, 500.75, 4.8, .86, 'wall_brace', t='slots')
glow(501.6, 3.6, 2.3, .34, .30, .22, 3.2)
glow(510, 9, 3.4, .22, .70, .50, 5.5)
glow(503, 9.5, 1.2, .55, .20, .08, 6)
glow(516.5, 9.0, 1.4, .50, .19, .08, 6)
for a in range(8):
    t = math.radians(45 * a + 22.5)
    x, y = 510 + 2.0 * math.cos(t), 9 + 2.0 * math.sin(t)
    box(x - .1, y - .1, .35, x + .1, y + .1, .42, 'trim')
box(519.7, 7.62, 0, 519.88, 7.8, 2.6, 'trim_eye')
box(519.7, 10.2, 0, 519.88, 10.38, 2.6, 'trim_eye')
box(519.7, 7.62, 2.42, 519.88, 10.38, 2.7, 'trim_eye')
say('door old_alien seal 519.74 7.8 .005 519.82 10.2 2.41 519.74 7.8 left wall_green')
say('lock seal')
say('body old_alien 507.2 5.6 .01 60 guard')

# ------------------------------------------------------------------ the new alien section
say('\n# --- the new alien section')
room('new_alien', 'slate', 600, 0, 0, 630, 8, 5, 'wall_plate', 'floor_plate', 'wall_vent')
go('new_alien', 0)
join('old_alien', 'e', 9, 0, 'new_alien', 'w', 4, 0)
for i in range(6):  # ribs, with a pale lamp at the foot of each as in a shot of 1997
    x = 602.4 + i * 5
    for y0, y1, side in ((0, .5, 1), (7.5, 8, -1)):
        box(x, y0, 0, x + .7, y1, 5, 'beam')
        fy = y1 if side > 0 else y0
        tube('new_alien', x + .35, fy, .35, x + .35, fy, .95, (0, side, 0), .34, .42, .40, 4.5, .2)
        n = (0, round(side * math.sqrt(.5), 6), round(-math.sqrt(.5), 6))
        corner = (0, fy, 3.6)
        brush([((1, 0, 0), x + .7, 'beam'), ((-1, 0, 0), -x, 'beam'), ((0, 0, 1), 5, 'beam'), ((0, -side, 0), -side * fy, 'beam'),
               (n, n[1] * fy + n[2] * 3.6, 'beam')])
    box(x, .5, 4.75, x + .7, 7.5, 5, 'beam')
for i in range(5):
    x = 603.5 + i * 5
    for y, side in ((.02, 1), (7.98, -1)):
        tube('new_alien', x, y, 2.7, x + 3.2, y, 2.7, (0, side, 0), .05, .42, .20, 6.5, .1)
    box(x + .2, 0, 0, x + 3.0, .04, 1.3, 'wall_ribs')
    box(x + .2, 7.96, 0, x + 3.0, 8, 1.3, 'wall_ribs')
breakable('panel_a', 611.0, .04, 1.3, 612.4, .2, 2.1, 'frame', 2, 'frame', n='screens_on')
breakable('panel_b', 621.0, 7.8, 1.3, 622.4, 7.96, 2.1, 'frame', 2, 'frame', s='readout')
for i, (x, y) in enumerate(((608.8, 1.0), (614.0, 6.9), (619.0, 1.1), (624.2, 6.8))):
    breakable(f'cover{i}', x, y - .5, 0, x + 1.1, y + .5, 1.15, 'wall_brace', 8, 'wall_brace')
say('health new_alien 606.9 7.96 1.5 0 -1 0')
box(629.8, 2.6, 0, 630, 2.8, 2.6, 'trim_eye')
box(629.8, 5.2, 0, 630, 5.4, 2.6, 'trim_eye')
box(629.8, 2.6, 2.4, 630, 5.4, 2.7, 'trim_eye')

# ------------------------------------------------------------------ the way out
room('way_out', 'slate', 700, 0, 0, 710, 5, 4.4, 'rock_near', 'desert', 'rock_near')
go('way_out', 0)
join('new_alien', 'e', 4, 0, 'way_out', 'w', 2.5, 0)
glow(708.5, 2.5, 2.6, .30, .36, .62, 7)
glow(701.6, 2.5, 3.0, .06, .30, .16, 4)
for x, y, r in ((703.5, .4, .9), (706.2, 4.7, 1.0), (704.8, 4.9, .7)):
    pillar(x, y, 0, 4.4, r, 'rock_near', 6, (.2, .1), .2)
say('exit way_out 708.6 0 0 710 5 3 canyon')

# ------------------------------------------------------------------ what happens
say('\n# --- what happens')
for g in ('yard', 'control_pack', 'silo_pack', 'silo_low', 'old_pack', 'keepers', 'hall'):
    say(f'group {g}' + ('' if g in ('old_pack', 'silo_low') else ' waits'))
for r, x, y, z, yaw, pack in (('outside', 36.5, 21.5, 0, 180, 'yard'), ('outside', 14.0, 27.0, 0, -45, 'yard'),
                              ('control', 213.2, 1.4, 0, 120, 'control_pack'),
                              ('silo', 318.2, 17.2, 8, -120, 'silo_pack'), ('silo', 306.6, 6.0, 0, 0, 'silo_low'), ('silo', 314.6, 13.6, 0, 200, 'silo_low'),
                              ('old_alien', 514.0, 14.6, 0, -120, 'old_pack'), ('old_alien', 506.6, 14.6, 0, -60, 'old_pack')):
    say(f'beast {r} {f(x, y, z, yaw)} {pack}')
for r, x, y, yaw, pack in (('new_alien', 607.2, 4.0, 180, 'keepers'), ('new_alien', 617.0, 2.6, 180, 'hall'), ('new_alien', 618.4, 5.6, 180, 'hall'),
                           ('new_alien', 627.0, 4.0, 180, 'hall')):
    say(f'guard {r} {f(x, y, 0, yaw)} {pack}')
say('trigger gate outside 23 19 0 31 23 3')
say('trigger silo_top silo 307 .3 12 314 3 14')
say('trigger tunnel_end tunnel 400 17 0 404 20 3')
say('trigger old_in old_alien 500.4 .4 0 507 3 3')
say('trigger hall_in new_alien 608 0 0 612 8 4')
for name, where, box_ in (('use_log', 'old_alien', '500.13 4.2 .5 501.1 5.2 1.0'), ('use_jacket', 'old_alien', '500 3.0 1.2 500.4 3.8 2.1'), ('use_hut', 'outside', '20.6 15.1 .75 21.3 15.6 1.3'), ('use_console0', 'control', '206.4 8.9 0 209.85 9.65 1.7'), ('use_wires', 'control', '214.2 2 0 214.96 5.8 2.3'),
                          ('use_table', 'control', '204.6 3.4 .6 207 4.9 .85'), ('use_alien_panel', 'new_alien', '611 .04 1.3 612.4 .2 2.1')):
    say(f'switch {where} {name} {box_} again quiet')
say("""on start camera outside 5.6 5.0 4.0 5.5 26.0 22.0 2.5 8.4 6.4 3.2 28.0 24.0 2.2
on start after .8 arrive
on arrive speak base_start talon The old Nike base. The canyon's on the other side. Only way is through.
on gate bring yard
on use_hut unless hut_screen aside base_hut talon Nothing on. Same as at home.
on use_console0 unless power aside base_console talon Dead. Like everybody else who ever worked here.
on use_wires aside base_wires talon Whoever wired this should be in jail.
on use_table aside base_table talon Moscow, Leningrad, Kiev. Nobody thought to look up.
on use_log aside base_log talon Duty log. October, sixty-two. "Lights in shaft two again. Going down for a look." And that's the last page. Of course it is.
on use_jacket aside base_jacket talon Whitlock. Sergeant. Hope you found your lights, man.
on use_alien_panel unless panel_a aside base_panel talon Not a word of English on it. Typical import.
on dead yard speak base_gate talon Nobody left at the gate. And the bunker's wide open. Because that's never a trap.
on power speak base_power talon Power's back. That opens the silo.
on power open silo_door
on power after 1.0 surprise
on surprise bring control_pack
on silo_top speak base_silo talon That's a long way down. And of course, nobody ever put in an elevator.
on silo_top after 6 stairs_noise
on stairs_noise bring silo_pack
on tunnel_end speak base_drums talon Somebody walled this up. And left full fuel drums right next to it. How thoughtful.
on old_in speak base_alien talon The army sure as hell didn't build this.
on energy_gun speak base_gun talon rec=TBMyWay01 Now that is a gun.
on energy_gun after 3.5 big_shot
on big_shot text F or middle mouse: the big shot. Right mouse: portal mines. Throw two, then press again. || LB: the big shot. RB: portal mines. Throw two, then press again.
on energy_gun after 2.5 answer
on answer open seal
on answer bring keepers
on hall_in bring hall
on dead hall speak base_air talon Cold air. The canyon's close.""")
say(f'spawn outside {f(9.6, 10.4, 1.7, 20)}')
write('missile_base')
