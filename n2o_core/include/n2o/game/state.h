/* Module 1, base. The whole state of a game in play.
 *
 * Comments read: original offset from the game block, owner module, meaning. The owner is the only module that
 * writes the field (1 base, 2 ship, 3 weapons, 4 enemies, 5 rules, 7 menus); others use the owner's calls.
 * "1>5" means level.c sets it at a level's start and module 5 owns it from then on. Offsets marked @ are absolute
 * addresses of values the original kept outside the block. STATUS and evidence: docs/port/STATE.md, by offset.
 *
 * n2o_game is plain data: copy it to interpolate, to save, or to send. Only `data` is a pointer, and what it points
 * to does not change while a level is played. One step is 1/60 s and is never doubled.
 *
 * Formats: z = position along the tube, 512 per segment, 0 <= z < tube_length. lane = position round the wall,
 * 4096 = the wall's whole length (a share of length, not an angle); right makes it smaller. Angles 4096 = one turn. */
#ifndef N2O_GAME_STATE_H
#define N2O_GAME_STATE_H

#include "n2o/math.h"

#include <stddef.h>

typedef struct n2o_data n2o_data;           /* level.h: tables and tube */

/* ---------------------------------------------------------------- objects */

#define N2O_OBJECTS 150
/* The pool, as (first, count) for n2o_object_new. The searches overlap on purpose: shots can take enemies' slots. */
#define N2O_POOL_LASER1 2, 10
#define N2O_POOL_LASER2 12, 10
#define N2O_POOL_ENEMY_SHOT 22, 10          /* 05, 07 */
#define N2O_POOL_FRAGMENT 22, 58            /* what kills leave */
#define N2O_POOL_SHOT 22, 114               /* special weapons, firewall */
#define N2O_POOL_EGG 32, 48                 /* level start; also the second beetle of a cocoon */
#define N2O_POOL_HAZARD 32, 98              /* larvae, web shots, clouds */
#define N2O_POOL_ENEMY 32, 104              /* enemies, crates, drills, webs, bonus eggs */
#define N2O_POOL_MINE 80, 50
#define N2O_POOL_COIN 130, 6
/* Slots 136-149 held wall sparks and laser flashes; those are events now, and the slots stay free. */

/* The original's type numbers. Types marked fx are effects only: they do no harm and are never counted, so they
 * are N2O_EV_EFFECT events (events.h) and never take a slot. Every other type is a real object. */
