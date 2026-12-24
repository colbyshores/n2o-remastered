# The game's state

Everything the game remembers sits in one block that `main` (800223B0) keeps on
its stack, 0x8011B160 at run time in the USA release. Functions receive a pointer
to it. This file is its map; `FLOW.md` says what the values do.

- **Status.** *Proven*: read in matched C or instructions, with writer and reader
  agreeing, or run in `tools/re/n2o_emu.py`. *Likely*: one side only. *Guess*: by
  position or value alone.
- **Evidence** is the address of a function that writes or tests the field.
- Offsets not listed are unknown or padding. Bytes 0x17C64 up are buffers: level
  data and drawing packets.
- The tables come from `tools/re/structs.txt`, which also gives Ghidra its types.
  Edit that file, then run `python3 tools/re/n2o_structs.py --state`.

## Formats

| Quantity | Format |
|---|---|
| Position along the tube | 512 per segment, wraps at `tubeLength` |
| Position around the wall ("lane") | 4096 = the wall's whole length, wraps |
| Speed | units per step, 512 = one segment |
| Angles | 4096 = a full turn |
| Matrices | 4096 = 1.0 |
| Colours | 0-255, 128 = unchanged texture |

## Things to know before using the tables

- **Names in older notes that were wrong.** `throttle` (+0x3F0) is the camera
  distance; `currentWeapon` (+0x2F4) is the difficulty; `queuedWeapon` (+0x308) is
  the number of players; `turnAngle` (+0x2544) is ship 1's lane; `scaleFactor`
  (+0x18C) is the wall's length.
- **Globals in the matched C.** Names such as `D_8001D608` are written for another
  program's `$gp`. Add 0x7126C: 8001D608 is 8008E874, the pointer to this block.
- **One pool, overlapping searches.** Shots and effects look for a free slot from
  22 upward and can take enemy slots; enemies start at 32. A full pool silently
  drops the request, and the port must do the same.
- **Order matters.** Slots are stepped in index order. Ships move first, then
  lasers, then shots, then enemies.

<!-- tables -->
## Object: 0x20 bytes

One slot of the 150-slot pool at game+0x252C. Slots 0-1 are the ships, 2-11 and 12-21 the lasers of players 1 and 2, 22-135 (searched as 22+114) shots, effects and popups, 32-135 (searched as 32+104) markers, enemies and pickups, 130-135 coins, 136-147 wall sparks, 148-149 laser hits.

| Offset | Type | Name | Format | Meaning | Status | Evidence |
|---|---|---|---|---|---|---|
| +0x0 | Object pointer | `next` | pointer | next object in the same ring; rebuilt every frame for drawing | proven | 80039E50 |
| +0x4 | u8 | `type` | enum | behaviour and drawing case, table in GAME_MAP.md | proven | 80033690, 8005AF88 |
| +0x5 | u8 | `sub` | per type | shots: bit 0 = owner; enemies: phase bits; coin: 2 x (value - 1) + direction | proven | 80030FB0, 8003BA04 |
| +0x6 | u16 | `flags` | bits | 0x10 active; 0x20 can be hit by lasers; 0x40 can be hit by specials; 0x800 can touch a ship; 0x100 use `a1A` as height; 0x400 ship shielded; 0x2000 ship crashed, no contact; 0x4000 ship not drawn (cockpit); low bits select drawing groups | proven | 80030E94, 80039E50, 80030108 |
| +0x8 | s16 | `timer` | per type | usually a step or phase counter; ships: 25-step crash timer | proven | 80030108 |
| +0xA | u16 | `state` | per type | enemies: low byte = 77-step move clock, high byte = chosen move; marker: hatch time | proven | 8002EF98, 80033690 |
| +0xC | u16 | `model` | TMD index | object number in SHIP.TMD | proven | 80045214 |
| +0xE | u8 | `boss` | flag | 1 = the level boss; 7 while it flashes after a hit | proven | 800321F0, 8003CF7C |
| +0xF | u8 | `health` | integer | boss hits left | proven | 8003CF7C |
| +0x10 | s16 | `a10` | per type | web shot: turn per step; red cloud 0x08: forward speed | likely | 8002E00C, 8002D714 |
| +0x12 | u8 | `a12` | per type | firefly and ladybug boss: visibility countdown | likely | 8002D804 |
| +0x13 | u8 | `view` | bits | split screen: 0x03 seen by view 1/2, 0x0C behind view 1/2, 0x10 recycle, 0x80 stop its sound | proven | 8003A528 |
| +0x14 | s32 | `z` | 1/512 segment | distance along the tube, 0 <= z < tubeLength | proven | 80030108 |
| +0x18 | u16 | `angle` | lane, 4096 = once round | position on the wall: share of the wall's length, not a true angle | proven | 8005A090 |
| +0x1A | u16 | `link` | byte offset | ants: offset of the leader from slot 0 (0 = is the leader); otherwise a height | proven | 8002DF0C |
| +0x1C | s16 | `screenX` | pixels | last projected position | proven | 8005AF88 |
| +0x1E | s16 | `screenY` | pixels | feeds the chase camera and the popups | proven | 8003F87C |

