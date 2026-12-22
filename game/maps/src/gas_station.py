#!/usr/bin/env python3
"""Writes game/maps/gas_station.p98map, the second level: the gas station, at night.

    python3 game/maps/src/gas_station.py [output file]

[reconstructed] The gameflow paper of 14 July 1998 has level CH1L2: a wrecked bus outside a gas
station, Rico's body and more beasts inside, a trailer park, and a Chevy truck in which the level
ends. That is followed. The signs, the drinks, the ice box and the telephone are pictures made for
this place in 1997-98 (docs/EVIDENCE.md, [Textures]). Every plan, distance and word is ours.
"""
import random

import p98build
from p98build import *

p98build.set_room('road', 0.12)
R, FLOOR = 'road', 0.12
W, H = 78, 58

say('# Written by game/maps/src/gas_station.py. Change that, not this.')
say('# [reconstructed] Chapter 1: the gas station. Events after the 1998 gameflow, plans ours.')
say('version 1')
say(f'sector {R} slate 0 0 0 {W} {H} 16')
materials(VEHICLES)
materials('''asphalt - 2.4 2.4 1 dirt .30 .275 .245
road_line - 2 1 1 plaster .75 .66 .28
concrete - 3 3 1 plaster .50 .50 .47
desert - 3 3 1 dirt .72 .48 .32
cliff - 3.5 3.5 1 rock .86 .50 .34
block_wall - 2.4 2.4 1 stone .66 .66 .62
station_wall - 2 2 1 plaster .72 .70 .60
red_band - 1 1 1 plaster .60 .12 .10
steel_wall - 1.6 1.6 1 corrugated .52 .50 .44
shop_floor wall_ear_wallpapr02.tga .6 .6 .8 tiles .80 .80 .74
plaster_top - 2 2 1 plaster .52 .51 .45
dark_wood - 1.2 .8 1 wood .46 .25 .14
beam - 1.5 .6 1 wood .38 .25 .14
white_trim - 1 1 1 plaster .85 .83 .78
shelf - 1 1 1 metal .42 .43 .46
counter - .8 .8 1 plaster .40 .40 .32
glass - 0 0 1 plaster .10 .15 .18
frame - 1 .5 1 metal .40 .41 .44
sign_gas detail_ear_lettersign2.tga 0 0 1.1 plaster .85 .30 .25
sign_beer detail_ear_lettersign.tga 0 0 1.1 plaster .80 .80 .74
sign_window detail_ear_windowsign1.tga 0 0 1.2 plaster .12 .12 .10
sign_inspect detail_ear_outsidegaragesign.tga 0 0 1 plaster .70 .66 .52
boards_tires detail_ear_paintedwood2.tga 0 0 1 planks .58 .55 .50
boards_flame detail_ear_paintedwood3.tga 0 0 1 planks .58 .50 .46
drinks detail_ear_drinks1.TGA 0 0 1.25 plaster .25 .55 .35
ice_door detail_ear_icedoor.tga 0 0 1 plaster .80 .80 .78
ice_price detail_ear_icedoor2.tga 0 0 1 plaster .80 .78 .60
ice_word detail_ear_icethingmetal2.tga 0 0 1 plaster .80 .60 .58
ice_side detail_ear_icethingmetal.tga 0 0 1 plaster .78 .78 .76
phone_front prop_ear_phone02a.TGA 0 0 1.1 plaster .40 .42 .55
phone_side prop_ear_phone01.TGA 0 0 1.1 plaster .60 .62 .70
towels detail_ear_whopper.tga 0 0 1 plaster .30 .42 .70
batteries detail_ear_batteries.tga 0 0 1.2 metal .14 .14 .15
spray_box detail_ear_carboardboxes1.tga 0 0 1 dirt .7 .5 .38
spray_end detail_ear_carboardend.tga 0 0 1 dirt .7 .5 .38
carton CardbrdBox01sah.bmp 0 0 1 dirt .85 .62 .42
carton_print CardbrdBox03sah.bmp 0 0 1 dirt .85 .62 .42
door_wood WoodDoorInt.bmp 0 0 .75 wood .62 .30 .18
door_steel - 0 0 1 metal .44 .47 .50
vent prop_ear_vent03.TGA 0 0 1 metal .7 .66 .55
trailer_skin - 1.4 1.4 1 corrugated .78 .77 .70
trailer_blue - 1.4 1.4 1 corrugated .42 .55 .62
trailer_in - 2 2 1 planks .52 .42 .30
pump_red - .8 .8 1 plaster .70 .14 .11
drum_paint - 0 0 1 metal .52 .22 .14
soot - 1.4 1.4 1 wood .10 .085 .075
red_boards - 1.2 .6 1 planks .52 .24 .19
hazard_paint - 1 1 1 hazard 1 1 1
bed_cloth - .8 .8 1 cloth .5 .46 .40
fence - 1.6 .8 1 planks .55 .45 .36''')
say(f'look {R} none desert none')
say('unarmed')
say(f'sky {R}  .010 .014 .042  .19 .10 .08  .14 .11 .14  .85 .88 1.22')