typedef enum {
    N2O_T_NONE = 0x00,
    N2O_T_SHIP1 = 0x01, N2O_T_SHIP2 = 0x02,
    N2O_T_LASER1 = 0x03, N2O_T_LASER2 = 0x04,
    N2O_T_ENEMY_SHOT = 0x05,                /* beetle, butterfly, ant */
    N2O_T_COCOON_LOOSE = 0x06,              /* stepped like 0E */
    N2O_T_WASP_SHOT = 0x07,
    N2O_T_CLOUD = 0x08,                     /* of a Colorado beetle */
    N2O_T_BEETLE_YELLOW = 0x09, N2O_T_BEETLE_RED = 0x0A, N2O_T_BEETLE_BLUE = 0x0B,
    N2O_T_SCORPION = 0x0C,
    N2O_T_COCOON = 0x0D, N2O_T_COCOON_FALLING = 0x0E,
    N2O_T_BUTTERFLY = 0x0F,                 /* on the wall */
    N2O_T_WASP = 0x10,
    N2O_T_MOSQUITO = 0x11,
    N2O_T_COLORADO = 0x12,
    N2O_T_WIDOW = 0x13,
    N2O_T_LADYBUG = 0x14,
    N2O_T_TARANTULA = 0x16,
    N2O_T_ANT = 0x17,
    N2O_T_TERMITE = 0x18,
    N2O_T_FLY = 0x19,
    N2O_T_LOUSE = 0x1B, N2O_T_LOUSE_BALL = 0x1C,
    N2O_T_MUSHROOM = 0x1D,
    N2O_T_TERMITE_BOLT = 0x1E,              /* fx */
    N2O_T_LAST_BOSS = 0x20, N2O_T_LAST_BOSS_SHOT = 0x21,
    N2O_T_ENEMY_22 = 0x22,                  /* counted as alive; nothing was found that makes one */
    N2O_T_MINE = 0x23,
    N2O_T_COIN = 0x24,
    N2O_T_CRATE = 0x25,
    N2O_T_LARVA = 0x26,
    N2O_T_ACID = 0x27,
    N2O_T_SPINNER = 0x28,                   /* bonus stage */
    N2O_T_BONUS_EGG = 0x2A,
    N2O_T_CATERPILLAR = 0x2B, N2O_T_CATERPILLAR_BODY = 0x2C, N2O_T_CATERPILLAR_LOOSE = 0x2D,
    N2O_T_FIREFLY = 0x2E, N2O_T_FIREFLY_FLYING = 0x2F,
    N2O_T_FX_FIREFLY_LIGHT = 0x30,          /* fx */
    N2O_T_DRILL = 0x31,
    N2O_T_WEB = 0x32,                       /* `sub`: a set bit is an open sector */
    N2O_T_OFFSPRING = 0x33,                 /* of a widow */
    N2O_T_WEB_SHOT = 0x34,                  /* of a tarantula */
    N2O_T_FX_LASER_HIT = 0x36,              /* fx */
    N2O_T_BUTTERFLY_FLYING = 0x37,
    N2O_T_FX_CATERPILLAR = 0x38,            /* fx, and the ones below unless noted */
    N2O_T_EGG = 0x3A,                       /* real: waiting */
    N2O_T_EGG_OPENING = 0x3B, N2O_T_EGG_HATCHING = 0x3C,    /* real */
    N2O_T_FX_BEETLE = 0x3D, N2O_T_FX_COCOON = 0x3E, N2O_T_FX_SCORPION = 0x3F, N2O_T_FX_MINE = 0x40,
    N2O_T_FX_WALL_SPARK = 0x41,
    N2O_T_LIGHTNING = 0x42, N2O_T_CHAIN_SHOT = 0x43,        /* real: weapons 0, 2 */
    N2O_T_FX_CRASH_BLAST = 0x45, N2O_T_FX_CRASH_GLOW = 0x46, N2O_T_FX_CRASH_DEBRIS = 0x47,
    N2O_T_FIREWALL = 0x48,                  /* real */
    N2O_T_FX_LETTER = 0x49,                 /* fx: use N2O_EV_POPUP */
    N2O_T_ZIGZAG_SHOT = 0x4A,               /* real: weapon 1 */
    N2O_T_FX_CRASH_RING = 0x4B, N2O_T_FX_COIN_TAKEN = 0x4C, N2O_T_FX_BOSS_HIT = 0x4D,
    N2O_T_FX_BUTTERFLY = 0x4E, N2O_T_FX_BUTTERFLY_HURT = 0x4F,
    N2O_T_BEAM_SHOT = 0x51,                 /* real: weapon 3 */
    N2O_T_FX_CHAIN_HIT = 0x52, N2O_T_FX_MOSQUITO = 0x53, N2O_T_FX_MOSQUITO_SPRAY = 0x54,
    N2O_T_FX_MUSHROOM = 0x55, N2O_T_FX_COLORADO = 0x56, N2O_T_FX_MUZZLE = 0x57, N2O_T_FX_WASP = 0x58,
    N2O_T_FX_TARANTULA = 0x59,
    N2O_T_HOMING_SHOT = 0x5A,               /* real: weapon 4 */
    N2O_T_FX_HOMING_HIT = 0x5B, N2O_T_FX_BIG_BURST = 0x5C, N2O_T_FX_SPRAY = 0x5D,
    N2O_T_DISC_SHOT = 0x5E,                 /* real: weapon 5 */
    N2O_T_FX_WIDOW = 0x5F,
    N2O_T_OFFSPRING_BORN = 0x60,            /* real: turns into 33 */
    N2O_T_FX_OFFSPRING_RING = 0x61, N2O_T_FX_LADYBUG = 0x63, N2O_T_FX_OFFSPRING = 0x64, N2O_T_FX_ANT = 0x65,
    N2O_T_DISC_RESTING = 0x66,              /* real: waits to be collected */
    N2O_T_FX_CRATE = 0x67, N2O_T_FX_BEAM_HIT = 0x68, N2O_T_FX_DISC_HIT = 0x69,
    N2O_T_FAN_SHOT = 0x6B,                  /* real: weapon 6 */
    N2O_T_FX_ORBIT_HIT = 0x6C,
    N2O_T_TERMITE_DEAD = 0x6D,              /* real: tumbles on and counts as alive */
    N2O_T_FX_FLY = 0x6E, N2O_T_FX_LOUSE_DUST = 0x6F, N2O_T_FX_LOUSE = 0x70, N2O_T_FX_WEB_OPEN = 0x71,
    N2O_T_FX_SHATTER = 0x72, N2O_T_FX_BONUS_END = 0x73,
    N2O_T_ORBIT_SHOT = 0x74,                /* real: weapons 7, 8 */
    N2O_T_FX_EGG = 0x75,
    N2O_T_COUNT = 0x76
} n2o_type;

