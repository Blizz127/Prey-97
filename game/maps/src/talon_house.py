#!/usr/bin/env python3
"""Writes game/maps/talon_house.p98map, the first level: the reservation, at night.

    python3 game/maps/src/talon_house.py [output file]

[reconstructed] The rooms, their finishes and most of the furniture follow the four pictures
of the house from 1997 (docs/EVIDENCE.md). What happens follows the gameflow paper of 14 July
1998, level CH1L1: Talon at home in dim light, an explosion, flames and beasts outside, the garage
with its oil pit, the bus keys, a crowbar, and the bus that drives out through the wall. The floor
plans, the yard and all of the words are ours: no map of it was found.
"""
import math
import random

import p98build
from p98build import *

p98build.set_room('home', 0.2)
R = 'home'

# The roof: two slopes that meet over y = 19. The living room is open to it.
EAVE_S, RIDGE, EAVE_N, LOW, HIGH = 11.4, 19.0, 26.8, 2.75, 4.7


def under_roof(y):
    if y <= RIDGE:
        return LOW + (HIGH - LOW) * (y - EAVE_S) / (RIDGE - EAVE_S)
    return LOW + (HIGH - LOW) * (EAVE_N - y) / (EAVE_N - RIDGE)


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


FLOOR = 0.2
TRIM = 'dark_wood'

say('# Written by game/maps/src/talon_house.py. Change that, not this.')
say('# [reconstructed] Chapter 1: the house. Rooms and finishes after pictures of 1997, floor plan ours.')
say('version 1')
say(f'sector {R} slate 0 0 -1.6 64 38 14')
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
kitchen_tiles - 1.8 1.8 1 tiles .70 .57 .36
bath_tiles - .9 .9 1 tiles .95 .95 .86
dark_wood - 1.2 .8 1 wood .46 .25 .14
beam - 1.5 .6 1 wood .38 .25 .14
white_trim - 1 1 1 plaster .85 .83 .78
frame - 1 .5 1 wood .12 .34 .26
blind - .5 .14 1 planks 1.0 .92 .62
counter - .8 .8 1 plaster .40 .40 .32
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
materials(VEHICLES)
materials('''asphalt - 2.4 2.4 1 dirt .30 .275 .245
block_wall - 2.4 2.4 1 stone .66 .66 .62
steel_wall - 1.6 1.6 1 corrugated .52 .50 .44
check_floor - 1.6 1.6 1 checker .92 .90 .84
hazard_paint - 1 1 1 hazard 1 1 1
grate floor_grating01.bmp .5 2 1.3 metal .4 .3 .22
drum_paint - 0 0 1 metal .20 .34 .52
spray_box detail_ear_carboardboxes1.tga 0 0 1 dirt .7 .5 .38
spray_end detail_ear_carboardend.tga 0 0 1 dirt .7 .5 .38
soot - 1.4 1.4 1 wood .10 .085 .075
shelf - 1 1 1 metal .36 .37 .40
red_boards - 1.2 .6 1 planks .52 .24 .19''')
say(f'look {R} none desert none')
say('unarmed nothing')
say('# Night, with a red glow low in the sky')
say(f'sky {R}  .012 .016 .045  .20 .075 .06  .10 .09 .14  .36 .40 .66')
PIT = (44, 12, 50, 13.3)
ground(0, 0, 64, 38, -1.6, 'desert', [PIT])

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
                            ('hall_door', (18.2, 20.08, 19.15, 20.13), (19.15, 20.08), 'left'),
                            ('kitchen_door', (25.2, 20.08, 26.15, 20.13), (26.15, 20.08), 'left'),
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
light(15.6, 17.1, FLOOR + 1.75, .34, .25, .15, 3.0)  # on Talon's face, as he thinks aloud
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
light(17.2, 15.4, 3.3, 0.13, 0.12, 0.10, 8)

say('\n# --- kitchen')
CT = FLOOR + 0.92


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
light(22.9, 16.3, 2.02, 0.40, 0.33, 0.22, 5)
for x, y in ((25.0, 13.6), (26.2, 15.2), (26.2, 17.2), (25.0, 18.9), (22.6, 13.3)):
    panel_lamp(x, y, 2.6, .30)
breakable('picture_kitchen', 21.6, 19.955, 1.35, 22.9, 19.995, 2.2, 'painting2', 1, 'dark_wood')
box(20.2, 19.975, FLOOR, 25.2, 20, FLOOR + 0.12, 'dark_wood')
box(26.15, 19.975, FLOOR, 27.8, 20, FLOOR + 0.12, 'dark_wood')

say('\n# --- hall')
panel_lamp(16.0, 20.85, 2.55, 0.36)
panel_lamp(23.5, 20.85, 2.55, 0.36)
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
panel_lamp(14.4, 23.7, 2.55, .82)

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