def tube(x0, y0, x1, y1, z, r, g, b, radius, wide=.16, out_=(0, 0, -1)):
    say(f'strip {R} {f(x0, y0, z, x1, y1, z)}  {f(*out_)}  {f(wide)}  {f(r, g, b)}  {f(radius)}')


say('\n# --- the road, from west to east')
box(0, 14, 0, W, 22, .02, 'asphalt')
for i in range(15):
    if not 1 <= i <= 3:
        box(1.5 + i * 5.2, 17.93, .02, 4.3 + i * 5.2, 18.07, .024, 'road_line')
box(24, 22, 0, 50, 34, .03, 'concrete')

say('\n# --- the bus, where the drive ended')
bus(7.5, 20.8)
box(18.4, 19.4, 0, 19.3, 22.6, 1.0, 'cliff')
box(18.9, 21.2, 0, 20.2, 23.4, .7, 'cliff')
for x, y, size in ((18.0, 19.9, 1.3), (17.4, 21.6, 1.6)):
    say(f'fire {R} {f(x, y, .02, size)}')

say('\n# --- pumps under a roof')
CX0, CX1, CY0, CY1, CZ = 29, 41, 24, 31, 4.3
box(CX0, CY0, CZ, CX1, CY1, CZ + .55, 'station_wall', b='steel_wall')
for a in ((CX0 - .02, CY0 - .02, CX1 + .02, CY0), (CX0 - .02, CY1, CX1 + .02, CY1 + .02), (CX0 - .02, CY0, CX0, CY1), (CX1, CY0, CX1 + .02, CY1)):
    box(a[0], a[1], CZ + .12, a[2], a[3], CZ + .42, 'red_band')
for x in (31.2, 38.8):
    box(x - .14, 27.3, .03, x + .14, 27.6, CZ, 'white_trim')
box(30.2, 26.6, .03, 39.8, 28.3, .2, 'concrete')
for i, x in enumerate((32.9, 35.0, 37.1)):
    breakable(f'pump{i}', x - .38, 27.12, .2, x + .38, 27.78, 1.75, 'pump_red', 4, 'pump_red', blast=5, s='white_trim', n='white_trim')
    box(x - .3, 27.09, 1.2, x + .3, 27.12, 1.55, 'glass')
    box(x - .3, 27.78, 1.2, x + .3, 27.81, 1.55, 'glass')
tube(31.5, 26, 34.0, 26, CZ - .01, .62, .78, .80, 9)
tube(36.5, 26, 39.0, 26, CZ - .01, .62, .78, .80, 9)
tube(34.0, 29.4, 36.6, 29.4, CZ - .01, .46, .58, .60, 9)
# the price sign by the road
box(26.0, 23.3, 0, 26.2, 23.5, 3.0, 'frame')
box(27.5, 23.3, 0, 27.7, 23.5, 3.0, 'frame')
breakable('price_sign', 25.85, 23.25, 2.3, 27.85, 23.55, 4.3, 'frame', 3, 'white_trim', s='sign_gas', n='sign_gas')
light(26.85, 22.0, 4.6, .55, .52, .44, 4.5)
light(26.85, 24.8, 4.6, .4, .38, .32, 4)