bool n2o_type_is_effect(int type);

typedef enum {
    N2O_F_GROUPS = 0x000F,                  /* drawing groups */
    N2O_F_ACTIVE = 0x0010,                  /* the slot is taken */
    N2O_F_LASER = 0x0020,                   /* lasers hit it */
    N2O_F_SPECIAL = 0x0040,                 /* special weapons hit it */
    N2O_F_HEIGHT = 0x0100,                  /* stands `link` units from the centre line, not on the wall */
    N2O_F_SHIELDED = 0x0400,                /* ships */
    N2O_F_TOUCH = 0x0800,                   /* can touch a ship */
    N2O_F_CRASHED = 0x2000,                 /* ships: no contact */
    N2O_F_HIDDEN = 0x4000                   /* ships: cockpit view */
} n2o_object_flags;

typedef enum {
    N2O_SEEN1 = 0x01, N2O_SEEN2 = 0x02, N2O_BEHIND1 = 0x04, N2O_BEHIND2 = 0x08,
    N2O_RECYCLE = 0x10, N2O_SOUND_OFF = 0x80
} n2o_object_view;

typedef struct n2o_object {
    uint8_t type;                           /* 04 n2o_type */
    uint8_t sub;                            /* 05 shots: bit 0 = owner; enemies: phase; coin: 2 x (value - 1) + direction */
    uint8_t boss;                           /* 0E 1 = the level's boss, 7 while it flashes after a hit */
    uint8_t health;                         /* 0F boss hits left */
    uint8_t view;                           /* 13 n2o_object_view, split screen */
    uint8_t a12;                            /* 12 firefly, ladybug boss: visibility countdown */
    uint8_t serial;                         /* new: changes when the slot is taken again or the object jumps; the
                                               renderer interpolates only between equal serials */
    uint8_t unused;
    uint16_t flags;                         /* 06 n2o_object_flags */
    uint16_t state;                         /* 0A enemies: low byte 77-step move clock, high byte chosen move; egg: hatch time */
    uint16_t link;                          /* 1A ants: 32 x leader's slot, 0 = is the leader; with N2O_F_HEIGHT a height */
    int16_t timer;                          /* 08 usually a phase; ships: 25-step crash timer */
    int16_t model;                          /* 0C number in SHIP.TMD */
    int16_t a10;                            /* 10 web shot: turn per step; cloud: forward speed */
    int32_t z;                              /* 14 */
    uint16_t lane;                          /* 18 mask with 4095 before comparing: the original lets it run over */
    uint16_t unused2;
} n2o_object;                               /* the original's `next` and screen position are the renderer's business */

