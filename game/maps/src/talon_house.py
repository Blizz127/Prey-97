#!/usr/bin/env python3
"""Writes game/maps/talon_house.p98map, the first level: a house on the reservation, at dusk.

    python3 game/maps/src/talon_house.py [output file]

[reconstructed] The rooms, their finishes and most of the furniture follow the four pictures
of the house from 1997 (docs/EVIDENCE.md). The floor plan, the yard and what happens there are
ours: no map of it was found. Units are metres; x is east, y is north.
"""
import math
import random
import sys
from pathlib import Path

out = []
say = out.append
R = 'home'
f = lambda *v: ' '.join(f'{x:.3f}'.rstrip('0').rstrip('.') if isinstance(x, (int, float)) else str(x) for x in v)

# The roof: two slopes that meet over y = 19. The living room is open to it.
EAVE_S, RIDGE, EAVE_N, LOW, HIGH = 11.4, 19.0, 26.8, 2.75, 4.7


def under_roof(y):
    if y <= RIDGE:
        return LOW + (HIGH - LOW) * (y - EAVE_S) / (RIDGE - EAVE_S)
    return LOW + (HIGH - LOW) * (EAVE_N - y) / (EAVE_N - RIDGE)


def box(x0, y0, z0, x1, y1, z1, mat, **sides):
    names = {'w': 'x-', 'e': 'x+', 's': 'y-', 'n': 'y+', 'b': 'z-', 't': 'z+'}
    say(f'box {R} {f(x0, y0, z0, x1, y1, z1)} {mat}' + ''.join(f' {names[k]} {m}' for k, m in sides.items()))


def brush(planes):
    say(f'brush {R} ' + '  '.join(f'{f(*n)} {f(round(d, 4))} {m}' for n, d, m in planes))


def sloped(x0, y0, z0, x1, y1, mat, lift=0.0, **sides):
    """A box whose top follows the underside of the roof. It may not cross the ridge."""
    a, b = under_roof(y0) + lift, under_roof(y1) + lift
    k = (b - a) / (y1 - y0)
    n = math.sqrt(1 + k * k)
    top = (0, round(-k / n, 6), round(1 / n, 6))
    m = lambda s: sides.get(s, mat)
    brush([((1, 0, 0), x1, m('e')), ((-1, 0, 0), -x0, m('w')), ((0, 1, 0), y1, m('n')), ((0, -1, 0), -y0, m('s')),
           (top, top[1] * y0 + top[2] * a, m('t')), ((0, 0, -1), -z0, m('b'))])


def slab(x0, y0, x1, y1, lift, thick, mat, **sides):
    """A board that lies along the slope of the roof, `lift` above its underside."""
    a, b = under_roof(y0) + lift, under_roof(y1) + lift
    k = (b - a) / (y1 - y0)
    n = math.sqrt(1 + k * k)
    up = (0, round(-k / n, 6), round(1 / n, 6))
    d = up[1] * y0 + up[2] * a
    m = lambda s: sides.get(s, mat)
    brush([((1, 0, 0), x1, m('e')), ((-1, 0, 0), -x0, m('w')), ((0, 1, 0), y1, m('n')), ((0, -1, 0), -y0, m('s')),
           (up, d + thick, m('t')), ((0, -up[1], -up[2]), -d, m('b'))])


def wall_x(y0, y1, x0, x1, top, south, north, holes=()):
    """A wall that runs east, with holes (x0, x1, z0, z1) in it."""
    ends = dict(w=TRIM, e=TRIM, t=TRIM, b=TRIM)
    at = x0
    for a, b, lo, hi in sorted(holes):
        if a > at:
            box(at, y0, 0, a, y1, top, south, n=north, **ends)
        if lo > FLOOR:
            box(a, y0, 0, b, y1, lo, south, n=north, **ends)
        box(a, y0, hi, b, y1, top, south, n=north, **ends)
        at = b
    if at < x1:
        box(at, y0, 0, x1, y1, top, south, n=north, **ends)


def wall_y(x0, x1, y0, y1, west, east, holes=(), top=None):
    """The same running north; without a height it goes up to the roof."""
    ends = dict(s=TRIM, n=TRIM, t=TRIM, b=TRIM)

    def piece(a, b, lo, hi=None):
        if hi is None and top is None:
            cuts = [a] + [RIDGE] * (a < RIDGE < b) + [b]
            for c, d in zip(cuts, cuts[1:]):
                sloped(x0, c, lo, x1, d, west, e=east, **ends)
        else:
            box(x0, a, lo, x1, b, hi or top, west, e=east, **ends)

    at = y0
    for a, b, lo, hi in sorted(holes):
        if a > at:
            piece(at, a, 0)
        if lo > FLOOR:
            piece(a, b, 0, lo)
        piece(a, b, hi)
        at = b
    if at < y1:
        piece(at, y1, 0)