say('\n# --- the garage')
GX0, GY0, GX1, GY1, GH = 40, 8, 57, 24, 5.0
W = .3
wall('y', GX0, GX0 + W, GY0, GY1, 0, GH, 'steel_wall', 'block_wall', [(10.6, 11.55, 0, 2.2)], 'beam')
wall('x', GY0, GY0 + W, GX0 + W, GX1 - W, 0, GH, 'steel_wall', 'block_wall', [(47, 50, 2.6, 3.8)], 'beam')
wall('x', GY1 - W, GY1, GX0 + W, GX1 - W, 0, GH, 'block_wall', 'steel_wall', [], 'beam')
wall('y', GX1 - W, GX1, GY0, GY1, 0, GH, 'block_wall', 'steel_wall', [(16.6, 21.8, 0, 4.2)], 'beam')
for i, (a, b) in enumerate(((16.6, 18.33), (18.33, 20.07), (20.07, 21.8))):
    for j, (lo, hi) in enumerate(((0, 1.4), (1.4, 2.8), (2.8, 4.2))):
        breakable(f'garage_wall{i}{j}', GX1 - W + .05, a, lo, GX1 - .05, b, hi, 'block_wall', 40, 'block_wall', e='steel_wall')
box(GX0 - .3, GY0 - .3, GH, GX1 + .3, GY1 + .3, GH + .2, 'steel_wall')
for x in (44.2, 48.4, 52.6):
    box(x - .12, GY0 + W, GH - .35, x + .12, GY1 - W, GH, 'beam')
# floor: thin, laid around the pit
px0, py0, px1, py1 = PIT
for a in ((GX0 + W, GY0 + W, GX1 - W, py0), (GX0 + W, py1, GX1 - W, GY1 - W), (GX0 + W, py0, px0, py1), (px1, py0, GX1 - W, py1)):
    box(a[0], a[1], 0, a[2], a[3], .012, 'check_floor')
for a in ((px0 - .25, py0 - .25, px1 + .25, py0), (px0 - .25, py1, px1 + .25, py1 + .25), (px1, py0, px1 + .25, py1)):
    box(a[0], a[1], .012, a[2], a[3], .02, 'hazard_paint')
# the pit: steps down at its west end
for i in range(3):
    box(px0 + i * .5, py0, -1.6, px0 + (i + 1) * .5, py1, -.4 * (i + 1), 'block_wall')
box(px0 + 1.5, py0, -1.6, px1, py0 + .03, 0, 'block_wall')
box(px0 + 1.5, py1 - .03, -1.6, px1, py1, 0, 'block_wall')
box(px1 - .03, py0 + .03, -1.6, px1, py1 - .03, 0, 'block_wall')
box(px0 + 1.5, py0 + .03, -1.6, px1 - .03, py1 - .03, -1.58, 'grate')
box(48.6, py0 + .03, -1.58, 49.2, py0 + .4, -1.1, 'shelf')
say(f'item {R} bus_keys thing {f(49.3, 12.75, -1.57)} 25 item_keys')
light(47.5, 12.65, -.35, .9, .55, .22, 3.2)
say(f'strip {R} {f(46.6, py0 + .035, -.5, 48.0, py0 + .035, -.5)}  0 1 0  .08  .75 .5 .22  3')
# the bus
bus(44.5, 19.2)
say(f'switch {R} bus {f(51.0, 17.2, 0, 55.6, 18.3, 2.4)} needs bus_keys')
# work bench, shelves, tyres, drums
box(41.0, GY1 - W - .8, 0, 47.0, GY1 - W, .9, 'dark_wood', t='shelf')
box(41.0, GY1 - W - .05, 1.3, 47.0, GY1 - W, 2.4, 'old_boards')
for i in range(5):
    x = 41.3 + i * .9
    breakable(f'spray{i}', x, GY1 - W - .55, .9, x + .62, GY1 - W - .15, 1.22, 'spray_end', 1, 'spray_box', s='spray_box')
box(43.4, 15.0, 0, 44.3, 15.8, .75, 'red_boards')
say(f'item {R} crowbar crowbar {f(43.85, 15.25, .75)} 65 item_crowbar')
for i, (x, y) in enumerate(((41.0, 22.3), (41.6, 21.9), (55.9, 9.2), (55.2, 9.0), (55.8, 10.0))):
    drum(f'drum{i}', x, y, .012, 4 if i in (0, 3) else 0)
for i in range(4):
    wheel(42.0 + .02 * i, 9.2, .37, .36, .22) if i == 0 else box(41.2, 13.6 + i, .012, 41.9, 14.3 + i, .24, 'tyre')