say('\n# --- the building: shop on the west, workshop on the east')
SX0, SX1, SY0, SY1, SH = 26, 38, 35, 44, 3.3   # shop
GX1, GH = 49, 4.6                                # workshop: SX1..GX1
T = .25
box(SX0 + T, SY0 + T, 0, SX1, SY1 - T, FLOOR, 'shop_floor')
box(SX0, SY0 - .9, 0, SX1, SY0, .1, 'concrete')
wall('x', SY0, SY0 + T, SX0, SX1, 0, SH, 'station_wall', 'station_wall', [(28.0, 29.0, 0, 2.3), (30.2, 36.2, .95, 2.35)], 'frame')
wall('y', SX0, SX0 + T, SY0 + T, SY1 - T, 0, SH, 'station_wall', 'station_wall', [], 'frame')
wall('x', SY1 - T, SY1, SX0, SX1, 0, SH, 'station_wall', 'station_wall', [(27.0, 27.95, 0, 2.2)], 'frame')
wall('y', SX1, SX1 + T, SY0, SY1, 0, GH, 'station_wall', 'block_wall', [(41.4, 42.35, 0, 2.25)], 'frame')
box(SX0 - .3, SY0 - 1.0, SH, SX1, SY1 + .2, SH + .2, 'steel_wall', b='plaster_top')
box(SX0 - .32, SY0 - 1.02, SH - .1, SX1, SY0 - 1.0, SH + .3, 'red_band')
for i in range(3):  # the window
    a = 30.2 + i * 2
    breakable(f'shop_glass{i}', a + .05, SY0 + .1, 1.0, a + 1.95, SY0 + .14, 2.3, 'glass' if i != 1 else 'sign_window', 1, 'glass')
    if i:
        box(a - .04, SY0 + .06, .95, a + .04, SY0 + .18, 2.35, 'frame')
box(30.1, SY0 - .06, .85, 36.3, SY0 + T + .05, .95, 'frame')
say(f'door {R} shop_door {f(28.0, SY0 + .1, FLOOR + .005, 29.0, SY0 + .15, 2.295)} {f(28.0, SY0 + .15)} left door_steel')
say(f'door {R} work_door {f(SX1 + .1, 41.4, FLOOR + .005, SX1 + .15, 42.35, 2.245)} {f(SX1 + .1, 42.35)} right door_wood')
say(f'door {R} back_door {f(27.0, SY1 - .15, FLOOR + .005, 27.95, SY1 - .1, 2.195)} {f(27.0, SY1 - .15)} right door_steel')
box(26.4, SY0 - .06, 1.0, 27.4, SY0, 2.0, 'sign_beer')

# inside the shop
tube(28.6, 38.2, 30.6, 38.2, SH - .02, .42, .52, .50, 7)
tube(33.4, 40.0, 35.4, 40.0, SH - .02, .30, .37, .36, 6)
for i in range(3):  # drinks along the back wall
    x = 30.4 + i * 1.3
    breakable(f'cooler{i}', x, SY1 - T - .65, FLOOR, x + 1.28, SY1 - T, FLOOR + 2.2, 'shelf', 3, 'shelf', s='drinks')
light(32.3, 42.2, 1.6, .30, .44, .40, 3.6)
for i in range(3):  # shelves
    y = 37.4 + i * 1.6
    if i == 2:
        y = 40.9
    breakable(f'rack{i}', 31.6, y, FLOOR, 35.4, y + .45, FLOOR + .08, 'shelf', 6, 'shelf')
    for k, z in enumerate((.45, .85, 1.25)):
        breakable(f'rack{i}_board{k}', 31.6, y, FLOOR + z, 35.4, y + .45, FLOOR + z + .04, 'shelf', 3, 'shelf')
        for j in range(4):
            a = 31.75 + j * .92
            kind = ('spray_box', 'carton_print', 'batteries', 'carton')[(i + j + k) % 4]
            breakable(f'goods{i}{k}{j}', a, y + .05, FLOOR + z + .04, a + .62, y + .4, FLOOR + z + .32, 'spray_end' if kind == 'spray_box' else kind, 1, 'carton', s=kind, n=kind)
    for x in (31.6, 35.36):
        box(x, y, FLOOR, x + .04, y + .45, FLOOR + 1.6, 'shelf')