def window(axis, wall0, wall1, a, b, inside, lo=1.05, hi=2.05):
    """Green frame, a cross bar, and a blind that is half down. inside: +1 or -1."""
    w = 0.06

    def part(u0, z0, u1, z1, d0, d1, mat):
        if axis == 'x':
            box(u0, d0, z0, u1, d1, z1, mat)
        else:
            box(d0, u0, z0, d1, u1, z1, mat)

    face = wall1 if inside > 0 else wall0
    d0, d1 = sorted((face + 0.025 * inside, face - 0.09 * inside))
    part(a, lo, a + w, hi, d0, d1, 'frame')
    part(b - w, lo, b, hi, d0, d1, 'frame')
    part(a + w, lo, b - w, lo + w, d0, d1, 'frame')
    part(a + w, hi - w, b - w, hi, d0, d1, 'frame')
    mid = (a + b) / 2
    e0, e1 = sorted((face - 0.05 * inside, face - 0.08 * inside))
    part(mid - 0.02, lo + w, mid + 0.02, hi - w, e0, e1, 'frame')
    e0, e1 = sorted((face + 0.0 * inside, face - 0.02 * inside))
    part(a + w, hi - w - 0.48, b - w, hi - w, e0, e1, 'blind')


def prop(model, x, y, z, yaw, breaks=''):
    say(f'prop {R} {model} {f(x, y, z, yaw)} {breaks}'.rstrip())


def breakable(name, x0, y0, z0, x1, y1, z1, mat, shots, pieces, **extra):
    names = {'w': 'x-', 'e': 'x+', 's': 'y-', 'n': 'y+', 'b': 'z-', 't': 'z+', 'blast': 'blast'}
    say(f'breakable {R} {name} {f(x0, y0, z0, x1, y1, z1)} {mat} {shots} {pieces}' + ''.join(f' {names[k]} {v}' for k, v in extra.items()))


def light(x, y, z, r, g, b, radius):
    say(f'light {R} {f(x, y, z, r, g, b, radius)}')


def lamp(name, x, y, z, bright=1.0):
    breakable(name, x - 0.14, y - 0.14, z, x + 0.14, y + 0.14, z + 0.6, 'none', 1, 'lamp_pot')
    prop('table_lamp', x, y, z, 0, name)
    light(x, y, z + 0.78, 1.0 * bright, 0.76 * bright, 0.48 * bright, 6.2)
    light(x + 0.02, y, z + 0.24, 0.42 * bright, 0.32 * bright, 0.2 * bright, 2.2)


def table(name, x0, y0, x1, y1, top, leg=0.09, mat='dark_wood', shots=3, thick=0.07):
    """Legs that stay, and a top that breaks."""
    breakable(name, x0, y0, top - thick, x1, y1, top, mat, shots, mat)
    i = 0
    for x in (x0 + 0.05, x1 - 0.05 - leg):
        for y in (y0 + 0.05, y1 - 0.05 - leg):
            i += 1
            breakable(f'{name}_leg{i}', x, y, FLOOR, x + leg, y + leg, top - thick, mat, 1, mat)


def panel_lamp(x, y, z, bright=0.62):
    box(x - 0.17, y - 0.17, z - 0.06, x + 0.17, y + 0.17, z, 'white_trim')
    say(f'strip {R} {f(x - 0.13, y, z - 0.062, x + 0.13, y, z - 0.062)}  0 0 -1  0.24  {f(0.95 * bright, 0.92 * bright, 0.8 * bright)}  5')


FLOOR = 0.2
TRIM = 'dark_wood'

