/* Module 1, base. What happened in this step, for whoever makes it seen, heard or felt. The queue starts empty in
 * every n2o_step. Rules never read it. A renderer that runs slower than the steps must collect it after each step.
 *
 * It replaces the direct sound calls (8004C110 to 8004DB58), the rumble bytes, the letters of messages, the coloured
 * stripes (800357E4) and every object marked fx in n2o_type. So the pool fills later than in the original. */
#ifndef N2O_GAME_EVENTS_H
#define N2O_GAME_EVENTS_H

#include "n2o/game/state.h"

#define N2O_BOTH 2                          /* `who` when it is no single player's */
#define N2O_NO_SLOT 0xFF

typedef enum {
    N2O_EV_NONE,
    N2O_EV_EFFECT,      /* a = n2o_type marked fx; at z, lane; b = the effect's number, see n2o_emit_effect; slot = its object */
    N2O_EV_SOUND,       /* a = n2o_sound; b = n2o_sound_how | N2O_SOUND_SOFT; at z, lane; slot = its object */
    N2O_EV_SOUND_STOP,  /* slot: the object's sound ends (8004D2EC) */
    N2O_EV_RUMBLE,      /* who; a = 1 light, 2 strong; b = steps. A light one never replaces one still running */
    N2O_EV_POPUP,       /* a = n2o_popup; b = its number; who = the view that shows it; z = distance ahead of its camera */
    N2O_EV_STRIPE,      /* a = the type that gives the colour; lane; who = the view, N2O_BOTH for all */
    N2O_EV_KILL,        /* a = type; who; b = points given; slot, z, lane */
    N2O_EV_CRASH,       /* who lost a life; z, lane where */
    N2O_EV_COUNT
} n2o_event_kind;

typedef enum {
    N2O_HOW_PLAIN,      /* 8004C504 full, both sides */
    N2O_HOW_HALF,       /* 8004C4E0 half as loud: menus */
    N2O_HOW_SHIP,       /* 8004C110 the ship's own, `who` */
    N2O_HOW_NOTE,       /* 8004C3DC */
    N2O_HOW_LEFT, N2O_HOW_RIGHT,    /* 8004C1B8 wall touches */
    N2O_HOW_AT,         /* 8004DB58 loudness and side from its place */
    N2O_HOW_AT_NEAR,    /* 8004DB58 mode 1: never fades out entirely */
    N2O_HOW_AT_WIDE,    /* 8004DB58 mode 2: one side inverted */
    N2O_HOW_AT_NEAR_WIDE,           /* 8004DB58 mode 3 */
    N2O_HOW_FOLLOW,     /* 8004D72C stays with object `slot` until N2O_EV_SOUND_STOP */
    N2O_HOW_SHOT,       /* 8004D9D0 enemy shots */
    N2O_HOW_BANG,       /* 8004C6AC explosions: by distance only */
    N2O_HOW_AWARD,      /* 8004C5F8 a voice kept free for it */
    N2O_HOW_CHAIN,      /* 8004C594 pitch rises with b >> 16, the chain's length */
    N2O_HOW_MASK = 0xFF,
    N2O_SOUND_SOFT = 0x200          /* the original's own bit: half as loud */
} n2o_sound_how;