breakable('till_counter', 27.4, 38.6, FLOOR, 28.1, 41.0, FLOOR + 1.0, 'dark_wood', 6, 'dark_wood', t='counter')
breakable('till', 27.5, 39.6, FLOOR + 1.0, 27.95, 40.0, FLOOR + 1.3, 'shelf', 2, 'shelf')
box(26.25, 39.0, 1.3, 26.28, 39.5, 2.2, 'towels')
box(26.25, 40.3, 1.35, 26.28, 41.2, 1.85, 'batteries')
# Rico, on the floor behind the counter
say(f'body {R} {f(26.9, 40.0, FLOOR)} -80')
say(f'item {R} truck_keys thing {f(27.05, 38.75, FLOOR)} 130 item_keys')
# outside, against the front
breakable('ice_box', 36.4, SY0 - .75, .1, 37.8, SY0 - .03, 1.75, 'ice_side', 5, 'ice_side', s='ice_word')
box(36.45, SY0 - .77, .2, 37.08, SY0 - .75, 1.1, 'ice_door')
box(37.12, SY0 - .77, .2, 37.75, SY0 - .75, 1.1, 'ice_price')
breakable('phone', 25.1, SY0 - .6, 0, 25.9, SY0 + .15, 2.2, 'phone_side', 3, 'frame', s='phone_front')
light(25.5, SY0 - 1.1, 2.1, .40, .44, .62, 3.2)
light(33, SY0 - .7, 2.9, .5, .5, .42, 6)

say('\n# --- the workshop')
box(SX1 + T, SY0, 0, GX1, SY1, .03, 'concrete')
wall('x', SY0, SY0 + T, SX1 + T, GX1, 0, GH, 'station_wall', 'block_wall', [(40.2, 47.0, 0, 3.4)], 'frame')
wall('x', SY1 - T, SY1, SX1 + T, GX1, 0, GH, 'block_wall', 'station_wall', [], 'frame')
wall('y', GX1 - T, GX1, SY0 + T, SY1 - T, 0, GH, 'block_wall', 'station_wall', [(42.0, 42.95, 0, 2.2)], 'frame')
box(SX1, SY0 - .2, GH, GX1 + .2, SY1 + .2, GH + .2, 'steel_wall')
box(47.2, SY0 - .04, 1.2, 48.7, SY0, 2.7, 'sign_inspect')
box(GX1, 36.0, .6, GX1 + .04, 38.4, 3.0, 'boards_tires')
box(GX1, 38.8, .6, GX1 + .04, 41.2, 3.0, 'boards_flame')
for a in (40.05, 47.0):  # stripes on the posts of the gate
    box(a, SY0 - .02, 0, a + .15, SY0, 3.4, 'hazard_paint')
# a car lift with nothing on it, its posts and arms
for x in (41.4, 45.6):
    box(x, 39.2, .03, x + .35, 39.6, 3.2, 'pump_red')
    box(x - .5, 38.0, .5, x + .85, 38.2, .62, 'frame')
    box(x - .5, 40.6, .5, x + .85, 40.8, .62, 'frame')
box(41.4, 39.2, 3.2, 45.95, 39.6, 3.4, 'pump_red')
box(38.4, 43.0, 0, 44.5, 43.7, .95, 'dark_wood', t='shelf')
for i in range(4):
    breakable(f'spray{i}', 38.7 + i * .8, 43.2, .95, 39.3 + i * .8, 43.6, 1.25, 'spray_end', 1, 'spray_box', s='spray_box')
for i, (x, y, b) in enumerate(((47.9, 43.2, 4), (47.2, 43.3, 0), (48.2, 36.2, 0), (48.1, 42.4 - 1.2, 0))):
    drum(f'drum{i}', x, y, .03, b)
for i, (x, y, n) in enumerate(((39.0, 36.2, 4), (39.9, 36.0, 2))):
    for k in range(n):
        breakable(f'tyre{i}{k}', x - .36, y - .36, .03 + k * .24, x + .36, y + .36, .27 + k * .24, 'none', 3, 'tyre')
        prop('tyre', x, y, .03 + k * .24, 30 * k, f'tyre{i}{k}')
tube(41.5, 37.4, 43.3, 37.4, GH - .9, .46, .58, .58, 8)
tube(45.2, 42.0, 47.0, 42.0, GH - .9, .34, .42, .42, 7)
for x, y in ((42.4, 37.4), (46.1, 42.0)):
    box(x - .95, y - .12, GH - .89, x + .95, y + .12, GH - .78, 'shelf')
    box(x - .02, y - .02, GH - .78, x + .02, y + .02, GH, 'shelf')
say(f'health {R} {f(SX1 + T, 38.6, 1.4)} 1 0 0')

say('\n# --- the trailer park, east of the station')