say('# Written by game/maps/src/talon_house.py. Change that, not this.')
say('# [reconstructed] Chapter 1: the house. Rooms and finishes after pictures of 1997, floor plan ours.')
say('version 1')
say(f'sector {R} slate 0 0 0 44 38 14')
say('# Surfaces: name, picture of 1998, metres across and down (0: fitted), gain, stand-in and its color')
for line in '''brick Brick.bmp 1.5 1.5 1.15 stone .62 .36 .27
wallpaper WallPaper01.bmp 1.1 .55 1 plaster .78 .74 .72
shells wall_ear_wallpapr01.tga .5 .5 1 plaster .55 .68 .74
cabinet CABFACE.bmp 0 0 1.1 wood .60 .22 .13
dishwasher DishWasher.bmp 0 0 1 plaster .75 .73 .70
oven oven01sah.bmp 0 0 1 plaster .72 .70 .66
stove oventop1sah.bmp 0 0 1 metal .8 .8 .78
hood OvenTop.bmp 0 0 1 metal .5 .45 .45
fridge Fridge.bmp 0 0 1 plaster .80 .78 .74
fridge_side W&DSidw1sah.bmp 0 0 .85 plaster .80 .78 .74
microwave Microwave.bmp 0 0 1.2 metal .22 .16 .2
door_wood WoodDoorInt.bmp 0 0 .75 wood .62 .30 .18
carton CardbrdBox01sah.bmp 0 0 1 dirt .85 .62 .42
carton_label CardbrdBox02sah.bmp 0 0 1 dirt .85 .62 .42
carton_print CardbrdBox03sah.bmp 0 0 1 dirt .85 .62 .42
lamp_pot pot02.bmp 0 0 1.2 plaster .8 .62 .25
lamp_shade lampshade01.bmp 0 0 1 cloth 1.6 1.1 .6
chair_red kitchair1sah.bmp 0 0 1 leather .8 .16 .14
tv_screen tech_monitor4sm.bmp 0 0 1.3 plaster .3 .34 .42
vent prop_ear_vent03.TGA 0 0 1 metal .7 .66 .55
hanging_vent prop_ear_vent04.TGA 0 0 .8 metal .7 .66 .55
old_boards - 2.0 1.0 1 planks .62 .58 .52
plaster_wall - 2 2 1 plaster .60 .64 .55
plaster_top - 2 2 1 plaster .46 .45 .38
boards - 1.6 .72 1 planks .86 .54 .30
roof_boards - 2.4 1.1 1 planks .60 .42 .24
kitchen_tiles - 1.6 1.6 1 tiles .72 .62 .36
bath_tiles - .9 .9 1 tiles .95 .95 .86
dark_wood - 1.2 .8 1 wood .46 .25 .14
beam - 1.5 .6 1 wood .38 .25 .14
white_trim - 1 1 1 plaster .85 .83 .78
frame - 1 .5 1 wood .12 .34 .26
blind - .5 .14 1 planks 1.0 .92 .62
counter - .8 .8 1 rock .46 .46 .36
rug_green - 2.1 1.3 1 rug .9 .95 .9
rug_rose - 1.2 1.2 1 cloth .85 .62 .58
siding - 2.4 .9 1 planks .74 .68 .60
shingle - 1.2 1.2 1 stone .30 .27 .27
desert - 3 3 1 dirt .72 .48 .32
cliff - 3.5 3.5 1 rock .86 .50 .34
fence - 1.6 .8 1 planks .55 .45 .36
black_leather - .8 .8 1 leather .3 .3 .33
brown_cloth - .6 .6 1 cloth .7 .42 .3
bedding - .8 .8 1 cloth .9 .88 .82
china - 1 1 1 plaster .95 .92 .88
tank - 1.4 1 1 metal .80 .78 .72
hull - 3 3 1 panel .42 .44 .50
painting - 0 0 1 rock 1.1 .52 .30
painting2 - 0 0 1 dirt .62 .80 .40
paper - 0 0 1 cloth 1.2 1.18 1.05'''.splitlines():
    say('material ' + line)
say(f'look {R} none desert none')
say('# A red evening')
say(f'sky {R}  .16 .10 .20  .82 .34 .16  1.0 .56 .32  .95 .62 .58')

say('\n# --- the house: floors')
box(12, 12, 0, 20.1, 20.1, FLOOR, 'boards')
box(20.1, 12, 0, 28, 20.1, FLOOR, 'kitchen_tiles', s='siding', e='siding')
box(12, 20.1, 0, 28, 21.7, FLOOR, 'boards')
box(12, 21.7, 0, 16.6, 26, FLOOR, 'bath_tiles')
box(16.6, 21.7, 0, 28, 26, FLOOR, 'boards')