## Player: 0x80 bytes

Two of these at game+0x80 and game+0x100. The ship's place on the wall is in objects[0] and objects[1].

| Offset | Type | Name | Format | Meaning | Status | Evidence |
|---|---|---|---|---|---|---|
| +0x0 | s32 | `step` | units per step | forward speed used this step (drives the engine glow) | proven | 80030108, 80059F20 |
| +0x4 | s32 | `brakeLag` | 1/512 segment | how far the brake has let the ship fall behind | proven | 80030108 |
| +0x8 | s32 | `brakeRate` | units per step | current rate of falling behind | proven | 80030108 |
| +0xC | s32 | `brakeLocked` | flag | brake reached its limit; must return first | proven | 80030108 |
| +0x10 | s32 | `crashLag` | 1/512 segment | distance lost in a crash, given back by a quarter per step, at most 100 | proven | 80030108 |
| +0x14 | u8[4] | `cooldown` | steps | firewall (80), unused, laser (2), special weapon (by type) | proven | 80030108, 8002FA80 |
| +0x18 | s32 | `roll` | -16..16 | bank of the ship while steering, 1 per step | likely | 80030108 |
| +0x1C | s16 | `shieldTime` | 1/5 step | invulnerable while > 0; falls 5 per step; 750 after a crash, 4500 from a shield | proven | 80030108, 8003C8B8 |
| +0x1E | u8 | `ship` | 0-4 | Mantis, Angel, Trident, Cobra, Speedcore | proven | 8003BB4C, 8006665C |
| +0x1F | u8 | `engine` | counter | engine flame animation, -106 per step | likely | 80030108 |
| +0x20 | s16 | `lean` | -20..20 | extra lean, drawn as 2x (yaw, roll) | proven | 8005AF88 |
| +0x28 | s32 | `z` | 1/512 segment | path position before brakeLag and crashLag | proven | 80030108 |
| +0x2C | s32 | `jump` | 0-2048 | jump phase; height is 256 x sin(phase) | proven | 80030108, 8005AF88 |
| +0x30 | u8 | `customPad` | flag | controller configuration 6 is the player's own | likely | 800607C4 |
| +0x31 | u8 | `shields` | count | shields in stock | proven | 80030108, 8003B8BC |
| +0x32 | u8 | `firewalls` | count | firewalls in stock | proven | 80030108, 80063218 |
| +0x33 | u8 | `ammo` | 0-99 | shots left in the selected special weapon | proven | 8003B784 |
| +0x34 | u8 | `weapon` | 0-8 | selected special weapon | proven | 8002FA80 |
| +0x35 | u8 | `ammo2` | 0-99 | the other weapon held | proven | 80030108 |
| +0x36 | u8 | `weapon2` | 0-8 | its type | proven | 80030108 |
| +0x38 | u32 | `brakeLimit` | 1/512 segment | 4000, 5000, 3500, 2500, 5000 by ship | proven | 800607C4 |
| +0x3C | s32 | `turn` | lanes per step | table[ship] / perimeter; table 266666, 213333, 293333, 320000, 320000 | proven | 8003BB4C |
| +0x40 | u32 | `keyBrake` | pad bits | eleven masks, in the order of texts 401-411 | proven | 800607C4 |
| +0x44 | u32 | `keyZoomOut` | pad bits |  | proven | 80030108 |
| +0x48 | u32 | `keySwap` | pad bits | select the other weapon | proven | 80030108 |
| +0x4C | u32 | `keyLeft` | pad bits |  | proven | 80030108 |
| +0x50 | u32 | `keyRight` | pad bits |  | proven | 80030108 |
| +0x54 | u32 | `keyJump` | pad bits |  | proven | 80030108 |
| +0x58 | u32 | `keyZoomIn` | pad bits |  | proven | 80030108 |
| +0x5C | u32 | `keyShield` | pad bits |  | proven | 80030108 |
| +0x60 | u32 | `keyFirewall` | pad bits |  | proven | 80030108 |
| +0x64 | u32 | `keySpecial` | pad bits |  | proven | 80030108 |
| +0x68 | u32 | `keyLaser` | pad bits |  | proven | 80030108 |
| +0x6C | u8 | `cocoonTurn` | 0-1 | which of the two cocoon kill times is replaced next | proven | 8003CF7C |
| +0x6D | u8 | `cocoonBonus` | count | multiplier for the next cocoon bonus | proven | 8003CF7C |
| +0x6E | u8 | `waspBonus` | count | cleared in a crash; its use was not found | likely | 8003C8B8 |
| +0x6F | u8 | `antBonus` | count | 10000 x count | proven | 8003C5D0 |
| +0x70 | s32 | `cameraKick` | 1/4096 turn | decays 24 per step; plus or minus 100 on a wall touch | proven | 800397EC, 80030108 |
| +0x74 | u8 | `caterpillarBonus` | count | 6000 x count | proven | 8003CE88 |
| +0x75 | u8 | `autoZoom` | flag | returning to `zoomTarget` by itself | proven | 80030108 |
| +0x76 | u16 | `zoomTarget` | 1/512 segment | view distance kept between levels | proven | 80065090 |
| +0x78 | u16[2] | `cocoonTime` | clock | times of the last two cocoon kills | proven | 8003CF7C |
| +0x7C | u16 | `lane` | lane | steering result, copied to the object's angle | proven | 80030108 |
| +0x7E | u8 | `webBonus` | count | 8000 x count | proven | 8003CF7C |

