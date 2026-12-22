# What we know about the 1997-98 Prey, and what we do about it

The target is Paul Schuytema and William Scarboro's version (October 1996 to late 1998), built on the program of 1995. The project's owner decided the order in which sources count: the 1995 files, then 1997-98, then, only where both are silent, Human Head's 2006 game for story beats and kinds of places. Things taken from 2006 are marked **[2006]** here and are always our own rooms, models and words, never its files. Every rule in the runtime should either point to a row here or be marked as our own choice.

Sources, all read on 2026-12-21:

- **[Design 5]** "new whole design 5", an undated design document whose schedule starts in autumn 1997. A plan, not a description of finished code. https://duke4ever.altervista.org/prey/textdocs/new%20whole%20design%205.html
- **[Gameflow]** "whole gameflow working july 14". https://duke4ever.altervista.org/prey/textdocs/whole%20gameflow%20working%20july%2014.html
- **[Interviews]** Schuytema and Scarboro interviews collected at https://duke4ever.altervista.org/prey/textdocs.html and https://tcrf.net/Prerelease:Prey_(2006)/1998
- **[Footage]** Descriptions and still frames of the E3 1997 and 1998 videos. https://duke4ever.altervista.org/prey/videos.html

These were read through a summarising tool, so check the original page before relying on fine detail. Of the videos, ten frames of the E3 1998 one were looked at (a 240-line copy on YouTube).
- **[Shots]** Screenshots, seen on 2026-12-22: 17 of 1998 and 22 of 1997 at full size, the others of 1996 and 1997 as small previews. The 1996 ones show Tom Hall's version: dark grey stone rooms, lava, round and octagonal openings. https://duke4ever.altervista.org/prey/screenshots1997.html

- **[Textures]** 70 pictures of this version, which the same site took from the 2001 Duke Nukem Forever build. About half still carry dates from August 1997 to October 1998. They belong to others and are **not in this repository**; the game reads them from the player's disk if they are there. Most are for Chapter 1 (house, garage, gas station). About a dozen are the metal walls and floors seen in the E3 1998 portal room. https://duke4ever.altervista.org/prey/files.html
- **[IMHz 1998]** Interview and live demonstration by Paul Schuytema at E3 1998, 6 minutes, watched on 2026-12-22 with YouTube's automatic captions, so the quotes are approximate. https://www.youtube.com/watch?v=l4jgh3VdNm4
- **[CVG 1997]** Computer and Video Games, issue 190, September 1997, E3 report, read through a summarising tool. Its own engine with real-time shadows and lighting; portals can be put anywhere and seen through, so that a tiny door can lead to an enormous room or outside. https://archive.org/details/Computer_and_Video_Games_Issue_190_1997-09_EMAP_Images_GB
- **[E3 reports]** Blue's News and others on the 1998 demo: https://www.bluesnews.com/articles/e3.html, http://www.matero.net/games/prey/about/news/98june.html
- **[Audio]** 37 recorded lines of Talon (5 August 1998, actor unknown) and 41 of his great-grandfather (John William Galt, 21 April 1998) survive. Used if the player has them: `game/voices.cfg` says which line is spoken when. That choice is ours, made from file names and a rough automatic transcript. Nobody here has listened to them. Talon was to sound 26, heroic at heart, cynical and hard-edged (audition text of October 1997). The files are **not in this repository**. https://duke4ever.altervista.org/prey/audio.html

Not used yet: photographs from an artist's backup CD of January 1998.