say('\n# --- outer walls. Brick in the living room, plaster and paper elsewhere')
wall_x(12, 12.2, 12, 20.1, 2.79, 'siding', 'plaster_wall', [(13.4, 14.8, 1.05, 2.05), (17.6, 18.55, 0, 2.25)])
wall_x(12, 12.2, 20.1, 28, 2.79, 'siding', 'wallpaper', [(22.6, 24.2, 1.2, 2.05)])
wall_x(25.8, 26, 12, 16.6, 2.79, 'shells', 'siding')
wall_x(25.8, 26, 16.6, 28, 2.79, 'plaster_wall', 'siding', [(18.4, 19.8, 1.05, 2.05)])
wall_y(12, 12.2, 12.2, 20.1, 'siding', 'brick', [(13.6, 15.1, 1.05, 2.05), (16.6, 18.1, 1.05, 2.05)])
wall_y(12, 12.2, 20.1, 21.6, 'siding', 'plaster_wall')
wall_y(12, 12.2, 21.6, 25.8, 'siding', 'shells')
wall_y(27.8, 28, 12.2, 20.1, 'wallpaper', 'siding', [(14.8, 16.2, 1.05, 2.05)])
wall_y(27.8, 28, 20.1, 25.8, 'plaster_wall', 'siding', [(20.4, 21.35, 0, 2.25)])

say('\n# --- inner walls')
wall_y(20, 20.2, 12.2, 20.1, 'plaster_wall', 'wallpaper', [(14.6, 17.4, 0, 2.35)])
# Between living room and hall: up to the roof on the south side.
for a, b in ((12.2, 18.2), (19.15, 20)):
    sloped(a, 20.0, 0, b, 20.2, 'plaster_wall', w=TRIM, e=TRIM)
sloped(18.2, 20.0, 2.25, 19.15, 20.2, 'plaster_wall', b=TRIM)
wall_x(20.0, 20.2, 20, 27.8, 2.7, 'wallpaper', 'plaster_wall', [(25.2, 26.15, 0, 2.25)])
wall_x(21.5, 21.7, 12.2, 16.7, 2.7, 'plaster_wall', 'shells', [(14.6, 15.55, 0, 2.25)])
wall_x(21.5, 21.7, 16.7, 27.8, 2.7, 'plaster_wall', 'plaster_wall', [(19.0, 19.95, 0, 2.25), (25.0, 25.95, 0, 2.25)])
wall_y(16.5, 16.7, 21.7, 25.8, 'shells', 'plaster_wall', top=2.7)
wall_y(23.0, 23.2, 21.7, 25.8, 'plaster_wall', 'old_boards', top=2.7)

say('\n# --- ceilings, roof and beams')
box(20.2, 12.2, 2.6, 27.8, 20, 2.7, 'plaster_top')
box(12.2, 20.2, 2.55, 27.8, 21.5, 2.65, 'plaster_top')
box(12.2, 21.7, 2.55, 16.5, 25.8, 2.65, 'plaster_top')
box(16.7, 21.7, 2.55, 23.0, 25.8, 2.65, 'plaster_top')
box(23.2, 21.7, 2.55, 27.8, 25.8, 2.65, 'roof_boards')
slab(11.4, EAVE_S, 28.6, RIDGE, 0.0, 0.16, 'roof_boards', t='shingle')
slab(11.4, RIDGE, 28.6, EAVE_N, 0.0, 0.16, 'roof_boards', t='shingle')
for x in (13.9, 16.1, 18.3):
    slab(x - 0.12, 12.2, x + 0.12, 18.86, -0.2, 0.2, 'beam')
box(12.2, 18.86, 4.3, 20, 19.14, 4.66, 'beam')

say('\n# --- windows')
window('x', 12, 12.2, 13.4, 14.8, +1)
window('x', 12, 12.2, 22.6, 24.2, +1, lo=1.2)
window('x', 25.8, 26, 18.4, 19.8, -1)
window('y', 12, 12.2, 13.6, 15.1, +1)
window('y', 12, 12.2, 16.6, 18.1, +1)
window('y', 27.8, 28, 14.8, 16.2, -1)

say('\n# --- doors')
for name, b, hinge, way in (('front_door', (17.6, 12.06, 18.55, 12.11), (17.6, 12.11), 'left'),
                            ('hall_door', (18.2, 20.08, 19.15, 20.13), (19.15, 20.13), 'right'),
                            ('kitchen_door', (25.2, 20.08, 26.15, 20.13), (26.15, 20.13), 'right'),
                            ('bathroom_door', (14.6, 21.58, 15.55, 21.63), (14.6, 21.63), 'left'),
                            ('bedroom_door', (19.0, 21.58, 19.95, 21.63), (19.0, 21.63), 'left'),
                            ('store_door', (25.0, 21.58, 25.95, 21.63), (25.0, 21.63), 'left'),
                            ('back_door', (27.88, 20.4, 27.93, 21.35), (27.88, 21.35), 'right')):
    say(f'door {R} {name} {f(b[0], b[1], FLOOR + 0.005, b[2], b[3], 2.245)} {f(*hinge)} {way} door_wood')