## Tally: 0x18 bytes

Two of these at game+0x1E0 and game+0x1F8.

| Offset | Type | Name | Format | Meaning | Status | Evidence |
|---|---|---|---|---|---|---|
| +0x0 | s32 | `score` | integer | wraps at 10,000,000 | proven | 80027C84 |
| +0x4 | s32 | `coins` | 0-999 | "credits" | proven | 80027DF4 |
| +0x9 | u8[7] | `scoreDigits` | digits | for the HUD | proven | 80027C84 |
| +0x10 | u8[3] | `coinDigits` | digits | for the HUD | proven | 80027DF4 |
| +0x14 | u8 | `lives` | count |  | proven | 8003C8B8 |
| +0x15 | u8 | `livesShown` | flag |  | likely | 80027C04 |
| +0x16 | u8 | `stars` | 0-13 | bonus awards; 5 open the bonus stage | proven | 80065090 |

## Game: 0xe4e90 bytes

The block `func_800223B0` keeps on its stack: 0x8011B160 at run time. 0x8008E874 and 0x8008E87C point to it.

| Offset | Type | Name | Format | Meaning | Status | Evidence |
|---|---|---|---|---|---|---|
| +0x0 | u32 | `models` | pointer | SHIP.TMD in memory | proven | 800223B0, 80045214 |
| +0xC | u32 | `holdFire` | flag | non-zero: weapons do not work | likely | 80030108 |
| +0x10 | u32 | `pad` | bits, 1 = pressed | player 1 low half, player 2 high half, PS1 bit order | proven | 8002153C |
| +0x14 | u32 | `padOld` | bits | previous step | proven | 800223B0 |
| +0x18 | u8[4] | `stick1` | 0-255, 127 centre | left x, y, right x, y; the d-pad writes 0 or 255 into left x, y | proven | 8002153C |
| +0x1C | u8[4] | `stick2` | 0-255 | player 2 | proven | 8002153C |
| +0x20 | u8[44] | `helpSeen` | flags | help popups already shown | proven | 80039E50 |
| +0x4C | s32 | `helpCode` | integer | help popup waiting; <= 0 none | proven | 8002CA04 |
| +0x50 | Object pointer | `helpObject` | pointer | what it points at | proven | 80039E50 |
| +0x74 | s32 | `stage` | 0-29 | 0-14 forward, 15-29 the same tubes reversed; 30 = finished | proven | 8006761C |
| +0x78 | s32 | `speed` | units per step | tube speed, moves 1 per step toward speedTarget | proven | 8003F758 |
| +0x7C | s32 | `speedTarget` | units per step | 70 + a share of 58 by kills | proven | 8003CF7C |
| +0x80 | Player[2] | `player` |  |  | proven | 80030108 |
| +0x180 | s32 | `spawnView` | 0-2 | which view the last spawn position favoured | likely | 80039150 |
| +0x184 | s32 | `mushroomB` | spawns | countdown to the second mushroom | proven | 800321F0 |
| +0x188 | s32 | `segments` | 192 or 256 |  | proven | 80022E68 |
| +0x18C | s32 | `perimeter` | units | wall length of shape 0 | proven | 80032AA8 |
| +0x190 | s16 | `cameraRoll` | 4096 = turn | roll of view 1 | proven | 8003F87C |
| +0x192 | u16 | `hitWidth` | lanes | 990000 / perimeter: laser half width | proven | 8003BB4C |
| +0x194 | u16 | `rng` | random | the main random stream | proven | 80033690 |
| +0x198 | u16 | `rng2` | random | seeded, never read by the game | proven | 80021950 |
| +0x19C | u16 | `kills` | count |  | proven | 8003CF7C |
| +0x19E | u16 | `creditTime` | steps | attract-mode logo timer | guess | 8002378C |
| +0x1A0 | u16 | `population` | count | enemies planned plus born | proven | 80021980, 8003CF7C |
| +0x1A4 | u16 | `mines` | 0-50 | scorpion mines alive | proven | 8002E84C |
| +0x1A8 | u16 | `enemiesLeft` | count | eggs and live enemies | proven | 80021980, 8003CF7C |
| +0x1AC | u16 | `shipWidth` | lanes | 740000 / perimeter: ship half width; contact uses twice this | proven | 8003BB4C, 80039E50 |
| +0x1AE | u16 | `viewSegment` | index | ring at the camera, view 1 | proven | 8003F87C |
| +0x1B0 | s16 | `viewToNext` | 1-512 | distance to the next ring | proven | 8003F87C |
| +0x1B2 | s16 | `viewRadius` | units | wall distance under ship 1 | proven | 8003F87C |
| +0x1B4 | s16 | `pulseRing` | rings | light ring running toward the player | proven | 8003573C |
| +0x1B8 | s32 | `viewNextZ` | 1/512 segment | z of the next ring | proven | 8003F87C |
| +0x1BC | s16 | `overTime` | steps | 200 at game over | proven | 8003C5B8, 8002AA54 |
| +0x1BE | s16 | `pauseLook` | 0-2 | wire-frame effect while paused | likely | 8003BF58 |
| +0x1C0 | s16 | `alive` | count + 1 | insects, hatching eggs and larvae, plus 1; stays 1 while eggs wait or coins roll; 0 ends the level | proven | 80033690, 8003F758 |
| +0x1C2 | s16 | `sparkSlot` | 0-11 | next wall-spark slot | proven | 8002FFD8 |
| +0x1C4 | u16 | `attract` | flag | non-zero: the computer flies the ship | proven | 80021C9C |
| +0x1C8 | s32 | `tubeLength` | 1/512 segment | segments x 512 | proven | 80022E68 |
| +0x1CC | s32 | `halfTubeNeg` | units | -segments x 256 | proven | 80022E68 |
| +0x1D0 | s32 | `cameraZ` | 1/512 segment | camera of view 1 | proven | 8003F87C |
| +0x1D4 | s16[3] | `viewTurn1` | 4096 = turn | bend at the camera, for the starfield | proven | 80040D44 |
| +0x1DA | s16[3] | `viewTurn2` | 4096 = turn | the same for view 2 | likely | 80040D44 |
| +0x1E0 | Tally[2] | `tally` |  |  | proven | 80027C84 |
| +0x210 | s32 | `hiScore` | integer | best score for the HUD | likely | 80060484 |
| +0x228 | u16 | `cameraMode` | 0-4 | 0 chase, 1 shared two-player, 2 cockpit, 3 and 4 split views | proven | 8003F87C |
| +0x22A | u16 | `shipsInView` | 1-2 | 2: the ships push each other | proven | 8003F87C, 80030108 |
| +0x230 | u16[2] | `chainType` | object type | last insect shot by each player | proven | 8003CF7C |
| +0x234 | u16[2] | `chain` | count | same insect in a row = score multiplier | proven | 8003CF7C |
| +0x238 | u16[2] | `chainShow` | count and flag | for the HUD | proven | 8002B884 |
| +0x23C | u16 | `pauseFlags` | bits | 1 paused, 2 options open, 4 attract mode, 8 help popup, 0x20 game over, 0x80 controller missing, 0x100 centre-screen page, 0x200 quit question; any of 0x2DB freezes the game | proven | 80021C9C, 8003BF58 |
| +0x24C | s16 | `cameraX` | 1/16 unit | shared camera, sideways | likely | 8003F87C |
| +0x24E | s16 | `cameraY` | units | view 1, up and down | proven | 8003F87C |
| +0x252 | s16 | `centreY` | pixels | projection centre: 130 chase, 180 cockpit, 120 two players | proven | 8003BC10, 80030108 |
| +0x254 | s16 | `ticks` | steps | object clock | proven | 80033690 |
| +0x256 | u16 | `tileTimer` | 1/2 step | animated wall tiles step when it reaches 5 | proven | 80033690 |
| +0x258 | u8[28] | `mineKills` | 2 x 14 bytes | count, bonus, index, 5 times | proven | 8003CCFC |
| +0x278 | s16 | `tubeMode` | 0-5 | wall animation of the level | proven | 800234E8, 80033690 |
| +0x27C | u16 | `frame` | frames |  | proven | 800223B0 |
| +0x27E | u16 | `antGroup` | 0-255 |  | proven | 800321F0 |
| +0x280 | u16 | `shake` | steps | 100 at a crash | proven | 8003C8B8, 8003F87C |
| +0x282 | s16 | `shakePhase` | 4096 = turn | +372 per step | proven | 8003F87C |
| +0x284 | s32 | `dazzle1` | 0-64 | brightens the tube, view 1 (laser, explosions) | proven | 8003996C |
| +0x288 | u8 | `state` | 0,1,3,5,6 | see FLOW.md | proven | 80021C9C |
| +0x289 | u8 | `nextState` | state | entered when the fade ends | proven | 80021C9C |
| +0x28A | u8 | `fade` | 0-128 | +2 per step in state 6 | proven | 80021C9C |
| +0x28C | s32 | `autopilot` | 0-2 | title and attract mode: no scoring | proven | 80060930, 80027C84 |
| +0x290 | s32 | `split` | flag | split screen | proven | 80060484 |
| +0x294 | s16 | `cameraRoll2` | 4096 = turn | view 2 | proven | 8003F87C |
| +0x296 | s16 | `viewRadius2` | units | view 2 | proven | 8003F87C |
| +0x298 | s32 | `cameraZ2` | 1/512 segment | view 2 | proven | 8003F87C |
| +0x29C | s16 | `viewToNext2` | 1-512 | view 2 | proven | 8003F87C |
| +0x2A0 | s32 | `viewNextZ2` | 1/512 segment | view 2 | proven | 8003F87C |
| +0x2AA | s16 | `cameraY2` | units | view 2 | proven | 8003F87C |
| +0x2AC | u32 | `viewSegment2` | index | view 2 | proven | 8003F87C |
| +0x2B0 | s32 | `clock` | steps | stops while paused | proven | 80021C9C |
| +0x2B8 | u32 | `padSaved` | bits | the player's pad during attract mode | proven | 80021C9C |
| +0x2BC | s32 | `killsToCrate` | 0-9 | every 10th kill drops a weapon crate | proven | 8003CF7C |
| +0x2C0 | s32 | `spin` | 1/5 step | menu animation clock | proven | 80021C9C |
| +0x2C4 | s16[2] | `flashAt` | pixels | centre of the weapon flash | proven | 8003B784 |
| +0x2C8 | u32 | `options` | bits | 0x07 pad 1 missing, 0x38 pad 2 missing | proven | 8002153C |
| +0x2CC | u32 | `webHit` | bit, sector << 16 | which of the web's 8 sectors was hit | proven | 80030E94 |
| +0x2D0 | s32 | `flash` | 0-2 | weapon pickup screen flash | proven | 80040D44 |
| +0x2D4 | u32[2] | `shipModel` | pointer | recoloured ship models | proven | 8006D3BC |
| +0x2DC | u32[2] | `shipLoaded` | TMD index |  | proven | 8006D3BC |
| +0x2E4 | u32 | `modelFile` | pointer |  | likely | 80023684 |
| +0x2E8 | s32 | `larvae` | count | mosquito larvae alive | proven | 80033690 |
| +0x2EC | s32[2] | `skipBonus` | integer | bonus for starting at a later level: 5000 x stage | proven | 80063C14 |
| +0x2F4 | s32 | `difficulty` | 0-2 | 0 normal, 1 hard, 2 easy | proven | 8006761C, 80060484 |
| +0x2F8 | s32 | `entry` | 1/5 step | tube entry animation, starts at 1, play begins at 400 | proven | 800440DC |
| +0x2FC | s32 | `launch` | 0-4096 | tunnel preview flying to the entry | proven | 8006761C |
| +0x300 | s32 | `launchSpeed` | units per step | 195 falling to 70 | proven | 8006761C |
| +0x304 | s32 | `launchZ` | 1/512 segment |  | proven | 800440DC |
| +0x308 | s32 | `players` | 0-2 | 0 one player, 1 two players on one screen, 2 split screen | proven | 80060484 |
| +0x30C | s32 | `floorLane` | lane | lowest point of shape 0: where a ship starts | proven | 80022E68, 800608D4 |
| +0x310 | u8 | `selectable` | flag | bonus weapons can be changed by shooting | proven | 8003CF7C |
| +0x311 | u8 | `cheatNoReset` | flag | bonuses survive a crash | proven | 8003C8B8 |
| +0x312 | u8 | `cheatWater` | flag |  | proven | 800234E8 |
| +0x313 | u8 | `cheatBonus` | flag | bonus stage with any star | proven | 80065090 |
| +0x314 | u8 | `cheatFirewalls` | flag |  | proven | 80030108 |
| +0x315 | u8 | `cheatWeapons` | flag |  | proven | 80030108 |
| +0x316 | u8 | `cheatLives` | flag |  | proven | 8003C8B8 |
| +0x317 | u8 | `cheatLevels` | flag |  | proven | 8006761C |
| +0x319 | u8 | `cardRequest` | code | memory-card job | proven | 800223B0 |
| +0x31A | u8 | `pauseOwner` | player |  | proven | 8003BF58 |
| +0x31C | s32 | `mushroomA` | spawns | countdown to the first mushroom | proven | 800321F0 |
| +0x320 | u32 | `request` | bits | 0x8000 + stage: load that level; 0x4000: reload the models | proven | 80023684 |
| +0x324 | s32 | `caterpillars` | count | segments alive, new ones stop at 17 | proven | 80033690, 800395A8 |
| +0x328 | s32 | `drillTimer` | steps | time until the drills come | proven | 80033690, 8006011C |
| +0x32C | s32 | `dazzle2` | 0-64 | view 2 | proven | 80031FA8 |
| +0x330 | s16 | `eggsLeft` | count | markers not hatched | proven | 800321F0 |
| +0x332 | u16 | `eggsTotal` | count | for the HUD bar | proven | 80021980 |
| +0x334 | s32 | `drillGap` | steps | 180, then 10 less each time, not below 70 | proven | 80033690 |
| +0x338 | s32 | `drillsOn` | flag |  | proven | 80033690 |
| +0x33C | s32 | `waveClock` | half steps | +2 per step; markers hatch by it | proven | 80033690 |
| +0x346 | u16 | `hudHide1` | pixels | 58 = player 1's HUD off screen | likely | 80060484 |
| +0x34A | u16 | `hudHide2` | pixels | player 2 | likely | 80060484 |
| +0x34C | s32 | `tutorial` | 0-2 |  | proven | 8006761C |
| +0x350 | s32 | `helpSaved` | integer |  | proven | 80063D58 |
| +0x358 | u8[2] | `padType` | 4 or 7 | digital or analog | proven | 8002153C |
| +0x35A | u8[4] | `rumble` | 2 x (time, kind) |  | proven | 8003C8B8 |
| +0x35E | u8 | `rollLocked` | flag | camera roll option; 1 forces camera mode 1 | proven | 8003F87C |
| +0x35F | u8 | `lens` | 0-2 | normal 320, narrow 384, wide 256 | proven | 80060484 |
| +0x360 | s32 | `padWarning` | flag | controller message shown | proven | 80062E7C |
| +0x364 | s32 | `noRumble` | flag |  | proven | 8003C8B8 |
| +0x368 | u16 | `bonus` | 0-2 | bonus stage: which player flies it | proven | 80064528 |
| +0x36C | s32 | `rangeMin` | lane | edges of the open bonus tube | proven | 80022E68 |
| +0x370 | s32 | `rangeMax` | lane |  | proven | 80022E68 |
| +0x374 | s32 | `pickupTimer` | steps | bonus stage | proven | 8003F498 |
| +0x378 | s32 | `pickupGap` | steps | bonus stage | proven | 8003F498 |
| +0x37C | s32 | `shipCount` | 4 or 5 |  | proven | 8006761C |
| +0x380 | u32 | `bonusStage` | stage, bit 15 |  | proven | 8006761C |
| +0x384 | u16 | `fallTimer` | steps | end of a bonus stage | proven | 8004C528 |
| +0x386 | u16 | `fallNote` | pitch | falling sound | likely | 8004C528 |
| +0x388 | s32[2] | `killBonus` | integer | 500 x chain total | proven | 80063E58 |
| +0x390 | s32 | `lampsOn` | flag | corner lights | likely | 800280EC |
| +0x394 | s32 | `scoreEntry` | 0-2 | player who made the high-score table | proven | 800647E8 |
| +0x398 | u16 | `leave` | flag | end the program: play the end movie | proven | 800223B0 |
| +0x39A | u16 | `leaveSteps` | steps |  | proven | 8006761C |
| +0x39C | s32 | `bossCountdown` | spawns | the last-but-one egg is the boss | proven | 80021980, 800321F0 |
| +0x3A0 | s32 | `focusTarget` | projection H | from `lens` | proven | 80060484 |
| +0x3A4 | s32 | `focus` | projection H | moves a quarter of the way per step | proven | 80021C9C |
| +0x3A8 | s16 | `rollNow` | 4096 = turn |  | likely | 8003F87C |
| +0x3AA | s16 | `stars3d` | flag | levels 10 and 12 draw a starfield | proven | 800234E8, 80071B90 |
| +0x3AD | u8 | `randomEggs` | flag | hatching order: 0 preset, 1 random | proven | 80021980 |
| +0x3B4 | s32 | `loaded` | flag | game came from a save | likely | 8006761C |
| +0x3B8 | s32[2] | `advance` | units | distance moved this step, bonus stage | proven | 80030108 |
| +0x3C0 | u16 | `seed` | random | second random stream: eggs and what hatches | proven | 80021980, 8002D534 |
| +0x3C4 | s32 | `loadedLevel` | key | tube in memory, bit 6 = reversed | proven | 800234E8 |
| +0x3C8 | s32 | `allowDrills` | flag | stage >= 6 | proven | 8006011C |
| +0x3CC | s32 | `allowBoss` | flag | stage >= 3 | proven | 8006011C |
| +0x3D0 | s32 | `screenWidth` | 368 or 512 |  | proven | 80060484 |
| +0x3D4 | s32[2] | `speedTargetSplit` | units per step |  | proven | 8003CF7C |
| +0x3DC | s32[2] | `speedSplit` | units per step |  | proven | 8003F6EC |
| +0x3E4 | s32 | `lead` | -4..4 | split-screen speed balance | proven | 8003CF7C |
| +0x3E8 | s32[2] | `viewDist` | 1/512 segment | camera distance now | proven | 8003F87C |
| +0x3F0 | s32[2] | `viewDistTarget` | 1/512 segment | camera distance asked for: 256 cockpit, else 512-1808 | proven | 80030108 |
| +0x3F8 | s32 | `spawnTurn` | counter | alternates spawns between split views | proven | 80033690 |
| +0x3FC | u32 | `maxEnemies` | count | 3, 4 or 6 | proven | 80060484 |
| +0x400 | s32 | `viewDrawn` | 0-2 | view being drawn | proven | 80040D44 |
| +0x404 | u16[2] | `lifeFlash` | steps | rainbow tube after an extra life, 120 | proven | 80027C04 |
| +0x408 | u32 | `scoreFlags` | bits | players still to enter the high-score table | proven | 8006464C |
| +0x40C | u32 | `bossWarning` | counter | "Beware of BOSS" before the last eggs | proven | 80033690 |
| +0x414 | s32 | `bossHealth` | hits |  | proven | 800321F0 |
| +0x418 | s32 | `bossDamage` | hits |  | proven | 8003CF7C |
| +0x41C | s32 | `bossActive` | flag |  | proven | 800321F0 |
| +0x420 | s32 | `quitHold` | steps | Select + Start held 100 steps quits | proven | 80067574 |
| +0x424 | u16 | `quitChoice` | bits |  | proven | 8002A7C4 |
| +0x426 | u16 | `quitFade` | 0-128 |  | proven | 8002A7C4 |
| +0x434 | u8[256] | `text` | string | scratch text | proven | 8003C4D0 |
| +0x534 | u8[4096] | `ring` | 16 x 256 bytes | per cross-section tables, see below | proven | 80032AA8, 80032D54 |
| +0x15B4 | u32[832] | `nearPanel` | 26 rings x 16 x 8 bytes | the 25 visible rings after fading and light effects | proven | 8003996C |
| +0x23B4 | u32[32] | `ringList` | pointers | objects of each visible ring | proven | 80039E50 |
| +0x24C0 | u8[34] | `padRaw1` | controller packet |  | proven | 8002153C |
| +0x24E8 | u8[34] | `padRaw2` | controller packet |  | proven | 8002153C |
| +0x250A | u8[32] | `sweep` | 8 x 4 bytes | coloured stripes: colour, column, z / 512 units | proven | 800357E4, 80035978 |
| +0x252C | Object[150] | `objects` |  |  | proven | 80033690 |
| +0x37EC | s16[512] | `shapes` | 16 x 16 x (x, y) | cross-sections, file bytes x 8, y down | proven | 80022E68 |
| +0x3BEC | u32[512] | `uvNear` | 256 x 2 words | tile number to 64x31 texture; 224-255 animate | proven | 80022E68, 80033690 |
| +0x43EC | u32[512] | `uvFar` | 256 x 2 words | the 32x14 copies | proven | 80040D44 |
| +0x4BEC | u32[256] | `uvTiny` | 256 words | 4x4 copies | proven | 80040D44 |
| +0x4FEC | u32[512] | `segment` | 256 x 8 bytes | turns x, y, z; ring scale; shape and next shape | proven | 80022E68, 800407E8 |
| +0x5FEC | u32[8192] | `panel` | 256 x 16 x 8 bytes | colour, flags, tile, flip | proven | 80022E68, 80040D44 |
| +0x15FEC | u8[3644] | `draw0` |  | draw buffer 0: environment, ordering table | proven | 800223B0 |
| +0x16E28 | u8[3644] | `draw1` |  | draw buffer 1 | proven | 800223B0 |
<!-- /tables -->

