# How N2O runs

Behaviour of the USA release (N2O.EXE), for rewriting it. State names are those
of `STATE.md`; function names those of `GAME_MAP.md`. Every claim ends with the
function it was read from.

**Marks.** *Live*: seen in the recompiled game with `tools/re/n2o_live.py`.
*Run*: executed with the original code in `tools/re/n2o_emu.py`.
*Read*: matched C or disassembly. *Pseudo*: decompiler output only, consistent
with its callers. A section without a mark is *read*.

**Units.** 512 = one tube segment. Angles are 4096 to a turn. A **lane** is a
position around the wall, 0 to 4095, and is a share of the wall's *length*, not
an angle. "Step" is 1/60 s. World axes are the PS1's: x right, **y down**,
z forward.

## 1. The frame

`main` (800223B0) keeps the whole game block on its stack and loops:

| Order | What | Where |
|---|---|---|
| 1 | `padOld = pad`; read both pads | 80022A88, 8002153C |
| 2 | update and build the draw list, in one call | 80021C9C |
| 3 | wait for one vblank (two in split screen) | 80022C28 |
| 4 | show the previous list, submit this one | 80022C98 to 80022D30 |
| 5 | run a pending level or model load | 80022D74, 80023684 |
| 6 | run a pending memory-card job | 80022D8C |
| 7 | leave the loop if `leave` is set | 80022D94 |

If step 3 returns 259 scanlines or more, the next update gets a doubled step.
Split screen always doubles. The step argument is 0 or 1, and code applies it as
`value << step` or by running a handler twice.

**The port must run single steps.** A doubled step is not the same as two single
ones: `level_step` moves the speed by 1 either way, `objects_step` moves the wave
clock by 4 but hatches once, and a `<<` replaces two rounded moves.

### Update order inside `frame_update_draw` in play

1. `clock += 1`, `spin += 5` unless frozen (`pauseFlags & 0x2DB`).
2. Sound (8004D384).
3. Pause overlay, controller warning.
4. Select+Start held 100 steps returns to the title (80067574).
5. HUD (800292E4, 80029ED0).
6. Pause input (8003BF58).
7. Attract mode only: the computer writes the pad (80027B50).
8. `level_step` (8003F758): all objects including the ships, then speed, then the
   end-of-level test.
9. `view_draw` for each view: camera, visible list, **ship contact and enemy
   recycling**, tube, objects.
10. Weapons HUD, pause effect, help popup.

**Rules hidden in drawing.** Four things happen only while a view is built, so a
renderer rewrite would lose them:

| Rule | Where |
|---|---|
| Ship contact, pickups | 80039E50 (one view), 8003A528 (split) |
| An enemy that passed the ship is moved ahead | same |
| Blue beetles, butterflies and ants shoot | wall-shadow handlers 80038334, 80038288, 8003841C |
| The camera, which decides the 25-ring window all of this uses | 8003F87C |

Several enemies also read their distance from the camera there: the Colorado beetle
wakes only at ring 21 or beyond, and the widow, tarantula, wasp, mosquito, fly,
termite, louse, firefly and last boss all act on it. Proven by running each
handler with the original drawing function (`gen_enemy.py`). In the port all of
this is in `n2o_enemy_seen` and `n2o_enemy_passed`.

Run them in the step, from the 25-ring window, before anything is drawn.

## 2. States

`state` is at game+0x288, `nextState` at +0x289.

| State | Meaning | Leaves to |
|---|---|---|
| 3 | title screen; attract play behind it | 1 when Cross is pressed (8003BF58, 80063CD8) |
| 1 | menus; also the fly-in | 0 when the fly-in ends (80060208) |
| 0 | play | 6 when the level ends, at game over, or at the end of a bonus stage |
| 6 | play goes on while the screen fades to white, `fade += 2`; at 128 | `nextState`, always 5; calls `level_ended` (80065090) |
| 5 | pages between levels | 0 through the fly-in |

`pauseFlags` freezes play without a state change. See `STATE.md` for its bits.

### Menu pages

One function, `menus` (8006761C), draws and runs them all. The current page is at
80090624; 0x1D fades out and 0x1E fades in, 10 per step over 255. The next page
is at 80090628 and the previous one at 8009062C.