say(f'health {R} {f(GX0 + W, 13.0, 1.45)} 1 0 0')
for x, y, c in ((43.5, 10.6, .62), (52.0, 10.8, .34), (46.4, 15.9, .5), (53.6, 15.9, .62), (50.0, 22.6, .34)):
    box(x - .75, y - .16, GH - .75, x + .75, y + .16, GH - .62, 'shelf')
    box(x - .02, y - .02, GH - .62, x + .02, y + .02, GH, 'shelf')
    say(f'strip {R} {f(x - .65, y, GH - .755, x + .65, y, GH - .755)}  0 0 -1  .2  {f(.78 * c, .95 * c, .98 * c)}  8')
light(GX0 - .4, 11.1, 2.7, .9, .65, .3, 7)
box(GX0 - .15, 11.0, 2.75, GX0, 11.2, 2.92, 'white_trim')

say('\n# --- a shed that burns')
for x in (34.0, 37.6):
    for y in (31.0, 34.0):
        box(x, y, 0, x + .22, y + .22, 2.6 if y < 33 else 2.1, 'soot')
box(34.0, 31.0, 2.35, 37.8, 31.18, 2.6, 'soot')
box(34.0, 34.04, 0, 36.2, 34.2, 1.2, 'soot')
for x, y, size in ((35.0, 32.0, 2.6), (36.9, 33.2, 2.2), (34.6, 33.7, 1.7), (10.3, 10.2, 1.5), (30.4, 27.6, 1.2)):
    say(f'fire {R} {f(x, y, 0, size)}')

say('\n# --- red cliffs all around, open where the road leaves')
cliffs(64, 38, 11, gaps=(('w', 14.5, 24.5),))
box(57, 16.4, 0, 64, 22, .015, 'asphalt')

say('\n# --- what happens')
say('group first waits')
say('group second waits')
say('group last waits')
for x, y, yaw, pack in ((31.0, 9.5, 180, 'first'), (33.5, 13.0, 180, 'first'), (42.0, 9.6, 90, 'second'), (53.5, 14.6, 180, 'second'),
                        (38.5, 14.0, 0, 'last')):
    say(f'beast {R} {f(x, y, 0, yaw)} {pack}')
say(f'item {R} revolver revolver {f(17.0, 24.38, FLOOR + .55)} 200 item_revolver')
say(f'item {R} wrench wrench {f(15.2, 14.78, FLOOR + .42)} 65 item_wrench')
say('lock front_door')
say('lock back_door')
say(f'item {R} medallion thing {f(15.45, 15.75, FLOOR + .42)} 60 item_medallion')
say(f'person {R} old_man {f(26.6, 9.0, 0, 0)} old_man waits')
say(f'person {R} elder3 {f(11.3, 8.4, 0, 118)} old_man')
say(f'person {R} cigarette {f(39.27, 8.875, 1.66, 176)} cigarette thing')
say(f'person {R} elder {f(8.7, 10.6, 0, -12)} mechanic')
say(f'person {R} elder2 {f(10.7, 11.9, 0, -100)} old_man')
say(f'person {R} shuttle {f(60.0, 5.0, 12.0, 165)} shuttle waits thing')
say(f'person {R} mary {f(37.0, 9.6, 0, 180)} mary waits')
for name, box_ in (('use_toilet', (12.25, 22.9, FLOOR, 13.0, 23.4, FLOOR + .8)), ('use_tv', (19.42, 12.88, .82, 19.92, 13.62, 1.36)), ('use_fridge', (27.05, 18.45, FLOOR, 27.8, 19.4, FLOOR + 1.8)),
                   ('use_stove', (27.18, 16.8, FLOOR, 27.8, 17.5, 1.13)), ('use_painting', (15.6, 19.9, 1.45, 16.7, 20.0, 2.15))):
    say(f'switch {R} {name} {f(*box_)} again quiet')
