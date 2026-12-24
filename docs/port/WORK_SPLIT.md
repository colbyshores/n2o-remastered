# Dividing the rewrite

Seven modules. **Module 1 comes first**; 2 to 7 can then be written at the same
time against its headers. NEW.EXE needs nobody: it is the movie player.

```
        1 base  (state, tables, random, lanes, path, pool, events)
          |
   +------+------+--------+---------+--------+
   2 ship   3 weapons   4 enemies   5 rules   6 view   7 menus
```

| Module | Files | Size of the original, bytes | Risk |
|---|---|---|---|
| 1 base | `state.h state.c tables.c lane.c path.c pool.c level.c` | about 7,000 | low, mostly verified |
| 2 ship | `ship.c camera.c` | about 9,500 | camera feel |
| 3 weapons | `weapon.c shot.c firewall.c` | about 6,500 | hit windows |
| 4 enemies | `spawn.c enemy.c recycle.c` | about 11,000 | widest; many small state machines |
| 5 rules | `step.c kill.c pickup.c bonus.c attract.c popup.c` | about 15,000 | joins everything |
| 6 view | `view.c place.c walls.c effects.c hud.c` | about 60,000, mostly replaced | visual match |
| 7 menus | `menu.c pages.c options.c save.c text.c sound_events.c` | about 45,000 | size |

## Rules for every module

- One writer per field. Another module changes it only through a call listed here.
- No module draws. Each step leaves state; module 6 turns two states into a draw
  list. What the original did only "while drawing" now runs in the step
  (`FLOW.md` section 1).
- Every function takes `game *g`. No file-level state. That is what netplay,
  saving and the differential tests need.
- Whole-number state stays whole. Positions that are shown are `float`, made from
  the integer once per step for the renderer (`SPEC.md` 4.1).
- A step is never doubled. Ignore `<< step` in the original.
- Use `g->rng` only where the original used it in a rule. Effects get their own
  generator.
- Expected values for tests come from `tools/re/n2o_emu.py`, which runs the
  original function on a state you build.

## Module 1: base (first)

**Functions.** 80021950, 80021980, 80022E68, 80023678, 8002D4F0, 8002D534,
800329F4, 80032AA8, 80032D54, 80032FDC, 80033144, 80033258, 80033580, 80033608,
8003BB4C, 8003F1BC, 8003F3A0, 8005670C, 800566D4, 8005A36C, 80040AEC, 8008DAEC.

**Owns.** The `game` struct, the constant tables, `rng`, `seed`, segments, rings,
shapes, panels, `perimeter`, `hitWidth`, `shipWidth`, `rangeMin`, `rangeMax`,
`tubeMode`, `request`, object allocation.

**Calls.** Nothing in other modules.

```c
/* state.h */
typedef struct n2o_object {
    uint8_t type, sub, boss, health, view, a12;
    uint16_t flags, state, link;
    int16_t timer, model, a10;
    int32_t z;                      /* 512 per segment */
    uint16_t lane;                  /* 0-4095 */
} n2o_object;
typedef struct n2o_game n2o_game;   /* players[2], tally[2], objects[150], level, rules, view */

uint16_t n2o_rand(n2o_game *g);
uint16_t n2o_seed_next(n2o_game *g);
n2o_object *n2o_object_new(n2o_game *g, int first, int count);     /* NULL when full */
int32_t n2o_wrap(const n2o_game *g, int32_t z);
int32_t n2o_ahead(const n2o_game *g, int32_t from, int32_t to);    /* 0 .. tubeLength-1 */

/* level.h */
bool n2o_level_load(n2o_game *g, int stage, int bonus, int difficulty);
void n2o_level_reset(n2o_game *g);
void n2o_level_animate(n2o_game *g);                               /* tube modes */

/* lane.h and path.h: floats, for whoever shows something */
typedef struct { float angle, radius, facing; } n2o_wall;
n2o_wall n2o_wall_at(const n2o_game *g, float z, float lane);
typedef struct { n2o_vec3 pos, right, up, fwd; } n2o_frame;
n2o_frame n2o_path_at(const n2o_game *g, float z);

/* events.h: one queue per step, read by sound, rumble, effects and HUD */
typedef struct { uint8_t kind, who, a; int16_t b; int32_t z; uint16_t lane; } n2o_event;
void n2o_emit(n2o_game *g, n2o_event e);
```