| Page | Content | Page | Content |
|---|---|---|---|
| 0 | main menu | 0x10 | save game |
| 1 | options | 0x11 | load game |
| 2 | credits and high scores | 0x12 | load set-up |
| 3 | difficulty and players, one player | 0x13 | sound |
| 4, 6 | choose the start level | 0x14 | game features |
| 5, 0xD | choose and paint the ship | 0x15 | kill bonus |
| 7 | next level, save, continue | 0x16 | enter the bonus stage |
| 8 | controller set-up | 0x17 | high-score name |
| 9 | centre the screen | 0x18 | high-score table |
| 0xA | save set-up | 0x19 | leave to the main menu |
| 0xB, 0xC | level bonus | 0x1A | game complete |
| 0xF | enter codes | 0x1B | save high scores |

*Pseudo*, from the page switch and the text numbers; names of 3, 4, 6 and 0xC
are likely, the rest certain.

## 3. A level

### Start

1. A page or `level_show` (800608F4) sets `request = 0x8000 | stage`.
2. Between frames `level_load` (800234E8) unpacks the tube. Tube = `stage % 15`;
   stages 15 to 29 use the same tube reversed. A bonus stage uses archive entry
   `tube + 15`.
3. `level_reset` (80021980) and `level_init` (80060484) set the values below.
4. Cross on the page starts the tunnel preview (`launch` 4096 falling to 1280);
   its end calls `level_init` again and starts the fly-in with `entry = 1`.
5. Fly-in (800440DC): speed 70, view distance 1280, `entry += 5` per step. When
   `116 - entry / 16` falls below 92, play begins: about 80 steps.

| Setting | Normal | Hard | Easy | Two players on one screen or split |
|---|---|---|---|---|
| Eggs | 39 | 39 | 39 | split: 47 |
| Gap between eggs, clock units (2 per step) | 240 | 210 | 240 | two thirds of it |
| Enemies at once, `maxEnemies` | 4 | 6 | 3 below stage 4, else 4 | 4 shared, 6 split |
| Steps until the drills | 6600 | 5400 | 6840 | one screen: 5400, 4500, 5640 |

(80021980, 80060484, 8006011C.) `split` means `players == 2`; the shorter times
test `players == 1` only.

Speed starts at 35 with a target of 70, but the fly-in sets both to 70.

### Hatching

`waveClock` rises 2 per step. Egg k hatches when the clock passes `gap x (k+1)`
and `alive <= maxEnemies`. While an egg must wait, each waiting egg pulls the
clock back 3, so eggs never bunch up. The boss egg also waits until nothing else
lives, then shows "Beware of BOSS" for about five seconds (80033690, case 0x3A).

An egg then counts 5 steps, then 30, then asks `enemy_spawn` (800321F0) for its
contents. If it is more than 26 rings ahead it first jumps to 32 rings ahead of
the camera. Every spawn sends a coloured stripe down its lane.

Contents, from the stage's row of 16 classes at 8008EFC0:

1. Class = row[`seed >> 10 & 15`], using the level's own random stream.
2. Class 1 (cocoon) becomes class 0 when 48 or more are left.
3. Two spawns per level, chosen at random among the first 32, are mushrooms.
4. The last egg is the boss from stage 3 on: the row's **first** class, marked
   `boss`, with health from the table below, doubled on the second lap. Class 11
   becomes the special type 0x20.

"Hatching order: preset" seeds the stream with 0x1345 stepped `stage` times, so a
stage always has the same eggs (80021980).

### End

`alive` is one more than the number of insects, hatching eggs and larvae. Waiting
eggs and loose coins do not add to it but keep it at 1; it is 0 only when all of
these are gone. Mines, webs, shots and drills do not count. Then `speedTarget` becomes 0, speed falls 1 per step, and at 0
the state becomes 6 (8003F758).

Pages follow in this order: kill bonus, or bonus stage first when the player has
5 awards; then level bonus; then the next stage (80065090, 8006761C). After stage
29 the "game complete" page sets `leave`, and NEW.EXE plays the end movie.

### Drills

From stage 6, after `drillTimer` runs out, a drill appears 26 rings ahead in a
ship's own lane, every 180 steps, 10 fewer each time, never below 70. They stay
where they are (80033690).

## 4. Speed