| Topic | Evidence | Runtime |
|---|---|---|
| Portals | Invisible geometry that clips the view, can link a room to itself, can be dynamic, used instead of BSP [Interviews]. Dynamic ones are "limited" [Design 5] | Static portals and free-standing "rips" that drift and spin. Portals set in a wall cannot move |
| Which side of a portal | Seen from behind it "doesn't even exist": open from one side only [IMHz 1998] | Done, for sight, walking, shots and sound. The rings around a big one are things and stay visible from behind |
| Shooting through portals | Shown at E3 1998 with a pair of portal mines, through which players could see and shoot their own character [Interviews, Footage] | Done, and it hurts |
| How mines behave | Dropped, not shot: turn to face a direction, drop one, move and turn, drop the second, then activate them as a third step. The portal shows you yourself, and you can shoot yourself through it, with blood on the wall behind [IMHz 1998]. One report calls it "a little circle thingie" thrown into a room [E3 reports]. In 2025 Scott Miller remembered a gun that shoots portals; everything from 1998 shows mines | Right mouse throws one, throws the second, and the third press switches them on: each opens a 2 m rip facing the thrower. The next press closes the pair. Ours are thrown, not dropped |
| Spinning portal | E3 1998 showed a portal inside three gyroscope rings, leading to a public bathroom [Footage] | Spinning rips work. That scene is not recreated |
| Seeing yourself | A floor reflection of Talon was reported from E3 1998 [Interviews] | Player body visible in mirrors and portals. The figure is our own stand-in and does not copy Talon as seen in [Shots] |
| Gravity | Set per room or per level, along with viscosity [Design 5]. Nothing found about gravity flipping or wall walking as a player feature in this version; those belong to 1996 and 2006 | Per room. Viscosity missing |
| Portal and gravity together | Not found | Our choice: linked rooms must agree on "down" |
| Gaits | Walk 3, run 6, sprint 10, crouch 2 ft/s. No firing while sprinting [Design 5] | Done, except crouch |
| Jump | 4 ft high; 5, 12 and 18 ft long by gait [Design 5] | 4 ft high. The lengths do not fit that height under Earth gravity (they need about a third of it), so they are **not met** |
| Ledge grab | Up to 9 ft: hang, shuffle, pull up [Design 5] | Missing |
| Sprint cost | Long sprints drain health [Design 5] | Missing |
| Geometry | Rooms of about 2,000 to 3,000 faces; enemies use stairs [Design 5] | Convex brushes, slopes and stairs. The 0.45 m step and 45 degree limit are our choice |
| Lighting | Radiosity and ray-traced light maps, several per face, plus Gouraud dynamic lights and limited dynamic shadows [Design 5]. "Real-time shadows and lighting" [CVG 1997] | One light map per face: ray-traced lamps plus bounced light. Creatures are Gouraud lit. Explosions light everything around them, one at a time and without shadows. **Switchable lights (several maps per face) and dynamic shadows missing** |
| Light through portals | Not found | Our choice: lamps shine through up to two portals, bounces through up to six |
| Light map detail | Not found | Our choice: a sample every 0.25 m, three bounces, brightness set by eye |
| Textures | 16-bit, 9 mip levels, which implies 256x256 [Design 5] | 256x256, enlarged from 64x64. The older note in this repository saying "low resolution" is not supported |
| Output | 16-bit colour on 3Dfx; up to about 800x600 [Interviews] | 16-bit with dithering by default; `--internal-height=600` |
| Mirrors | Reflective floors [Footage] | Done |
| Destruction | The point of the 1998 demo. Pieces blow up, an explosion knocks a structure over, and whole sets are "utterly destroyable", also with several players [IMHz 1998]. A shot of E3 1997 has balls of fire inside a flat ring with a white edge; another a car thrown into the air beside a blast [Shots] | Explosions with that look, which light the room, throw pieces and people, set off other tanks and reach through a portal. Furniture and boxes break into pieces of their own material. **Missing: walls and floors that break, structures that topple, cars**. Broken lamps go on giving light |
| Chapter 1 | CH1L1: the reservation at night; elders at a fire while a Keeper shuttle lands; Talon at home in dim light, drawing with a wrench, a medallion; an explosion; outside flames, an old man killed, beasts, Mary carried off; the garage with its oil-change pit, the bus keys; the last beast, a crowbar, the bus driven out through the garage wall. CH1L2: the wrecked bus outside a gas station, Rico's body and beasts inside, a trailer park, a Chevy truck. CH1L3: outside the base, the silo, the human section, the old and the new alien section, then a canyon with a Trocaran shuttle; names of places only [Gameflow]. Four shots of the house: kitchen, living room with sloped board ceiling, bathroom with shell wallpaper. Shots dated 13 November 1997 of a workshop with block walls, a checkered floor, yellow and black stripes, pipes and a gallery [Shots] | Four levels in that order: `talon_house`, `gas_station`, `missile_base`, `canyon`. The rooms of the house and the look of the garage follow the shots, with the pictures that survive [Textures]. **Every plan, distance, enemy position and word is ours**, and so is everything that happens in the missile base. The old man is killed and Mary runs and is taken away in front of the player, as the paper has it; it does not say how she is taken, so the green light from the clouds is ours, and so are their looks and words. **Missing: the opening with the elders at the fire and the landing shuttle, driving**. The medallion can be picked up and does nothing yet |
| E3 1997 rooms | One video has two rooms with coloured light, the other a green-lit room with a reflective floor and a two-legged creature [Footage] | Our `e3_97` only borrows the lighting idea |
| Hit locations | Head, torso, arm "etc.": a head hit hurts more, an arm hit less. Armor absorbs per location. Critical hits by chance above a threshold. No numbers [Design 5] | Head, torso, arms and legs on guards. The factors (2, 1, 0.65, 0.65) are our choice. **Armor and critical hits missing** |
| Damage to Talon | In single player he gets no hit locations and no critical hits [Design 5] | Followed: plain damage |
| Health | A meter, with the heartbeat's speed telling the condition. No numbers [Design 5] | Both, beating together. The rates and the 100 points are our choice |
| Healing | Health stations and a droid instead of pickups [Design 5] | Stations on walls: hold E. What they hold (60 points) and how fast is our choice. **The droid is missing** |
| First weapon | Colt Peacemaker: six shots, reloads itself after the sixth, hits after a slight delay, no visible projectile, a second faster mode [Design 5] | Six shots, automatic reload, no projectile, fast mode on F2. The gun on screen is modelled after the real revolver, not after 1997 art. Hits are immediate. Damage and timing are our choice |
| First enemy | Humanoid Guard: a basic grunt that uses technology. No numbers and no looks [Design 5] | An armoured trooper with mask and visor (`game/models/guard.p98model`), carrying the two-barrelled gun. Its looks, health and speed are our own |
| Enemy weapon | Multi-blaster pulse: normal damage and some kinetic punch [Design 5] | A slow glowing bolt that pushes the player. That it is slow enough to dodge is our choice |
| Enemy behaviour | States include stasis, seek, ranged attack while zig-zagging closer, pain, dying, dead [Design 5] | All of these. A short alert before the first shot is our addition. **Hiding, fleeing, groups and melee missing**. Guards have no path-finding: they walk straight to where they last saw the player |
| Being heard | Running footsteps are audible, walking is silent [Design 5, multiplayer] | Used for guards and for what the player hears. Guards notice running within 6 m, which is our choice |
| Sound engine | Toltec Audio Engine; interactive music planned; KMFDM contributed music [Interviews] | Our own small mixer. **No music** |
| Sound and portals | Not found | Our choice: sound takes the shortest way, through up to two portals, and comes from the opening. Walls muffle it |
| Sound effects | No original files used | Built-in synthesized ones, or ElevenLabs ones made from our own prompts. Not recovered Prey sounds |
| Enemies and portals | Not found | Our choice: guards see and shoot through portals, but do not walk through them |
| Death | No single-player rule found | Our choice: the level starts over |
| Lamps | Bright panels and thin neon strips on walls, columns and along the foot of walls, in white, green, blue and yellow [Shots] | Strips on the walls of the 1995 level. Which wall and which colour is our choice |
| Sky | Streaked clouds, orange or red in most shots, blue in one [Shots] | Orange streaked clouds, drawn by our own formula, that also light the level |
| Health meter | A green outline of a body at the bottom left, with a bright bar across it [Shots] | The same idea, drawn by us. That the bar moves and the body turns yellow and red is our choice |
| Portal shape | The E3 portal is round, inside three rings in dull red, violet and brown, with an upside-down room behind it [Shots] | Round, with three rings, two of them turning. The room behind it is not upside down |
| Second weapon | A dark two-barrelled gun in several shots [Shots]. The document has a "multi-blaster": pulses with some kinetic punch, a second laser mode, batteries, louder with stock and barrel fitted [Design 5]. Whether they are the same gun is not known | We treat them as one: key 2, two barrels taking turns, slow visible pulses that push. The battery, rate, damage and self-refilling are our choice, and so are its exact shapes. **Laser mode, parts, sight and battery pickups missing** |
| Beasts | They attack the reservation and wait in the gas station [Gameflow]. No looks, no numbers found | Four-legged, our own creature (`game/models/beast.p98model`): faster than Talon can sprint, weaves as it comes, leaps the last few steps and bites. How hard the fights are was set by letting a simulated player with human reaction times play them (`tests/playthrough.cpp`) |
| Tools | A wrench at home, a crowbar in the garage [Gameflow] | Both hit at arm's length; the crowbar replaces the wrench. Key 3 |
| Brightness | 15 shots of 1997, measured: dark rooms average 28 to 55 out of 255 (kitchen 55, living room 41 and 51, garage 28 to 40, outdoors 35), the bathroom 104 | Our rooms are lit to the same averages; a test keeps them from drifting |
| The 1995 level | Not in the story papers of 1998 at all | A demonstration and test level, not part of the campaign. The project owner's decision |
| Saved games | Nothing found | Ours: F5 and F9, and one by itself at the start of each level |
| Blood | A large streaked stain on the wall behind a dead alien [Shots]; the same after shooting oneself through a portal [IMHz 1998] | Stains on the surface behind whoever is hit, running down walls, and a pool under the dead. Bullet holes and burnt ground are ours |
| Doors | Panelled wooden doors on hinges in the house [Shots] | They swing, with E |
| Tactical nuke | One weapon has a first mode that is "very accurate" and a second one called the tactical nuke [IMHz 1998]. The picture is too small to tell which gun | The second mode of the energy gun (middle mouse or F). That it is this gun, and all its numbers, are our choice |
| Look | Dark rooms with strongly coloured pools of light, detailed worn textures with raised edges, polished floors that reflect partly [Shots]. The 1997 screenshots are dark, with separate pools of light [Footage] | The 1995 level is lit and textured to match; its 64x64 textures are enlarged to 256x256, so their fine detail is invented. | `combat_lab` and the `slate` and `rust` themes aim for that. The place itself is our own |
| Detail | "Hyper-realism": single rooms behind portals with 20 to 30 times the polygons of a Quake 2 view, down to a beer can in Talon's living room, shown on a 266 MHz machine [IMHz 1998] | The house has furniture from models, down to a can on the table. Our shapes |

## Original content

The default level builds on the real November 1995 map, read from the player's own files; see [PROTOTYPE95.md](PROTOTYPE95.md). No build of the 1997-98 version has surfaced as of December 2026, so nothing here can be checked against that version itself.

The other rooms, and all textures, guards and models in this repository, are our own. They are not traced from screenshots, and should not be described as recovered or recreated Prey content.

## Primary restoration validation

[1995-verified] When `PREY_ASSET_ROOT` points to the external protected asset directory, `soft95_parsers` now validates DEMO4.BSP at 2,352 polygons, MACT.WAD at 98 textures, PAL at 768 bytes, COLORMAP at 8,192 bytes, and one DEMO4.BIN light map per polygon. Formats and drawing rules: [PROTOTYPE95.md](PROTOTYPE95.md). These files remain outside Git. The upgraded GPU path consumes the same decoded scene/material data through the shared restoration boundary. [reconstructed] procedural `.p98map` scenes remain development fixtures.