say('\n# --- living room')
box(14.1, 13.7, FLOOR, 16.9, 16.7, FLOOR + 0.012, 'rug_green')
breakable('sofa', 12.35, 14.55, FLOOR, 13.25, 16.75, FLOOR + 0.9, 'none', 8, 'black_leather')
prop('sofa', 12.8, 15.65, FLOOR, 0, 'sofa')
breakable('armchair', 14.0, 18.6, FLOOR, 14.95, 19.6, FLOOR + 1.0, 'none', 6, 'brown_cloth')
prop('armchair', 14.45, 19.1, FLOOR, -70, 'armchair')
table('coffee_table', 14.7, 14.5, 15.7, 16.1, FLOOR + 0.42, 0.1)
for name, x, y in (('side_table_s', 12.65, 13.7), ('side_table_n', 12.9, 18.9)):
    table(name, x - 0.3, y - 0.3, x + 0.3, y + 0.3, FLOOR + 0.55, 0.07)
    lamp(name + '_lamp', x, y, FLOOR + 0.55)
breakable('tv_cabinet', 19.35, 15.0 - 2.4, FLOOR, 19.95, 16.3 - 2.4, FLOOR + 0.62, 'dark_wood', 5, 'dark_wood')
breakable('television', 19.42, 12.88, FLOOR + 0.62, 19.92, 13.62, FLOOR + 1.16, 'none', 2, 'microwave')
prop('television', 19.70, 13.25, FLOOR + 0.62, 180, 'television')
light(18.9, 13.25, FLOOR + 0.95, 0.10, 0.14, 0.22, 3.5)
for i, (x, y) in enumerate(((15.0, 15.6), (19.6, 13.75), (15.45, 14.9))):
    z = FLOOR + (0.42 if i != 1 else 0.62)
    breakable(f'can{i}', x - 0.033, y - 0.033, z, x + 0.033, y + 0.033, z + 0.12, 'none', 1, 'chair_red')
    prop('drink_can', x, y, z, 40 * i, f'can{i}')
box(15.05, 15.0, FLOOR + 0.42, 15.35, 15.4, FLOOR + 0.425, 'paper')
box(13.55, 15.0, FLOOR + 0.0, 13.9, 15.45, FLOOR + 0.016, 'paper')
box(13.7, 16.2, FLOOR + 0.0, 14.1, 16.5, FLOOR + 0.02, 'paper')
# pictures in frames
for x0, x1, z0, z1, p in ((15.6, 16.7, 1.45, 2.15, 'painting'), (12.9, 13.35, 1.5, 2.1, 'painting2')):
    breakable('picture_' + p, x0, 19.955, z0, x1, 19.995, z1, 'dark_wood', 1, 'dark_wood')
    breakable('canvas_' + p, x0 + 0.05, 19.945, z0 + 0.05, x1 - 0.05, 19.955, z1 - 0.05, p, 1, 'paper')
box(12.2, 12.2, FLOOR, 17.6, 12.225, FLOOR + 0.12, 'dark_wood')
box(18.55, 12.2, FLOOR, 20, 12.225, FLOOR + 0.12, 'dark_wood')
box(12.2, 19.975, FLOOR, 18.2, 20, FLOOR + 0.12, 'dark_wood')
light(17.2, 15.4, 3.3, 0.34, 0.30, 0.25, 8)

say('\n# --- kitchen')
CT = FLOOR + 0.92


def cabinets(axis, at, depth, a, b, z0, z1, face, name):
    """A row of doors, each about half a metre wide. face: which way they look."""
    n = max(1, round((b - a) / 0.48))
    for i in range(n):
        u0, u1 = a + (b - a) * i / n, a + (b - a) * (i + 1) / n
        if axis == 'x':
            breakable(f'{name}{i}', u0, at, z0, u1, at + depth, z1, 'dark_wood', 3, 'dark_wood', **{face: 'cabinet'})
        else:
            breakable(f'{name}{i}', at, u0, z0, at + depth, u1, z1, 'dark_wood', 3, 'dark_wood', **{face: 'cabinet'})