/* ---------------------------------------------------------------- players */

typedef enum { N2O_SHIP_MANTIS, N2O_SHIP_ANGEL, N2O_SHIP_TRIDENT, N2O_SHIP_COBRA, N2O_SHIP_SPEEDCORE, N2O_SHIPS } n2o_ship;
typedef enum { N2O_COOL_FIREWALL, N2O_COOL_UNUSED, N2O_COOL_LASER, N2O_COOL_SPECIAL } n2o_cooldown;

/* The ship's place is in objects[who]. Owner 2 unless marked. */
typedef struct n2o_player {
    int32_t step;                           /* 00 forward speed used this step; the engine's glow */
    int32_t brake_lag, brake_rate;          /* 04, 08 how far braking has let the ship fall behind, and its rate */
    int32_t brake_locked;                   /* 0C the brake reached its limit and must return first */
    int32_t crash_lag;                      /* 10 distance lost in a crash, given back */
    uint8_t cooldown[4];                    /* 14 [3] n2o_cooldown, steps; counted down by ship_step, set by weapons */
    int32_t roll;                           /* 18 -16..16, bank while steering */
    int32_t z;                              /* 28 path position before the two lags */
    int32_t jump;                           /* 2C 0-2048; height is 256 x sin(jump) */
    int32_t brake_limit;                    /* 38 by ship */
    int32_t turn;                           /* 3C [1] lanes per step, n2o_widths_update */
    int32_t camera_kick;                    /* 70 angle, decays 24 per step */
    int16_t shield_time;                    /* 1C 1/5 step, invulnerable while > 0 */
    int16_t lean;                           /* 20 -20..20, drawn doubled */
    uint16_t lane;                          /* 7C steering result, copied to the object */
    uint16_t zoom_target;                   /* 76 [5] view distance kept between levels */
    uint16_t cocoon_time[2];                /* 78 [5] clock at the last two cocoon kills */
    uint16_t laser_repeat;                  /* @8008EEC0 steps the laser has been held */
    int16_t screen_x, screen_y;             /* object 1C, 1E: last projected place, computed from the state by n2o_camera_step */
    uint8_t ship;                           /* 1E [7] n2o_ship; [5] when the secret gives the fifth */
    uint8_t engine;                         /* 1F flame animation, -106 per step */
    uint8_t auto_zoom;                      /* 75 returning to zoom_target by itself; [5] sets it at level start */
    uint8_t shields, firewalls;             /* 31, 32 [3] stock */
    uint8_t ammo, weapon;                   /* 33, 34 [3] the selected special weapon */
    uint8_t ammo2, weapon2;                 /* 35, 36 [3] the other one held */
    uint8_t cocoon_turn;                    /* 6C [5] which cocoon_time is replaced next */
    /* [5] how many of each award already, the multiplier of the next; lost in a crash */
    uint8_t cocoon_bonus, wasp_bonus, ant_bonus, caterpillar_bonus, web_bonus;   /* 6D 6E 6F 74 7E */
} n2o_player;

/* Owner 5. */
typedef struct n2o_tally {
    int32_t score;                          /* 00 wraps at 10,000,000 */
    int32_t coins;                          /* 04 0-999 */
    uint8_t lives;                          /* 14 0 = this player is not flying */
    uint8_t lives_shown;                    /* 15 */
    uint8_t stars;                          /* 16 0-13 awards; 5 open the bonus stage */
    uint8_t unused;
} n2o_tally;

/* 258, 266, owner 5: when the last mines were shot, for the scorpion award. */
typedef struct n2o_mine_kills { uint8_t count, bonus; uint16_t index; int16_t time[5]; } n2o_mine_kills;

/* ---------------------------------------------------------------- the rest */