| Rule | Value |
|---|---|
| Change per step | 1 toward the target |
| Share, 3 or more left | `kills x 83 / population`, whole numbers |
| Share, 2 left / fewer | 91 / 116 |
| Target | `70 + share / 2` |
| Split screen | each kill moves `lead` by 1, to 4 at most; the leader's target drops 11 per point, not below 70, the other gets target + 11 |
| Bonus stage | `70 + kills x 5 / 2 + kills x 5 / 4`, each rounded down |

`population` starts at 40 (48 split), one more than the eggs, and grows with
everything born since. So the tube runs from 70 to
128 units per step: 0.14 to 0.25 segments, or 8 to 15 segments per second
(8003CF7C). Split speeds change by 2 per step (8003F69C).

## 5. The player

`player_step` (80030108). **Speed is not under the player's control.** What
the first decompilation called a throttle is the camera distance.

| Action | Rule |
|---|---|
| Steer, d-pad | lane moves by `turn` per step; no acceleration |
| Steer, stick | `(x - 127) x turn >> 7`; d-pad and stick share one value |
| `turn` | ship constant / perimeter, whole number |
| Direction | right makes the lane smaller |
| While jumping | no steering at all |
| Brake | see below |
| Zoom | `viewDistTarget` moves 16 per step, 512 to 1808; below 512 in one-player play it becomes 256, the cockpit view; from there out it returns to 512. Two players: 768 at least |
| Jump | phase += 83 per step up to 1024, then 63, ends at 2048: 29 steps. Height `256 x sin(phase)` |
| Fire laser | on press, then every 19 steps while held |
| Special weapon | on press; cooldown by weapon |
| Firewall | on press; cooldown 80 |
| Shield | on press; `shieldTime = 4500`, 5 per step: 900 steps |

*Run*: steering, jump, brake and zoom, with the results below. *Live*, tube 0, one
player: 52 lanes per step, the jump phases, 70 units per step, a laser every 19
steps, the ship held near screen line 170.

| Ship | Turn constant | Turn in tube 0 | Brake limit |
|---|---|---|---|
| Mantis | 266666 | 52 | 4000 |
| Angel | 213333 | 41 | 5000 |
| Trident | 293333 | 57 | 3500 |
| Cobra | 320000 | 62 | 2500 |
| Speedcore | 320000 | 62 | 5000 |

**Brake.** Holding it lets the ship fall behind its path position: the rate grows
4 per step up to three quarters of the speed. At the limit it locks until
released back to zero. Letting go turns the rate round by 10 per step until the
ship gains on the path at up to `max(lag / 4, speed + 32)`, twice the speed at
most. Position is `z = path - brakeLag - crashLag`.

**Two ships in one view** push each other when closer than 180 lanes and less
than 400 units apart: one extra `turn` away from the other.

**Limits.** In a bonus stage the lane stays between `rangeMin` and `rangeMax`. In
tube mode 1 the lanes 0x7FA to 0x8CC are blocked while the shape is morphed
(shape number 2 or more). Touching a limit throws a spark.

**Lean.** `lean` gains `strength / 32` against the turn and is held to 20 either
side. The model turns by twice that, in yaw and roll (8005AF88, types 1 and 2).

### Contact and crash

`ship_contact_test` (80039BC0), with d = object lane - ship lane:

| Test | Direct | Graze |
|---|---|---|
| Along the tube | object from 72 to 328 units ahead of the ship | same |
| Across | `abs(d) < 740000 / perimeter` | up to twice that |
| Type 0x08 (cloud) | 1024 units long | |
| Type 0x18 (termite) | `256 + 32 x state` long | |
| Web, 8 sectors | any sector still closed | |

A graze throws a spark and kicks the camera by 100. While jumping, contact with
shots, beetles, widow, tarantula, termite, louse and caterpillar counts as a graze.

A direct hit destroys the object as if shot, then (8003C8B8):