# along the east wall
cabinets('y', 27.2, 0.6, 12.8, 14.7, FLOOR, CT - 0.04, 'w', 'low_e')
breakable('dishwasher', 27.2, 14.7, FLOOR, 27.8, 15.3, CT - 0.04, 'fridge_side', 4, 'dishwasher', w='dishwasher')
cabinets('y', 27.2, 0.6, 15.3, 16.8, FLOOR, CT - 0.04, 'w', 'low_f')
breakable('stove', 27.18, 16.8, FLOOR, 27.8, 17.5, CT + 0.005, 'fridge_side', 5, 'oven', w='oven', t='stove')
cabinets('y', 27.2, 0.6, 17.5, 18.4, FLOOR, CT - 0.04, 'w', 'low_g')
for i, (a, b) in enumerate(((12.86, 14.0), (14.0, 14.95), (14.95, 15.95), (15.95, 16.8), (17.5, 18.4))):
    breakable(f'counter_e{i}', 27.15, a, CT - 0.04, 27.8, b, CT, 'counter', 3, 'counter')
breakable('fridge', 27.05, 18.45, FLOOR, 27.8, 19.4, FLOOR + 1.8, 'fridge_side', 6, 'fridge', w='fridge')
cabinets('y', 27.45, 0.35, 12.8, 14.6, 1.75, 2.5, 'w', 'high_e')
cabinets('y', 27.45, 0.35, 16.4, 16.8, 1.75, 2.5, 'w', 'high_f')
cabinets('y', 27.45, 0.35, 17.5, 18.4, 1.75, 2.5, 'w', 'high_g')
breakable('hood', 27.3, 16.8, 1.72, 27.8, 17.5, 1.95, 'fridge_side', 3, 'hood', w='hood')
breakable('microwave', 27.35, 13.1, CT, 27.75, 13.75, CT + 0.32, 'fridge_side', 2, 'microwave', w='microwave')
prop('sink', 27.47, 15.45, CT, 180, 'counter_e2')
# a bar under the south window
cabinets('x', 12.2, 0.6, 21.2, 25.6, FLOOR, CT - 0.04, 'n', 'low_s')
for i in range(4):
    breakable(f'counter_s{i}', 21.15 + i * 1.125, 12.2, CT - 0.04, 21.15 + (i + 1) * 1.125, 12.86, CT, 'counter', 3, 'counter')
# dining
box(21.4, 15.0, FLOOR, 24.4, 17.6, FLOOR + 0.01, 'rug_rose')
table('dining_table', 21.9, 15.6, 23.9, 17.0, FLOOR + 0.76, 0.08)
for i, (x, y, yaw) in enumerate(((22.4, 15.35, 90), (23.4, 15.3, 85), (22.45, 17.3, -90), (23.4, 17.35, -100), (24.3, 16.3, 175))):
    breakable(f'chair{i}', x - 0.22, y - 0.22, FLOOR, x + 0.22, y + 0.22, FLOOR + 0.92, 'none', 2, 'chair_red')
    prop('kitchen_chair', x, y, FLOOR, yaw, f'chair{i}')
breakable('fan', 22.3, 15.7, 2.2, 23.5, 16.9, 2.6, 'none', 2, 'dark_wood')
prop('ceiling_fan', 22.9, 16.3, 2.6, 0, 'fan')
light(22.9, 16.3, 2.02, 0.75, 0.64, 0.44, 5)
for x, y in ((25.0, 13.6), (26.2, 15.2), (26.2, 17.2), (25.0, 18.9), (22.6, 13.3)):
    panel_lamp(x, y, 2.6)
breakable('picture_kitchen', 21.6, 19.955, 1.35, 22.9, 19.995, 2.2, 'painting2', 1, 'dark_wood')
box(20.2, 19.975, FLOOR, 25.2, 20, FLOOR + 0.12, 'dark_wood')
box(26.15, 19.975, FLOOR, 27.8, 20, FLOOR + 0.12, 'dark_wood')

say('\n# --- hall')
panel_lamp(16.0, 20.85, 2.55, 0.5)
panel_lamp(23.5, 20.85, 2.55, 0.5)
box(21.2, 21.485, 0.35, 21.7, 21.5, 0.7, 'vent')