The event queue replaces the direct sound calls (8004C110 to 8004DB58), the rumble
bytes, screen flashes, and most effect-only objects. An effect object that does no
harm and is never counted becomes an event; check the type table in `STATE.md`.
It must not take a pool slot, so a full pool will be rarer than in the original.

## Module 2: ship and camera

**Functions.** 80030108 without its firing parts, 8002FFD8, 80039BC0, 800397EC,
8003C8B8, 8003BC10, 800608D4, 8003F87C.

**Owns.** `player[]` except stocks, `objects[0..1]`, camera fields, `viewDist`,
`viewDistTarget`, `focus`, `shipsInView`.

**Calls.** 1; 3 `n2o_fire`; 5 `n2o_life_lost`.

```c
typedef struct { int16_t steer; uint16_t held, pressed; } n2o_input;  /* actions, not buttons */
void n2o_ship_step(n2o_game *g, int who, const n2o_input *in);
typedef enum { N2O_MISS, N2O_GRAZE, N2O_DIRECT } n2o_touch;
n2o_touch n2o_ship_touch(const n2o_game *g, int who, const n2o_object *o);
void n2o_ship_hit(n2o_game *g, int who, const n2o_object *o);
void n2o_ship_grazed(n2o_game *g, int who, const n2o_object *o);
void n2o_camera_step(n2o_game *g, int view);
```

Camera modes 0, 1, 3 and 4 use the ship's **screen** height from the frame before.
Compute it from the state with the original projection (H 320, centre 130 or 120),
never from the renderer, or play would depend on the display.

## Module 3: weapons

**Functions.** 8002F968, 8002F9F4, 8002FA80, 80030E94, 80030FB0, 80031118,
800311E4, 8003130C, 8003145C, 80031744, 800318D0, 80031A04, 80031B38, 80031B50,
80031BF8, 8002E69C, and cases 0x48 and 0x6B of 80033690.

**Owns.** `weapon`, `ammo`, `weapon2`, `ammo2`, `firewalls`, `shields`,
`cooldown`; types 03, 04, 42, 43, 48, 4A, 51, 5A, 5E, 66, 6B, 74.

**Calls.** 1; 5 `n2o_kill`.

```c
typedef enum { N2O_FIRE_LASER, N2O_FIRE_SPECIAL, N2O_FIRE_WALL, N2O_FIRE_SHIELD, N2O_FIRE_SWAP } n2o_trigger;
void n2o_fire(n2o_game *g, int who, n2o_trigger t);
bool n2o_shot_step(n2o_game *g, n2o_object *o);            /* false: not a weapon type */
void n2o_weapon_give(n2o_game *g, int who, int weapon, int shots);
n2o_object *n2o_hit_test(n2o_game *g, const n2o_object *o, int behind, int length, int half_lanes, uint16_t mask);
```

## Module 4: enemies

**Functions.** 800321F0, 8002D568, 8002D714, 8002D7A0, 8002D804, 8002DB00,
8002DC50, 8002DD7C, 8002DF0C, 8002E00C, 8002E1B0, 8002E314, 8002E560, 8002E84C,
8002EB50, 8002EC84, 8002EE94, 8002EF98, 8002F0BC, 8002F2A4, 8002F4F8, 8002F678,
8002F800, 8002F844, 80030D40, 80033518, 800353A4, 80038EF8, 8003908C, 80039150,
80039258, 80039408, 800395A8, 8003CE00; the shooting rule in 80038288, 80038334
and 8003841C; the recycling cases of 80039E50 and 8003A528; cases 0x06, 0x0E,
0x17, 0x1B, 0x1C, 0x26, 0x2D, 0x33, 0x34 and 0x60 of 80033690.

**Owns.** All insect types and their shots, `antGroup`, `caterpillars`, `larvae`.

**Calls.** 1; 5 `n2o_population_add` when something is born.

```c
void n2o_enemy_spawn(n2o_game *g, n2o_object *egg);       /* fills the slot */
bool n2o_enemy_step(n2o_game *g, n2o_object *o);          /* true: counts as alive */
void n2o_enemy_seen(n2o_game *g, n2o_object *o, int ring);/* shooting; ring 0-24 ahead of the camera */
void n2o_enemy_passed(n2o_game *g, n2o_object *o);        /* behind every camera */
```