- shielded or just respawned: nothing more;
- bonus stage: the stage ends, without losing a life;
- otherwise: one life, the chains and the bonus counters are lost (the "no bonus
  reset" code keeps the chains); stars stay. The ship is out of action 25 steps, falls back
  as far as the path moves, and is then invulnerable for 150 steps. Except in the
  shared view it is also put 2560 units back at once, and `viewDist` with it, so the
  camera does not jump.

At no lives: "game over" flag, 200 steps, then the name entry if the score ranks,
else the title (8003C5B8, 800647E8).

## 6. Weapons

Lasers move `125 + speed` per step for 80 steps. A laser hits when the enemy is
between 200 units behind and 500 ahead, and `abs(d) < 990000 / perimeter`; that
half width is 193 lanes in tube 0 (80030E94, 8003BB4C, *run*).

Special weapons (8002FA80). "Width" is in laser half widths.

| No. | Shot | Ammo | Cooldown | Moves per step | Width, hits | Notes |
|---|---|---|---|---|---|---|
| 0 | 0x42 lightning, 6 pieces | 5 | 108 | jumps ahead `2000 + 30 x speed` three times | 4 | pieces at 0, -120, -240, 0, 120, 240 lanes |
| 1 | 0x4A zigzag, 2 | 8 | 38 | 2000 every 6 steps, side changes | 1.5 | |
| 2 | 0x43 chain | 10 | 14 | 16-entry table | 1 | then jumps to neighbours, width 16 |
| 3 | 0x51 beam | 10 | 57 | speed + 120 | 1 | goes on through ordinary enemies |
| 4 | 0x5A homing | 7 | 88 | speed + 120 | 1.5 | turns 40 lanes per step, 174 steps |
| 5 | 0x5E disc | 6 | 14 | speed + 120 | 1.5 | stays after a hit; fly into it to get it back |
| 6 | 0x6B, 3 | 8 | 14 | speedTarget + 90 | 1.5 | fan: 0, -45, 45 lanes per step |
| 7, 8 | 0x74, 2 | 15, 4 | 14 | circles at the ship's own z, 60 lanes per step | 1.5 | 72 steps |

Speedcore gets half as much again per crate. Ammo stops at 99. Two weapons can be
held. Every 10th kill drops a crate; it starts 3 rings behind the camera and flies
ahead. If the feature is on, shooting it changes its content.

**Firewall** (type 0x48, 80033690 and 8002E69C). For its first 12 steps
(`timer += 10`, to 128) it moves `speedTarget` per step, then 256. Each
step it destroys everything between 450 units behind and 450 ahead of it, at any
lane. Enemy shots, larva acid and flying butterflies in the window just vanish. It
ends when it leaves the visible window.

## 7. Enemies

Speeds are per step. "+T" adds `speedTarget`, so the insect keeps ahead of the
ship. Boss health doubles from stage 15.

| Class | Type | Insect | Score | Movement and attack | Boss health |
|---|---|---|---|---|---|
| 0 | 09, 0A, 0B | beetle: yellow, red, blue | 100, 200, 300 | 77-step cycle; after a pause picks one of four moves: ahead 23, ahead with 11 or 20 lanes left or right, or ahead 46 (red and blue: 10). Becomes the next colour each time it passes. Blue shoots | 10 |
| 1 | 0D, 0E | cocoon | 150 | 0D circles, 13 lanes; 0E comes 46 back per step. Bursts into two red beetles | 5 |
| 2 | 0C | scorpion | 400 | like the beetle, 31 ahead or 13 lanes; lays up to 5 mines | 20 |
| 3 | 37, 0F | butterfly | 600 | flies, then lands and creeps toward the ship; three hits; shoots | 10, three times |
| 4 | 17 | ants, 5 | 200 | leader weaves; the others keep formation 30 units, 15 lanes per step | 10 each |
| 5 | 11 | mosquito | 100 | 40 lanes sideways in bursts; drops larvae 0x26 when lined up | 10 |
| 6 | 13 | black widow | 400 | speed - 40; closes the tube with a web of 8 sectors every 108 steps | 25 |
| 7 | 10 | wasp | 800 | flies at the ship, 40 back; can be hit only near the wall; shoots | 10 |
| 8 | 16 | tarantula | 400 | 40 back, or 40 lanes; web shot aimed with lead, 45 lanes at most | 10 |
| 9 | 19 | fly | 500 | 20 lanes in 32-step bursts; acid 0x27 | 10 |
| 11 | 12 | Colorado beetle | 1000 | waits; bursts into two spiralling clouds when a ship is within half a ring | see 0x20 |
| 12 | 18 | termite | 800 | 15 lanes; now and then speeds up and joins the lane by lightning | 10 |
| 13 | 14 | ladybug | 250 | homes on the nearer ship, 120 lanes at most, damped; 50 back | 10 |
| 15 | 1D | mushroom | - | target only: see below | - |
| 16 | 2B, 2C | caterpillar, 6 | 400 | head alone can be shot; grows a segment per pass, 17 at most | head 5, others 2 |
| 17 | 1B, 1C | wood louse | 500 | rolls into a ball that cannot be hurt | 15 |
| 19 | 2E, 2F | firefly | 750 | flies along the wall, dazzles | 5 |
| 20 | 20 | last boss | 2000 | homes 30 lanes; five shots in a fan; hides | 25 |

The score column is per kill, before the chain. Mushroom: the 5th hit makes a red one
(1 shield), the 16th a second kind (3 shields), the 36th an extra life. A boss loses
1 per laser hit; a special weapon takes 5, and kills it outright at 5 or less.

**Passing the ship** (80038EF8). An insect behind the camera moves 36 rings on, to
a random lane out of 32 that has no laser within 2 columns, and announces itself
with a stripe. Four types change as they do (beetle, larva to mosquito, ball to
louse, caterpillar grows). Everything else that falls behind is removed.

**Enemy shots.** Type 0x05 moves 53 toward the player. Blue beetle, butterfly and
ants fire only while drawn, when `sub == 0`, `rng & 6 == 6`, and a ship is within
256 lanes (player 1) or 1024 (player 2); then wait 20 draws.

## 8. Score, chain and stars

- **Chain**: the same insect again multiplies its score by the chain length.
  Special weapons use the current chain but do not lengthen it (8003CF7C).
- **Extra life** at 15,000, then at every multiple of 50,000. Score wraps at
  10,000,000 (80027C84).
- **Coins**: each kill drops one if one of six slots is free; the end of a boss drops
  five, worth 4 each. A laser hit raises a coin's worth by 1, to 4. Collecting gives
  100 points and the coins; 999 at most.

A star ("bonus award") comes with each of these. Points are multiplied by how
many of the same bonus the player already has:

| Award | Points | Condition |
|---|---|---|
| Cocoon | 2000 | two cocoons within 300 steps |
| Scorpion | 5000 | 4 mines and a scorpion within 115 steps |
| Ants | 10000 | only leaders killed, to the last |
| Caterpillar | 6000 | the last loose segment |
| Web | 8000 | all 8 sectors opened |
| Widow's offspring | 1000 | touched |
| Mushroom | - | touched |

At most 13 are kept. With 5 or more at the end of a level, the player who has them
enters the bonus stage, which uses them up.

**Bonus stage** (8003F498). Eggs and spinners take turns, 26 rings ahead, at a
random lane inside the edges. First after 60 steps, then after `gap / 4 - gap / 32`
where gap starts at 240 and drops 1 per spawn to 48. Any contact ends it.

**Pages**: 500 points per step of the longest chains together; then 800 per coin,
or 30 coins for a firewall; then 5000 x stage once, for starting there.

**First-level secret**: a chain of 37 on stage 0, one player or shared screen, gives 31,000 points and
the fifth ship (8003CF7C).

## 9. Random numbers

One generator, `x = x * 1509 + 41` in 16 bits, three states:

| State | Seeded | Used for |
|---|---|---|
| `rng` +0x194 | once at start-up from the library's `rand` | everything during play: enemy moves, shots, spark models, new lanes, bonus eggs, crates; also the title logo and the starfield |
| `seed` +0x3C0 | per level, see section 3 | egg lanes and places, mushrooms, classes |
| `rng2` +0x198 | at start-up | nothing |

Because the title logo and drawing code use `rng`, its value in play cannot be
predicted from the seed. Keep the port's drawing off this stream.

## 10. Tube path and cross-sections

*Run* for the whole of `level_parse` on all 30 archive entries, and for
`path_advance`.

### Segment record, 8 bytes

| Byte | Meaning |
|---|---|
| 0 | turn about **x**, signed: positive bends the tube **up** |
| 1 | turn about **y**, signed: positive bends it **right** |
| 2 | roll about z, **doubled** when used |
| 3 | ring scale, 128 = 1; 0 also means 1 |
| 4 low nibble | cross-section shape of this ring |
| 4 high nibble | 0 on the disc; the loader writes the **next** segment's shape here |
| 5-7 | 0 |

One unit is **1/4096 of a turn**. There is no factor of 6.

For ring k, starting from the ring before:

```
M[k] = M[k-1] * Rx(b0) * Ry(b1) * Rz(2 * b2)
centre[k+1] = centre[k] + M[k] * (0, 0, 512)
ring point = centre[k] + M[k] * (x, y, 0) * scale / 128
```

So a segment's turn is applied **before** its own ring is placed. The original
rebuilds the path from the camera each frame, 25 rings at a time, in 4.12
integers that lose a little length; it never closes the loop.

### Division by difficulty (80022E68)

| Case | x and y turns | roll |
|---|---|---|
| Hard, any level | as stored | as stored |
| Normal, levels 0-14 | shift 3 2 2 1 1 0 0 0 0 0 1 1 0 0 0 | shift 1 1 1 0 0 0 1 0 1 0 1 0 0 0 0 |
| Normal, reversed or bonus | as stored | as stored |
| Easy, levels 0-4, 10, 11 | as normal | as normal |
| Easy, levels 5-9, 12-14 | shift 2 | as normal |
| Easy, reversed or bonus | shift 2 | as stored |

Shifts are arithmetic, then **1 is added to a negative result**, whenever either
shift is not 0. A level with shift 0 for x and y but 1 for roll therefore still has
its negative turns moved by 1.

### Reversed tubes

The loader reverses the order of segments and panel rows and keeps the turns'
signs. It flips each tile (`flip ^ 2`), and moves flags and tiles by one row,
because a tile belongs to the space between two rings and a colour to a ring. It
clears byte 7 when that is 0x80.

### Lanes

For each shape the loader builds, per point: distance from the centre, true angle,
facing of the wall, half the edge length. The lane of point i is the length of
shape 0's edges up to it, in 4096ths. **All shapes use shape 0's lanes**, so an
object keeps its place as the shape changes. `perimeter` is shape 0's length.

An object at lane a sits at the interpolated angle and radius of its edge, blended
toward the next ring's shape by its position between them; the ring scale is
blended too (8005A090, 8005A274). It is placed at the ring's frame turned by the
segment's turn times `-(512 - (z & 511)) / 512`, and moved the same part of 512.

A ship hovers 100 units above the wall. Most insects ride 90 above it, the wasp
400 when in flight, the cocoon 170 (8005AF88).

### Tube modes (800234E8, 80033690)

| Tube | Mode | Effect |
|---|---|---|
| 3, or with the water code any forward tube, bonus ones too, except 6 and 9 to 12 | 3 | screen points of each ring wobble: x by sin, y by cos, 8 pixels at most |
| 6 | 2 | shape 14 breathes |
| 9 | 4 | points 1-5 of each ring wobble: a liquid floor |
| 10 | 1 | shape 0 morphs through the other shapes; starfield |
| 11 | 5 | rings 115-146 swing from side to side, and shape 14 breathes |
| 12 | 0 | starfield |

## 11. Wall panels

*Run* (loader) and *read* (`view_draw_1p` 80040D44).

| Byte | Meaning |
|---|---|
| 0-2 | colour of **ring k at point i**. Walls are Gouraud shaded: a panel's corners are the colours of (k, i), (k, i+1), (k+1, i), (k+1, i+1) |
| 3 | bit 7: this panel is open; bit 0: full brightness, no fading (bright signs) |
| 4 | tile, 0-255. **224-255 are animated**, in groups of four, one step on every third step |
| 5 | flip, 0-3 |

Flips are mirrors, not rotations. Texture corners as (u, v), v = 0 at the top of
the 64x31 tile:

| Flip | ring k, i | ring k, i+1 | ring k+1, i | ring k+1, i+1 |
|---|---|---|---|---|
| 0 | 0, 0 | 1, 0 | 0, 1 | 1, 1 |
| 1 | 1, 0 | 0, 0 | 1, 1 | 0, 1 |
| 2 | 0, 1 | 1, 1 | 0, 0 | 1, 0 |
| 3 | 1, 1 | 0, 1 | 1, 0 | 0, 0 |

Distant copies: rings 0-5 use the 64x31 tile. After that the 32x14 tile while
`ring - 3 + speed / 32 < 16`, then a 4x4 one; from ring 19 the panel has one
average colour. Each copy has its own palette.

## 12. Projection, fading and light

| Item | Value | Where |
|---|---|---|
| Screen | 368 x 240; split 512 x 240, 256 each | 80060484 |
| H | 320; lens option 384 narrow, 256 wide. `focus` closes a quarter of the gap per step | 80060484 |
| Centre | 184, 130 one player; 184, 180 cockpit; 184, 120 shared; 128 and 384, 120 split | 8003F87C |
| Vertical half angle at H 320 | tan = 120 / 320, but the centre is 10 lines low | |

**Tube fading is a table, not the hardware's distance cue.** Ring n in front of
the camera is darkened by `f / 4096`, 1 = black (8003996C):

```
base = 2140 + distance to the next ring * 85 / 256 + shake * 16 - dazzle * 128
f(0) = base, f(1) = base - 670, f(2) = base - 1340, f(3) = base - 2010,
f(n) = f(3) + 220 * (n - 3)       black near ring 21
```

The tube is brightest three rings ahead, not at the camera. In the cockpit a
shield adds blue.

**Models.** One with normals is lit and does not fade. One without is not lit and
fades by `1 - 7680 / z` (24 x H; nothing nearer than 7680), DQA -6144, DQB
0x1000000 (80045214). The far colour is black. A boss that was just hit fades
toward (128, 0, 0) instead.

**Light**, set once at start-up (800223B0):

| | Direction | Colour, 1 = 4096 |
|---|---|---|
| 1 | (0, -1, -0.5): from above and behind | (2, 2, 2) |
| 2 | (0, 1, 0): from below | (0.25, 0, 0) |
| 3 | (1, 0, 0): from the right | (0, 0.25, 0) |
| Ambient | | (60, 0, 0) / 256 |

Colours are clamped after the sum. The lights stay fixed to the **camera**
(80059DBC). For the ship they also turn with `z / 2`, and the third
light becomes the engine's yellow glow, `step * 32` straight along the tube
(80059F20).

## 13. Camera

`camera_step` (8003F87C).

1. `viewDist += (viewDistTarget - viewDist) >> 4`. `cameraZ = ship z - viewDist`.
   The eye is a further 224 units back; 400 forward in split views, 600 in attract
   mode.
2. **Chase** (modes 0, 3, 4): roll follows the wall angle under the ship, one
   eighth of the gap per step, at least 1. Pitch is 25 (2.2 degrees). Height:
   `y = previous + 170 - ship's screen y`, that gap halved when positive, and not
   above `200 - wall radius`. So the ship is kept near line 170.
3. **Cockpit** (mode 2): sits at the ship, 100 above the wall plus the jump,
   pitch 125. The roll follows the wall's *facing* at `turn` per step at most.
4. **Shared** (mode 1, or "camera roll: locked"): roll goes to 0. One ship:
   the view shifts only when it leaves x 128-240, y 64-176. Two ships: centred
   between them, and the distance is 16 times their gap on screen, 1536 to 3584.
5. A crash shakes x by a sine of 372 per step for 100 steps, fading over the
   last 32.

The first ring drawn is the one just ahead of the camera; two half-hidden rings
are clipped by hand (8003E9B8). About 24 rings are drawn.

## 14. Split screen

`players == 2` outside a bonus stage. It changes: always two vblanks and a doubled
step; 512-wide screen; cameras 3 and 4; separate speeds with the `lead` balance;
47 eggs, faster; 6 enemies; spawn places picked from whichever view needs them
(80039150, by turns); an object is recycled only when behind both views; pickups,
flashes and life lights per view; sound uses the nearer camera; a centre
bar shows both ships and all eggs (80044F14). Lives, coins, stars and stock are
per player in both two-player modes.

## 15. Not settled

- Pages 3, 4, 6 and 0xC: which is which for one and two players.
- `waspBonus`, `rng2`: written, no use found.
- The rank thresholds and wording of the kill-bonus page.
- The live check covers one run: tube 0, one player, normal, frames 4600 to 5762.
  It confirmed the egg count and clock, 6600 steps to the drills, a crash (one
  life, 2560 units back, camera still, 750 shield units) and the speed targets
  after one and two kills. The recompiled build's own
  watchdog then aborted it after 4.5 s without progress; the machine was overloaded.
  Later tubes, bosses, bonus stages, special weapons, split screen and all menus
  are from reading only.