typedef enum { N2O_NORMAL, N2O_HARD, N2O_EASY } n2o_difficulty;          /* the original's numbers */
typedef enum { N2O_ONE_PLAYER, N2O_TWO_SHARED, N2O_TWO_SPLIT } n2o_players;
typedef enum {
    N2O_TUBE_STILL,
    N2O_TUBE_MORPH,                         /* tube 10: shape 0 changes; lanes 7FA-8CC are blocked while morph_shape >= 2 */
    N2O_TUBE_BREATHE,                       /* tube 6: shape 14 */
    N2O_TUBE_WATER,                         /* tube 3, or the code: drawing only */
    N2O_TUBE_LIQUID_FLOOR,                  /* tube 9: drawing only */
    N2O_TUBE_SWING                          /* tube 11: rings 115-146, and shape 14 breathes */
} n2o_tube_mode;
typedef enum { N2O_STATE_PLAY = 0, N2O_STATE_MENU = 1, N2O_STATE_TITLE = 3, N2O_STATE_BETWEEN = 5, N2O_STATE_FADE = 6 } n2o_state;
typedef enum {
    N2O_PAUSE_PAUSED = 0x001, N2O_PAUSE_OPTIONS = 0x002, N2O_PAUSE_ATTRACT = 0x004, N2O_PAUSE_HELP = 0x008,
    N2O_PAUSE_GAME_OVER = 0x020, N2O_PAUSE_PAD = 0x080, N2O_PAUSE_CENTRE = 0x100, N2O_PAUSE_QUIT = 0x200,
    N2O_PAUSE_FROZEN = 0x2DB                /* any of these: nothing moves */
} n2o_pause;
typedef enum { N2O_CAMERA_CHASE, N2O_CAMERA_SHARED, N2O_CAMERA_COCKPIT, N2O_CAMERA_SPLIT1, N2O_CAMERA_SPLIT2 } n2o_camera_mode;
typedef enum { N2O_LENS_NORMAL, N2O_LENS_NARROW, N2O_LENS_WIDE } n2o_lens;  /* H 320, 384, 256 */

/* Owner 7: copied from the menus before n2o_play_start and left alone in play. */
typedef struct n2o_options {
    uint8_t lens;                           /* 35F n2o_lens */
    uint8_t roll_locked;                    /* 35E the camera does not roll */
    uint8_t random_eggs;                    /* 3AD 0: a stage always has the same eggs */
    uint8_t selectable;                     /* 310 shooting a crate changes its content */
    uint8_t hold_fire;                      /* 00C weapons do not work */
    uint8_t tutorial;                       /* 34C 0-2 */
    uint8_t cheat_no_reset, cheat_water, cheat_bonus, cheat_firewalls, cheat_weapons, cheat_lives, cheat_levels;  /* 311-317 */
    uint8_t unused;
} n2o_options;

/* One view. Owner 2. The whole numbers are the original's; `eye`, `pitch` and `turn` are what the renderer uses:
 * the eye is path(z) + eye in the path frame (right, up, forward), then rolled by `turn` and pitched. */
typedef struct n2o_camera {
    int32_t z;                              /* 1D0 298 */
    int32_t next_z;                         /* 1B8 2A0 z of the next ring */
    int32_t dist, dist_target;              /* 3E8 3EC, 3F0 3F4 behind the ship: 256 cockpit, else 512-1808 */
    int16_t to_next;                        /* 1B0 29C 1-512, distance to that ring */
    int16_t radius;                         /* 1B2 296 wall distance under the ship */
    int16_t roll;                           /* 190 294 angle */
    int16_t x, y;                           /* 24C (1/16 unit, shared view), 24E 2AA (units, y down) */
    uint16_t segment;                       /* 1AE 2AC ring at the camera */
    float eye[3], pitch, turn;              /* new: units and radians */
    uint8_t cut;                            /* new: changes when the view jumps; do not interpolate across it */
    uint8_t unused[3];
} n2o_camera;

/* 256 bytes, the original's cross-section table (80032AA8), y down. `angle` runs from straight down towards +x;
 * `facing` the other way, as in n2o_lane. */