say('\n# --- bathroom')
prop('bathtub', 13.2, 25.3, FLOOR, 0)
box(12.36, 24.93, FLOOR, 14.04, 25.68, FLOOR + 0.48, 'none')
breakable('toilet', 12.25, 22.9, FLOOR, 13.0, 23.4, FLOOR + 0.8, 'none', 3, 'china')
prop('toilet', 12.6, 23.15, FLOOR, 0, 'toilet')
cabinets('x', 25.2, 0.6, 14.9, 16.4, FLOOR, FLOOR + 0.8, 's', 'vanity')
breakable('counter_bath', 14.85, 25.15, FLOOR + 0.8, 16.5, 25.8, FLOOR + 0.84, 'counter', 3, 'counter')
prop('sink', 15.65, 25.46, FLOOR + 0.84, -90, 'counter_bath')
breakable('medicine', 15.35, 25.66, 1.55, 15.95, 25.8, 2.2, 'dark_wood', 2, 'dark_wood', s='cabinet')
panel_lamp(14.4, 23.7, 2.55, 1.0)

say('\n# --- bedroom')
breakable('bed', 16.75, 24.7, FLOOR, 18.85, 25.75, FLOOR + 0.62, 'none', 6, 'bedding')
prop('bed', 17.8, 25.22, FLOOR, 0, 'bed')
table('night_table', 16.75, 23.95, 17.3, 24.5, FLOOR + 0.55, 0.06)
lamp('night_lamp', 17.02, 24.22, FLOOR + 0.55, 0.9)
cabinets('y', 22.4, 0.6, 22.6, 24.6, FLOOR, FLOOR + 1.0, 'w', 'dresser')
box(22.35, 22.55, FLOOR + 1.0, 23.0, 24.65, FLOOR + 1.04, 'dark_wood')
box(18.6, 22.6, FLOOR, 20.8, 24.2, FLOOR + 0.01, 'rug_rose')
breakable('picture_bedroom', 22.96, 22.9, 1.55, 23.0, 24.2, 2.2, 'painting', 1, 'dark_wood')

say('\n# --- store room: moving boxes')
random.seed(7)
n = 0
for x, y, high in ((23.3, 25.0, 3), (24.1, 25.05, 2), (24.95, 24.95, 1), (23.35, 24.15, 2), (26.9, 25.0, 3), (26.95, 24.1, 2), (26.95, 23.1, 1), (23.3, 23.2, 1)):
    z = FLOOR
    for _ in range(high):
        w, d, h = random.uniform(.60, .74), random.uniform(.60, .72), random.uniform(.5, .6)
        ox, oy = random.uniform(0, .06), random.uniform(0, .06)
        n += 1
        breakable(f'carton{n}', x + ox, y + oy, z, x + ox + w, y + oy + d, z + h, 'carton', 2, 'carton',
                  s='carton_print', w='carton_label', e='carton_print')
        z += h
panel_lamp(25.3, 23.6, 2.55, 0.7)
box(27.786, 23.2, 1.6, 27.8, 24.0, 2.3, 'hanging_vent')

say('\n# --- yard')
box(16.9, 10.6, 0, 19.3, 12, 0.18, 'old_boards')  # porch
box(17.2, 10.2, 0, 19.0, 10.6, 0.09, 'old_boards')
for x in (16.95, 19.15):
    sloped(x, 10.65, 0.18, x + 0.1, 10.75, 'beam', lift=0)
slab(16.7, 10.5, 19.5, 11.4, 0.0, 0.1, 'roof_boards', t='shingle')
box(28, 20.2, 0, 29.2, 21.55, 0.18, 'old_boards')
light(18.1, 11.7, 2.35, 1.0, 0.7, 0.35, 6)
box(18.02, 11.93, 2.38, 18.18, 12, 2.55, 'white_trim')
light(28.4, 20.9, 2.35, 0.9, 0.65, 0.35, 5)
box(28, 20.82, 2.38, 28.07, 20.98, 2.55, 'white_trim')
# gas tanks beside the house: they blow up
for i, y in enumerate((14.0, 14.9)):
    breakable(f'gas_tank{i}', 28.5, y, 0.25, 29.3, y + 0.7, 1.25, 'tank', 2, 'tank', blast=4.5)
    box(28.55, y + 0.1, 0, 28.65, y + 0.6, 0.25, 'beam')
    box(29.15, y + 0.1, 0, 29.25, y + 0.6, 0.25, 'beam')
# fence
k = 0
for x in range(8, 34, 2):
    if x in (16, 18):
        continue
    k += 1
    breakable(f'fence_s{k}', x, 7.0, 0, x + 1.96, 7.05, 1.0, 'fence', 2, 'fence')
for y in range(7, 29, 2):
    k += 1
    breakable(f'fence_w{k}', 8.0, y + 0.06, 0, 8.05, y + 1.96, 1.0, 'fence', 2, 'fence')