## Object slots

| Slots | Used for | Found by |
|---|---|---|
| 0, 1 | ships | fixed |
| 2-11, 12-21 | lasers of player 1, 2 | 8002F968, 8002F9F4 |
| 22-31 | enemy shots 0x05, 0x07; fireflies' lights; spray | count 10 from 22 |
| 22-79 | fragments from kills | count 58 from 22 |
| 22-135 | special shots, firewall, explosions, popup letters | count 114 from 22 |
| 32-70 or 32-78 | eggs at level start | 80021980 |
| 32-129 | larvae, web shots, clouds, dust | count 98 from 32 |
| 32-135 | enemies, crates, drills, webs, bonus eggs | count 104 from 32 |
| 80-129 | mines | count 50 from 80 |
| 130-135 | coins | count 6 from 130 |
| 136-147 | sparks, in turn | 8002FFD8 |
| 148, 149 | laser hit flashes of player 1, 2 | 800355AC |

## Object types

| Type | What | Type | What |
|---|---|---|---|
| 01, 02 | ships | 32 | web, open sectors in `sub` |
| 03, 04 | lasers | 33 | widow's offspring |
| 05 | shot of a beetle, butterfly or ant | 34 | tarantula's web shot |
| 07 | shot of a wasp | 36 | laser hit flash |
| 08 | cloud of a Colorado beetle | 37 | butterfly in flight |
| 09, 0A, 0B | beetle: yellow, red, blue | 38 | caterpillar bursting |
| 0C | scorpion | 3A | egg waiting |
| 0D, 0E | cocoon, circling or falling | 3B, 3C | egg hatching |
| 0F | butterfly on the wall | 3D, 3E, 3F | beetle, cocoon, scorpion dying |
| 10 | wasp | 40 | mine bursting |
| 11 | mosquito | 41 | wall spark |
| 12 | Colorado beetle | 42, 43 | weapons 0, 2 |
| 13 | black widow | 45, 47, 4B | ship crash: blast, pieces, ring |
| 14 | ladybug | 46 | glow of a crash |
| 16 | tarantula | 48 | firewall |
| 17 | ant | 49 | letter of a flying message |
| 18 | termite | 4A | weapon 1 |
| 19 | fly | 4C | coin taken |
| 1B, 1C | wood louse, open or rolled up | 4D | boss hit |
| 1D | mushroom | 4E, 4F | butterfly dying, hurt |
| 1E | termite's lightning, drawing only | 51, 5A, 5E | weapons 3, 4, 5 |
| 20 | last boss | 52, 5B, 68, 69, 6C | weapon hits |
| 21 | its shots | 53-5D, 5F-65, 6E-75 | insects dying, spray, rings |
| 23 | mine | 57 | muzzle flash |
| 24 | coin | 66 | weapon 5 waiting to be collected |
| 25 | weapon crate | 67 | crate shot |
| 26 | mosquito larva | 6B, 74 | weapons 6, and 7 and 8 |
| 27 | fly's acid | 6D | termite dying, still moves |
| 28 | bonus-stage spinner | 6F | dust of a rolling louse |
| 2A | bonus-stage egg | 72 | drill or web shattering |
| 2B, 2C, 2D | caterpillar: head, body, loose | 73 | bonus stage's far end, drawing only |
| 2E, 2F | firefly, on the wall or flying | | |
| 30 | firefly's light | | |
| 31 | drill | | |