light(38.2, 8.5, 2.35, .52, .36, .20, 2.6)  # the lamp by the garage door, on Talon's face
say(f'trigger porch {R} {f(16.9, 9.4, 0, 19.3, 12.0, 2.5)}')
say(f'trigger at_garage {R} {f(36.5, 9.5, 0, 40, 12.5, 2.5)}')
say(f"""on start stand {R} 39.42 8.9 0 176
on start camera {R} 5.4 14.3 11.3 1.0 10.0 10.0 1.15 13.6 11.0 1.1 9.8 10.2 1.2
on start after 1.0 fireside
on fireside speak house_elder elder The sky is wrong tonight. Can you feel it?
on start after 5 watching
on watching camera {R} 7.0 38.25 7.95 1.66 at talon 38.5 8.1 1.66 at talon
on watching after .7 front
on front speak house_front talon It's called a cold front, old man.
on watching after 3.4 thoughts
on thoughts speak house_start talon rec=TBLikePrison01 Same mountains. Same bus that won't start. One of these days I'm getting out of here.
on watching after 6.6 they_come
on they_come camera {R} 4.6 15.0 9.4 .8 at shuttle
on they_come glide shuttle 8.6 9.6 10.6 4.6
on they_come after 1.6 fear
on fear speak house_elder2 elder They have come back.
on they_come after 4.4 light
on light camera {R} 3.6 19.6 8.2 1.5 10.2 10.1 2.2 18.8 8.3 1.4 10.2 10.1 3.4
on light after .25 light1
on light1 taken elder
on light1 after .2 light2
on light2 taken elder2
on light2 after .2 light3
on light3 taken elder3
on light after 3.4 gone_all
on gone_all camera {R} 2.4 38.4 8.0 1.64 at talon 38.5 8.1 1.62 at talon
on gone_all after .7 drops
on drops glide cigarette 39.0 8.86 .06 .45
on gone_all gone elder
on gone_all gone elder2
on gone_all gone elder3
on gone_all glide shuttle 25.0 29.0 9.6 .1
on gone_all after 2.1 boom
on boom blast {R} {f(36.0, 12.5, 1.2)} 5
on boom after .25 night
on night dark
on night after 1.5 at_home
on at_home stand {R} 16.9 18.2 {FLOOR} -140
on at_home place old_man 26.6 9.0 0 0
on at_home gone cigarette
on at_home blast {R} {f(29.5, 24.5, .6)} 4
on at_home after .4 awake
on awake wake
on awake after 1.4 heard
on revolver speak house_gun talon Six rounds. Beats a wrench.
on use_toilet unless toilet aside house_toilet talon Aliens on the lawn. This can wait.
on use_tv unless television aside house_tv talon Three channels. And not one of them mentioned this.
on use_fridge unless fridge aside house_fridge talon Half a burrito. Pretty sure it's older than me.
on use_stove unless stove aside house_stove talon If I'd known we were having company, I still wouldn't have cooked.
on use_painting unless canvas_painting aside house_painting talon Mary picked that one. I just hung it crooked.
on broken toilet aside house_toilet2 talon There goes the deposit.
on broken television aside house_tv2 talon And I still had payments on that.
on heard speak house_heard talon What the hell was that? That came from outside.
on heard after 7 arm
on medallion speak house_medal talon You said they'd come, too. Crazy old man.
on wrench unless revolver speak house_wrench talon A wrench. It'll do, until I get to the revolver in the bedroom.
on wrench unlock front_door
on wrench unlock back_door
on revolver unlock front_door
on revolver unlock back_door
on tried front_door speak house_arm talon I'm not going out there empty-handed. The revolver's in the bedroom.
on tried back_door speak house_arm talon I'm not going out there empty-handed. The revolver's in the bedroom.
on arm unless revolver after .01 arm2
on arm2 unless wrench speak house_arm talon I'm not going out there empty-handed. The revolver's in the bedroom.
on porch bring first
on porch speak house_porch talon Old man! Get away from there!
on porch after 0.95 caught
on caught fall old_man
on dead first after 0.6 mary_runs
on mary_runs camera {R} 3.1 25.2 7.9 1.0 36.0 9.6 1.3 25.6 7.7 1.1 30.0 9.3 1.4
on mary_runs glide shuttle 29.5 9.2 8.4 3.2
on mary_runs run mary {f(29.5, 9.2, 0)}
on mary_runs speak house_mary_calls mary Talon! Run!
on arrived mary camera {R} 4.4 24.9 10.9 .55 29.5 9.2 1.5 24.5 11.1 .55 29.5 9.2 6.6
on arrived mary taken mary
on arrived mary after 4.1 away
on away camera {R} 3.4 25.0 8.8 1.5 at shuttle
on away glide shuttle 61.0 24.0 12.0 3.6
on away after 3.7 lost
on lost gone shuttle
on arrived mary after .5 cry
on cry speak house_mary talon Mary!
on lost after .3 alone
on alone speak house_alone talon She's gone. Whatever that light was, it took her. The bus in the garage. If it still runs, I'm going after them.
on at_garage unless bus_keys speak house_keys talon Keys, keys. Where they always are. Down in the oil pit.
on bus_keys bring second
on dead second speak house_bus talon Now the bus. Before more of them show up.
on dead second bring last
on bus speak house_drive talon Come on, old girl. Hold together.
on bus after 1.6 outside
on outside camera {R} 4.0 62.6 17.4 .9 55.0 13.6 1.2 62.8 18.4 .8 58.0 14.0 1.2
on outside after .8 drive
on drive after 2.8 gone
on gone leave gas_station""")
for i in range(3):
    for j in range(3):
        say(f'on drive break garage_wall{i}{j} 3.5 {f((i - 1) * .8, .6)}')
say(f'spawn {R} {f(16.9, 18.2, FLOOR + 1.7, -140)}')
write('talon_house')