breakable('crate_yard1', 30.8, 17.0, 0, 31.8, 18.0, 0.95, 'crate', 3, 'crate')
breakable('crate_yard2', 31.0, 18.1, 0, 31.9, 19.0, 0.85, 'crate', 3, 'crate')
breakable('crate_yard3', 31.0, 17.3, 0.95, 31.7, 17.95, 1.6, 'crate', 2, 'crate')

say('\n# --- red cliffs all around')
random.seed(11)


# A leaning block. axis: the way its face looks, into the yard.
def cliff(x, y, wide, deep, high, lean, axis):
    lean = min(lean, math.degrees(math.atan((deep if axis in 'ns' else wide) * 0.85 / high)))  # still flat on top
    a = math.radians(lean)
    c, s = round(math.cos(a), 6), round(math.sin(a), 6)
    x0, x1, y0, y1 = x - wide / 2, x + wide / 2, y - deep / 2, y + deep / 2
    n = {'n': (0, c, s), 's': (0, -c, s), 'e': (c, 0, s), 'w': (-c, 0, s)}[axis]
    foot = {'n': (x, y1, 0), 's': (x, y0, 0), 'e': (x1, y, 0), 'w': (x0, y, 0)}[axis]
    planes = [((1, 0, 0), x1), ((-1, 0, 0), -x0), ((0, 1, 0), y1), ((0, -1, 0), -y0), ((0, 0, 1), high), ((0, 0, -1), 0)]
    flat = {'n': 2, 's': 3, 'e': 0, 'w': 1}[axis]
    planes[flat] = (n, sum(p * q for p, q in zip(n, foot)))
    brush([(p, d, 'cliff') for p, d in planes])


at = 0.0
while at < 44:
    w = min(random.uniform(3.2, 6.2), 44 - at)
    if 44 - at - w < 2:
        w = 44 - at
    m = at + w / 2
    cliff(m, 1.6, w, 3.2 + random.uniform(-1.2, 0), random.uniform(3.5, 8), random.uniform(8, 24), 'n')
    cliff(m, 36.2, w, 3.6, random.uniform(5, 10), random.uniform(8, 22), 's')
    at += w
at = 3.0
while at < 34.5:
    w = min(random.uniform(3.2, 6.2), 34.5 - at)
    if 34.5 - at - w < 2:
        w = 34.5 - at
    m = at + w / 2
    cliff(1.7, m, 3.4 + random.uniform(-1.2, 0), w, random.uniform(4, 9), random.uniform(8, 24), 'e')
    cliff(42.2, m, 3.6, w, random.uniform(4, 9), random.uniform(8, 22), 'w')
    at += w

say('\n# --- what has come down in the yard: a ship overhead, its light, and two guards')
SX, SY = 35.5, 20.5
for z0, z1, r in ((8.6, 9.3, 4.6), (9.3, 10.2, 3.4), (8.3, 8.6, 2.4)):
    planes = []
    for i in range(8):
        a = math.radians(45 * i + 22.5)
        n = (round(math.cos(a), 6), round(math.sin(a), 6), 0)
        planes.append((n, n[0] * SX + n[1] * SY + r, 'hull'))
    planes += [((0, 0, 1), z1, 'hull'), ((0, 0, -1), -z0, 'trim' if z0 == 8.3 else 'hull')]
    brush(planes)
for i in range(4):
    a = math.radians(90 * i)
    x, y = SX + 2.0 * math.cos(a), SY + 2.0 * math.sin(a)
    light(x, y, 8.0, 0.35, 0.75, 1.1, 12)
light(SX, SY, 2.4, 0.5, 1.0, 1.4, 7)
for i in range(8):
    a = math.radians(45 * i)
    x, y = SX + 1.7 * math.cos(a), SY + 1.7 * math.sin(a)
    box(x - 0.09, y - 0.09, 0, x + 0.09, y + 0.09, 0.07, 'trim')
say(f'guard {R} {f(33.0, 17.0, 0, 200)}')
say(f'guard {R} {f(33.2, 24.0, 0, 170)}')
say(f'exit {R} {f(SX - 1.1, SY - 1.1, 0, SX + 1.1, SY + 1.1, 3)} demo4_97')
say(f'spawn {R} {f(16.9, 18.2, FLOOR + 1.7, -140)}')

text = '\n'.join(out) + '\n'
target = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[1] / 'talon_house.p98map'
target.write_text(text)