Steps: 80033690. Drawing: 8005AF88. Wall light: table filled by 8003B210.

## Cross-section tables

`ring` holds 16 of these, 256 bytes each, 16 numbers per row (80032AA8, 80032D54).

| Offset | Meaning |
|---|---|
| +0x00 | distance of point i from the centre |
| +0x20 | facing of the edge from point i-1 to point i |
| +0x40 | true angle of point i, `atan2(x, y)`, 0 = straight down |
| +0x60 | half the length of that edge |
| +0x80 | minus the change of angle along the edge |
| +0xA0 | change of lane along the edge |
| +0xC0 | lane of point i, 17 entries; always shape 0's |

## Data tables in N2O.EXE

| Address | Content |
|---|---|
| 8008EFC0 | insect classes, 30 stages x 16 |
| 8008F4AC | shots per crate, 9 weapons: 5 8 10 10 7 6 8 15 4 |
| 8008F4D8 | turn constants, 5 ships |
| 80090448 | brake limits, 5 ships |
| 800903C8 | controller set-ups, 12 bytes each: low 4 bits = action + 1 |
| 80090428 | the 12 pad buttons of those bytes: L2, L1, Up, Left, Right, Down, R2, R1, Triangle, Square, Circle, Cross |
| 800909F4 | bonus for the start level, 5000 x stage |
| 8008ED64 | formation of the ants |
| 8008EEC8 | lanes of weapon 0's six pieces |
| 8008E780, 8008E7C0 | light directions, light colours |
| 80085D9C | sine and cosine, 4096 pairs |

Default set-up: L1 brake, R2 zoom out, L2 zoom in, Up select weapon, Left and
Right steer, R1 jump, Triangle shield, Square firewall, Circle special weapon,
Cross laser.