typedef struct n2o_ring {
    uint16_t radius[16];                    /* 00 of point i */
    uint16_t facing[16];                    /* 20 of the edge from point i - 1 to i */
    uint16_t angle[16];                     /* 40 of point i */
    uint16_t half[16];                      /* 60 half that edge's length; shape 0's in every table */
    int16_t angle_step[16];                 /* 80 minus the change of angle along it */
    int16_t lane_step[16];                  /* A0 change of lane along it */
    uint16_t lane[17];                      /* C0 lane of point i; shape 0's in every table */
    uint16_t unused[15];
} n2o_ring;

typedef struct n2o_event {                  /* events.h */
    uint8_t kind, who, a, slot;
    int32_t b, z;
    uint16_t lane, unused;
} n2o_event;
#define N2O_EVENTS_MAX 192

typedef struct n2o_game {
    n2o_data *data;

    /* The level. Owner 1. */
    int32_t stage;                          /* 074 0-14, then 15-29 the same tubes reversed; 30 = finished */
    int32_t difficulty;                     /* 2F4 n2o_difficulty */
    uint16_t bonus;                         /* 368 bonus stage: 0 no, 1 or 2 = flown by player bonus - 1 */
    int16_t tube_mode;                      /* 278 n2o_tube_mode */
    uint32_t request;                       /* 320 0x8000 + stage: load that level between steps */
    int32_t segments, tube_length;          /* 188, 1C8 */
    int32_t perimeter;                      /* 18C wall length of shape 0; changes in tube mode 1 */
    int32_t floor_lane;                     /* 30C where a ship starts */
    int32_t range_min, range_max;           /* 36C 370 lanes at the edges of an open bonus tube */
    uint16_t hit_width;                     /* 192 990000 / perimeter: half width of a laser, lanes */
    uint16_t ship_width;                    /* 1AC 740000 / perimeter: half width of a direct hit; a graze is twice it */
    uint16_t rng;                           /* 194 the stream of play. Rules only, and only where the original used it */
    uint16_t seed;                          /* 3C0 the level's own stream: eggs and what hatches */
    int16_t starfield;                      /* 3AA stages with tube 10 or 12 */
    uint16_t tile_timer;                    /* 256 */
    uint8_t tile_phase;                     /* new: 0-3, how far the animated tiles have turned; n2o_tile_now */
    int8_t swing;                           /* new: turn_y of rings 115-122 and 139-146, minus it between; tube mode 5 */
    uint16_t morph_shape;                   /* @8008EED4 shape being left, tube mode 1 */
    int32_t morph_phase, swing_phase;       /* @8008EFB8, @800911A4 */
    int16_t shape[16][16][2];               /* 37EC cross-sections now: x right, y DOWN */
    n2o_ring ring[16];                      /* 534 */
    n2o_frame swing_ring[32];               /* new: path.c's, rings 115-146 as they swing (tube mode 5) */
    n2o_mat34 swing_after;                  /* new: carries every later ring along */

    /* Set before play. Owner 7. */
    n2o_options options;

    /* Flow. Owner 5 unless marked. */
    uint8_t state, next_state;              /* 288 289 n2o_state */
    uint8_t fade;                           /* 28A 0-128, +2 per step in N2O_STATE_FADE */
    uint8_t flash;                          /* 2D0 0-2 screen flash of a weapon pickup */
    int32_t players;                        /* 308 n2o_players */
    int32_t split;                          /* 290 split screen: players == 2 outside a bonus stage */
    uint16_t pause_flags;                   /* 23C n2o_pause; module 7 uses n2o_pause_set */
    uint16_t attract;                       /* 1C4 non-zero: the computer flies */
    int32_t autopilot;                      /* 28C 0-2 title and attract mode: no scoring */
    int32_t clock;                          /* 2B0 steps, stops while paused */
    int16_t ticks;                          /* 254 steps of the object loop */
    uint16_t play_steps;                    /* @8008F604 steps of play; phase of the water */
    int32_t entry;                          /* 2F8 1/5 step, fly-in, play begins at 400 */
    int16_t over_time;                      /* 1BC 200 at game over */
    uint16_t fall_timer, fall_note;         /* 384 386 end of a bonus stage, and its sound */
    uint8_t ship_count;                     /* 37C 4, or 5 once the secret is found */

    /* Speed. Owner 5. */
    int32_t speed, speed_target;            /* 078 07C units per step; 1>5 */
    int32_t speed_split[2], speed_target_split[2];      /* 3DC 3D4 1>5 */
    int32_t lead;                           /* 3E4 -4..4 */
    int32_t advance[2];                     /* 3B8 [2] distance moved this step, bonus stage */

    /* The wave. Owner 5 unless marked. */
    uint16_t kills, population, enemies_left;           /* 19C 1A0 1A8 1>5 */
    uint16_t mines;                         /* 1A4 [4] scorpion mines alive, 0-50; [5] n2o_kill lowers it */
    int16_t alive;                          /* 1C0 insects, hatching eggs and larvae + 1; 0 ends the level */
    int16_t eggs_left;                      /* 330 [4] 1>4 markers not hatched */
    uint16_t eggs_total;                    /* 332 1>5 for the HUD */
    int32_t wave_clock;                     /* 33C 1>5 +2 per step */
    uint32_t max_enemies;                   /* 3FC 3, 4 or 6 */
    int32_t drill_timer, drill_gap, drills_on, allow_drills, allow_boss;    /* 328 334 338 3C8 3CC 1>5 */
    int32_t boss_countdown;                 /* 39C [4] 1>4 spawns until the boss */
    int32_t mushroom_a, mushroom_b;         /* 31C 184 [4] 1>4 spawns until each mushroom */
    uint32_t boss_warning;                  /* 40C 1>5 */
    int32_t boss_health, boss_damage, boss_active;      /* 414 418 41C [4] sets at the spawn, [5] n2o_kill counts */
    int32_t kills_to_crate;                 /* 2BC 1>5 */
    int32_t larvae, caterpillars;           /* 2E8 324 counted by the object loop: [5] zeroes, [4] adds */
    uint16_t ant_group;                     /* 27E [4] 0-255 */
    uint16_t caterpillar_id;                /* @8009119C [4] number of the next caterpillar */
    int32_t spawn_view, spawn_turn;         /* 180 3F8 [4] which split view the spawns favour */
    uint32_t drill_turn, bonus_turn;        /* @800911A8 @800911B0 alternate ships, eggs and spinners */
    int32_t pickup_timer, pickup_gap;       /* 374 378 1>5 bonus stage */

    /* Score. Owner 5. */
    n2o_tally tally[2];                     /* 1E0 */
    uint16_t chain_type[2], chain[2], chain_show[2];    /* 230 234 238 last insect, how many in a row, HUD: count << 8 | new */
    n2o_mine_kills mine_kills[2];           /* 258 */
    uint8_t insects[2][21][2];              /* @8008F5A0 per player and insect: killed, longest chain; for the kill page */
    int32_t skip_bonus[2];                  /* 2EC 5000 x start level */
    uint16_t life_flash[2];                 /* 404 rainbow tube, 120 steps */
    int32_t hi_score;                       /* 210 [7] */

    /* Help popups. Owner 5; module 7 shows one and calls n2o_help_done. */
    uint8_t help_seen[44];                  /* 020 */
    int32_t help_code;                      /* 04C <= 0: none */
    int16_t help_slot;                      /* 050 the object it points at, -1 none */

    /* Weapons. Owner 3. */
    uint16_t zigzag_turn, zigzag_step;      /* @8008EEC4 @8008EEE4 */
    uint32_t homing_turn;                   /* @80091198 gives each homing shot its number */
    uint32_t web_hit;                       /* 2CC sector << 16 | bit, left by the last n2o_hit_test or n2o_ship_touch */

    /* Views. Owner 2. */
    n2o_camera camera[2];
    uint16_t camera_mode;                   /* 228 n2o_camera_mode for view 1 */
    uint16_t ships_in_view;                 /* 22A 1-2; 2: the ships push each other */
    int32_t focus, focus_target;            /* 3A4 3A0 projection H; closes a quarter of the gap per step */
    int16_t centre_y;                       /* 252 130 chase, 180 cockpit, 120 two players */
    uint16_t shake;                         /* 280 steps, 100 at a crash */
    int16_t shake_phase;                    /* 282 +372 per step */
    int16_t graze_side;                     /* @8008F4CE set by n2o_ship_touch for n2o_ship_grazed */
    int32_t dazzle[2];                      /* 284 32C 0-64, brightens the tube; anyone through n2o_dazzle */
    uint32_t attract_memory;                /* @8008EB70 [5] what the attract pilot was doing */

    n2o_player player[2];                   /* 080 */
    n2o_object objects[N2O_OBJECTS];        /* 252C 0 and 1 are the ships, owner 2 */

    int32_t spare[8][4];                    /* [module]: for a field missing here; ask for a name, do not edit this file */

    int32_t event_count, events_lost;
    n2o_event events[N2O_EVENTS_MAX];       /* last, so a copy for the renderer may stop at event_count */
} n2o_game;