def trailer(name, x, y, skin, lit, door_side='s'):
    """A trailer home, 8 by 3 m, on blocks. One room; its door is on the long side."""
    z, h = .5, 2.35
    for bx in (x + .5, x + 7.1):
        for by in (y + .3, y + 2.3):
            box(bx, by, 0, bx + .4, by + .4, z, 'block_wall')
    box(x, y, z, x + 8, y + 3, z + .12, 'trailer_in', b='beam')
    dx = x + 5.0
    hole = [(dx, dx + .95, z + .12, z + 2.05), (x + 1.2, x + 2.6, z + 1.0, z + 1.75)]
    south, north = (hole, []) if door_side == 's' else ([], hole)
    wall('x', y, y + .1, x, x + 8, z + .12, z + h, skin, 'trailer_in', south, 'frame')
    wall('x', y + 2.9, y + 3, x, x + 8, z + .12, z + h, 'trailer_in', skin, north, 'frame')
    wall('y', x, x + .1, y + .1, y + 2.9, z + .12, z + h, skin, 'trailer_in', [], 'frame')
    wall('y', x + 7.9, x + 8, y + .1, y + 2.9, z + .12, z + h, 'trailer_in', skin, [(y + 1.0, y + 2.0, z + 1.0, z + 1.75)], 'frame')
    box(x - .1, y - .1, z + h, x + 8.1, y + 3.1, z + h + .12, skin, b='plaster_top')
    step = y - .9 if door_side == 's' else y + 3
    box(dx - .1, step, 0, dx + 1.05, step + .9, .3, 'fence')
    bx = x + .15
    breakable(name + '_bunk', bx, y + .9, z + .12, bx + .95, y + 2.85, z + .55, 'dark_wood', 3, 'dark_wood', t='bed_cloth')
    breakable(name + '_table', x + 3.0, y + (2.1 if door_side == 's' else .15), z + .8, x + 4.2, y + (2.85 if door_side == 's' else .9), z + .86, 'dark_wood', 2, 'dark_wood')
    if lit:
        light(x + 4, y + 1.5, z + 2.0, *lit, 4.5)
        box(x + 3.85, y + 1.35, z + 2.2, x + 4.15, y + 1.65, z + h, 'white_trim')


trailer('home0', 56.5, 27.0, 'trailer_skin', (.42, .32, .18))
trailer('home1', 57.0, 37.0, 'trailer_blue', None)
trailer('home2', 60.5, 45.5, 'trailer_skin', (.30, .26, .20))
say(f'fire {R} {f(68.5, 42.0, 0, 1.9)}')
say(f'fire {R} {f(53.0, 45.0, 0, .9)}')
box(52.3, 44.4, 0, 53.7, 44.5, .3, 'cliff')
box(52.3, 45.5, 0, 53.7, 45.6, .3, 'cliff')
k = 0
for y in range(24, 46, 2):
    k += 1
    if y in (32, 34):
        continue
    breakable(f'fence{k}', 53.0, y + .02, 0, 53.05, y + 1.96, 1.0, 'fence', 2, 'fence')
# a street lamp and the truck under it
box(66.0, 33.0, 0, 66.16, 33.16, 5.2, 'frame')
box(64.9, 33.03, 5.1, 66.0, 33.13, 5.2, 'frame')
tube(64.95, 33.08, 65.6, 33.08, 5.09, 1.7, 1.4, .85, 14)
pickup(63.0, 31.0, way=1)
say(f'switch {R} truck {f(64.6, 29.6, 0, 66.6, 30.2, 2.0)} needs truck_keys')
say(f'switch {R} truck_other_side {f(64.6, 31.8, 0, 66.6, 32.4, 2.0)} needs truck_keys')

say('\n# --- rock')
cliffs(W, H, 23, (4, 10), gaps=(('e', 13.5, 22.5), ('w', 13.5, 22.5)))

say('\n# --- what happens')
say(f'person {R} shuttle {f(12.0, 9.0, 11.0, 20)} shuttle thing')
for g in ('pumps', 'shop', 'park'):
    say(f'group {g} waits')
for x, y, yaw, pack in ((44.0, 25.0, 180, 'pumps'), (30.0, 33.0, -90, 'pumps'), (17.5, 31.0, -60, 'pumps'), (36.5, 38.3, 180, 'shop'), (46.0, 36.6, 180, 'shop'),
                        (57.0, 41.5, 180, 'park'), (69.5, 36.0, 200, 'park'), (60.5, 43.0, -90, 'park'), (49.0, 24.0, 40, 'park')):
    say(f'beast {R} {f(x, y, .03, yaw)} {pack}')