/* The original's sample numbers, named by where they are used. */
typedef enum {
    N2O_SND_MINE = 0x00, N2O_SND_LASER = 0x01, N2O_SND_SCORPION = 0x03, N2O_SND_BEETLE = 0x04, N2O_SND_ENEMY_SHOT = 0x05,
    N2O_SND_COCOON = 0x06, N2O_SND_EXTRA_LIFE = 0x07, N2O_SND_HATCH = 0x08, N2O_SND_COIN = 0x09, N2O_SND_FIREWALL = 0x0A,
    N2O_SND_CHAIN_HIT = 0x0A, N2O_SND_LIGHTNING = 0x0B, N2O_SND_COIN_SHOT = 0x0C, N2O_SND_ZIGZAG = 0x0D, N2O_SND_WALL = 0x0E,
    N2O_SND_CHAIN = 0x0F, N2O_SND_CRASH = 0x10, N2O_SND_OFFSPRING_NEAR = 0x11, N2O_SND_MOSQUITO = 0x12, N2O_SND_WASP = 0x13,
    N2O_SND_WASP_SHOT = 0x14, N2O_SND_LADYBUG = 0x15, N2O_SND_CRATE = 0x16, N2O_SND_CRATE_SHOT = 0x17, N2O_SND_BEAM = 0x18,
    N2O_SND_FAN = 0x19 /* and orbit */, N2O_SND_DISC = 0x1A, N2O_SND_DISC_TAKEN = 0x1B, N2O_SND_BUTTERFLY_HURT = 0x1C, N2O_SND_TARANTULA = 0x1D, N2O_SND_WIDOW = 0x1E, N2O_SND_WEB = 0x1F,
    N2O_SND_WEB_HIT = 0x20, N2O_SND_NO_EFFECT = 0x21, N2O_SND_MUSHROOM_HIT = 0x22, N2O_SND_FLY = 0x23, N2O_SND_ACID = 0x24,
    N2O_SND_CHAIN_UP = 0x25, N2O_SND_FIREFLY = 0x26, N2O_SND_NEAR = 0x27, N2O_SND_MUSHROOM = 0x28, N2O_SND_CATERPILLAR = 0x2A,
    N2O_SND_ANT = 0x2B, N2O_SND_AWARD_ANTS = 0x2D, N2O_SND_AWARD_COCOON = 0x2E, N2O_SND_AWARD_SCORPION = 0x2F,
    N2O_SND_AWARD_CATERPILLAR = 0x30, N2O_SND_TERMITE_BOLT = 0x31, N2O_SND_AWARD_WEB = 0x32, N2O_SND_BUTTERFLY = 0x34, N2O_SND_HOMING = 0x35,
    N2O_SND_HOMING_HIT = 0x36, N2O_SND_OFFSPRING = 0x37, N2O_SND_LOUSE = 0x38, N2O_SND_LARVA = 0x39,
    N2O_SND_CATERPILLAR_BODY = 0x3A, N2O_SND_DRILL_HIT = 0x3B, N2O_SND_FALL = 0x3D, N2O_SND_BONUS_EGG = 0x3F,
    N2O_SND_BOSS_HIT = 0x40, N2O_SND_BOSS_WARNING = 0x41, N2O_SND_TERMITE = 0x42, N2O_SND_TERMITE_BURST = 0x43,
    N2O_SND_LAST_BOSS = 0x44, N2O_SND_COLORADO = 0x45, N2O_SND_WEB_SHOT = 0x46
} n2o_sound;

/* Messages flown as big letters (8003C390). The first eight are the numbers 8003C4D0 took; b is the points. */
typedef enum {
    N2O_POPUP_0, N2O_POPUP_OFFSPRING, N2O_POPUP_COCOON, N2O_POPUP_SCORPION, N2O_POPUP_ANTS, N2O_POPUP_CATERPILLAR,
    N2O_POPUP_WEB, N2O_POPUP_SECRET,
    N2O_POPUP_LEVEL,    /* 8003C544, b = level */
    N2O_POPUP_LIFE,     /* 8003C7A0 extra life */
    N2O_POPUP_BOSS,     /* "Beware of BOSS", text pointer @80084144 */
    N2O_POPUP_CRASH     /* text pointer @8008F594, shown by 8003C8B8 */
} n2o_popup;

/* Adds one; a full queue drops it and counts it in events_lost. */
void n2o_emit(n2o_game *g, n2o_event e);
void n2o_events_clear(n2o_game *g);

/* `number` is whatever the original wrote into the effect object that changes its look (timer, state or sub); the
 * renderer decides by type. `o`, when given, supplies z, lane and slot. */
void n2o_emit_effect(n2o_game *g, int type, const n2o_object *o, int who, int32_t number);
void n2o_emit_effect_at(n2o_game *g, int type, int32_t z, int lane, int who, int32_t number);
void n2o_emit_sound(n2o_game *g, int sound, n2o_sound_how how, int who);        /* the ones without a place */
void n2o_emit_sound_at(n2o_game *g, int sound, n2o_sound_how how, const n2o_object *o);
void n2o_emit_sound_stop(n2o_game *g, const n2o_object *o);
void n2o_emit_rumble(n2o_game *g, int who, int strength, int steps);
void n2o_emit_popup(n2o_game *g, n2o_popup popup, int32_t number, int who, int32_t ahead);
void n2o_emit_stripe(n2o_game *g, int lane, int type, int who);
/* 80030108, 80031FA8: brightens the tube in view 0 or 1. Not an event: the light decays in the state. */
static inline void n2o_dazzle(n2o_game *g, int view, int amount) { g->dazzle[view] = amount; }

#endif