/* ---------------------------------------------------------------- calls */

/* A cleared game: one player, no level, rng seeded. `data` must outlive it. */
void n2o_game_init(n2o_game *g, n2o_data *data, uint16_t rng);

/* The generator behind every stream: x * 1509 + 41. Effects keep a stream of their own and use this. */
static inline uint16_t n2o_random(uint16_t x) { return (uint16_t)(x * 1509u + 41u); }
uint16_t n2o_rand(n2o_game *g);             /* next of g->rng */
uint16_t n2o_seed_next(n2o_game *g);        /* 8002D534: next of g->seed */

/* 8002D4F0: the first free slot, NULL when full (then the thing simply does not appear). As in the original nothing is
 * cleared or marked: set flags with N2O_F_ACTIVE and every field you rely on; old values are still there. */
n2o_object *n2o_object_new(n2o_game *g, int first, int count);
/* Call after moving an object to another place at once (recycling, respawn). */
static inline void n2o_object_jumped(n2o_object *o) { o->serial++; }
static inline void n2o_object_free(n2o_object *o) { o->flags = 0; }
static inline bool n2o_object_active(const n2o_object *o) { return (o->flags & N2O_F_ACTIVE) != 0; }
static inline int n2o_object_slot(const n2o_game *g, const n2o_object *o) { return (int)(o - g->objects); }

/* Into 0 .. tube_length - 1, for z less than a lap outside. */
static inline int32_t n2o_wrap(const n2o_game *g, int32_t z)
{
    return z < 0 ? z + g->tube_length : z >= g->tube_length ? z - g->tube_length : z;
}
/* How far `to` lies ahead of `from`, 0 .. tube_length - 1. Both on the tube. */
static inline int32_t n2o_ahead(const n2o_game *g, int32_t from, int32_t to) { return n2o_wrap(g, to - from); }
/* The same, short way: -tube_length / 2 .. tube_length / 2 - 1. */
static inline int32_t n2o_gap(const n2o_game *g, int32_t from, int32_t to)
{
    const int32_t d = n2o_ahead(g, from, to);
    return d >= g->tube_length / 2 ? d - g->tube_length : d;
}
/* Signed lanes from `from` to `to`, short way: -2048 .. 2047. */
static inline int n2o_lane_gap(int from, int to) { return ((to - from + 2048) & 4095) - 2048; }

_Static_assert(sizeof(n2o_object) == 28, "object layout");
_Static_assert(sizeof(n2o_ring) == 256, "ring layout");

#endif