Can be split between two people: walkers (classes 0-2, 5, 8, 9, 12, 17) and the
rest.

## Module 5: rules

**Functions.** 80033690's loop, wave clock, drills and counts, 8003F758, 8003F498,
8003F6EC, 8003C800, 8006011C, 80060484, 80060208, 8003BD24, 800666C8, 8003CF7C,
8003CCFC, 8003CE88, 8003C5D0, 80030D64, 80030E38, 8003B784, 8003B8BC, 8003BA04,
800354F8, 80039D94, 80027C04, 80027C84, 80027DF4, 80035978's timing, 80051034,
8003C390 to 8003C7A0, 80064528, 8002726C, 80027938, 80027B50; the contact switch
of 80039E50.

**Owns.** `state`, `stage`, `speed`, scores, coins, lives, stars, chains, all bonus
counters, `population`, `kills`, `alive`, timers, eggs, pickups, bonus stage.

**Calls.** 1, 2, 3, 4. This is the only module that calls sideways, so it is
integrated last.

```c
void n2o_step(n2o_game *g, const n2o_input in[2]);        /* the whole of play, one 1/60 s */
void n2o_kill(n2o_game *g, n2o_object *o, int who, bool special);
void n2o_life_lost(n2o_game *g, int who);
void n2o_population_add(n2o_game *g, int count);
void n2o_play_start(n2o_game *g, int stage, int players);
typedef enum { N2O_GOING, N2O_LEVEL_DONE, N2O_BONUS_DONE, N2O_GAME_OVER } n2o_result;
n2o_result n2o_play_result(const n2o_game *g);
```

`n2o_step` runs, in this order: attract pilot, ship 1, ship 2, objects by slot,
wave clock and drills, speed, camera, contact and recycling, events.

## Module 6: view

**Functions, for behaviour only.** 80040D44, 800440DC, 80042FC0, 80044F14,
8003996C, 800355F0, 8003573C, 80035978, 8005AF88 with its 60 helpers, the
wall-light handlers of 8003B210, 80045214, 80059DBC, 80059F20, 800292E4, 80029ED0,
8002B884, 80071670.

**Owns.** Nothing in the state. Reads two states and the time between them.

```c
void n2o_view_build(const n2o_game *before, const n2o_game *now, float t, int view, n2o_scene *out);
void n2o_hud_build(const n2o_game *now, n2o_scene *out);
```

Three parts for three people: tube and wall light; placing and animating models by
type; effects and HUD. Wall light changes the colours of up to 25 x 16 points per
step, so the tube mesh needs a small colour texture or buffer.

## Module 7: menus, saves, sound

**Functions.** 8006761C and its pages (80063218, 80063E58, 80064A50, 80065394,
80066520, 800667E0, 80066B58, 800619B8), 80065090, 800647E8, 8006464C, 8002AA54,
80028BF0, 8002A7C4, 8002CA04, 80062D48, 80062E7C, 8006D4E8 to 8006F508, 8007138C,
800567DC; for sound 8004BCE4 to 8004DE38, as the meaning of each event.

**Owns.** Pages, options, high scores, set-up, save files, text, help flags,
controller mapping.

**Calls.** 1; 5 `n2o_play_start`, `n2o_play_result`.

```c
void n2o_menu_open(n2o_menu *m, n2o_page page);
void n2o_menu_step(n2o_menu *m, n2o_game *g, const n2o_input in[2]);
void n2o_menu_build(const n2o_menu *m, n2o_scene *out);
bool n2o_save_write(const n2o_menu *m, const n2o_game *g);
void n2o_sound_step(const n2o_game *g, const n2o_event *events, int count);
```

Text comes from `LANG\ELANG.TXT` on the disc, by number. Menus and sound can be
two people. The original reads its options from the block; keep them in
`n2o_menu` and copy them in at `n2o_play_start`.

## Order

1. Module 1, with tests against `n2o_emu.py`. One person, then freeze the headers.
2. Modules 2, 3, 4, 7 and the tube part of 6 together. Each tests with a small
   driver that loads tube 0 and steps its own objects.
3. Module 5 starts at the same time with `n2o_kill` and scoring, and joins the
   others when they build.
4. The rest of module 6 once type tables and events are stable.