say(f'group machine waits')
say(f'guard {R} {f(66.2, 36.4, 0, 180)} machine')
say(f'person {R} machine_man {f(66.2, 36.4, 0, 180)} guard')
say(f'person {R} hurt_beast {f(62.6, 36.0, 0, 5)} beast')
say(f'trigger near_pumps {R} {f(22.5, 14, 0, 31, 30, 3)}')
say(f'trigger in_shop {R} {f(26.3, 35.4, 0, 30.5, 43.6, 3)}')
say(f'trigger in_park {R} {f(53.2, 24, 0, 60, 44, 3)}')
for name, box_ in (('use_pump0', (32.52, 27.12, .2, 33.28, 27.78, 1.75)), ('use_pump1', (34.62, 27.12, .2, 35.38, 27.78, 1.75)), ('use_pump2', (36.72, 27.12, .2, 37.48, 27.78, 1.75)),
                   ('use_cooler', (30.4, 43.05, .12, 34.28, 43.75, 2.32)), ('use_till', (27.5, 39.6, 1.12, 27.95, 40.0, 1.42))):
    say(f'switch {R} {name} {f(*box_)} again quiet')
say(f'lock shop_door')
for i in range(3):
    say(f"on use_pump{i} unless pump{i} aside gas_pump talon A dollar nine a gallon. And they call the other guys invaders.")
say("""on start camera road 5.3 27.0 13.2 2.4 17.5 19.8 1.2 25.6 13.6 2.2 18.6 19.6 1.3
on start after 5 look_up
on look_up camera road 5.4 20.4 16.9 1.35 at shuttle
on look_up glide shuttle 72.0 31.0 12.0 6.6
on look_up speak gas_start talon East. They're taking her east. And there goes the bus. Rico's gas station is right up the road.
on look_up after 5.3 gone_east
on gone_east gone shuttle
on near_pumps bring pumps
on use_cooler aside gas_cooler talon Warm. End of the world, and the beer's warm.
on use_till unless till aside gas_till talon Eleven bucks and a button. I'll owe you, Rico.
on broken price_sign aside gas_sign talon Prices are coming down.
on dead pumps unless truck_keys speak gas_front talon Rico should be in there. Front's locked. Closed for invasion, I guess. I'll try the workshop.
on in_shop camera road 4.4 26.75 42.9 1.9 26.95 40.3 .2 26.8 42.2 1.5 26.95 40.2 .25
on in_shop after .8 rico
on rico speak gas_rico talon rec=TBAvenge01 Rico. I'm sorry, man. They're going to pay for this.
on truck_keys speak gas_keys talon Rico's keys. His truck is over at the trailer park.
on truck_keys open shop_door
on truck_keys after 1.5 crash
on crash break shop_glass0 0 3 .5
on crash break shop_glass2 0 3 .5
on crash bring shop
on in_park camera road 6.4 61.3 34.0 1.25 64.8 36.4 1.0 61.8 34.4 1.2 65.4 36.5 1.1
on in_park glide hurt_beast 63.9 36.1 .03 1.8
on in_park after 2.1 spent
on spent speak gas_spent machine Unit is spent.
on in_park after 4.1 puts_down
on puts_down shoot machine_man 63.9 36.1 .5
on puts_down after .22 is_down
on is_down fall hurt_beast
on in_park after 6 tanks
on tanks shoot machine_man 69.5 41.5 .8
on tanks after .5 blows
on blows blast road 69.8 42.0 .8 5
on blows after .35 blows2
on blows2 blast road 72.0 37.0 1.0 5
on blows after 1.1 whisper
on whisper gone machine_man
on whisper bring machine
on whisper bring park
on whisper speak gas_dogs talon They shoot their own dogs.
on dead machine give half_a_gun
on dead machine speak gas_half talon Half a gun. Somebody pulled it in two. I'll hang on to it.
on dead park speak gas_clear talon That's the last of them. Now, the truck.
on truck speak gas_truck talon East, then. The old missile base, and the canyon behind it.
on truck after 3 gone
on truck_other_side speak gas_truck talon East, then. The old missile base, and the canyon behind it.
on truck_other_side after 3 gone
on gone leave missile_base""")
say(f'spawn {R} {f(21.8, 18.6, 1.75, 35)}')
write('gas_station')
