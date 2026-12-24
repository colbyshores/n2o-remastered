/* Module 7, sound: what every event of the game sounds like, 8004BCE4 to 8004DE38, through n2o/audio.h only.
 *
 * The original worked with the PS1's two volume registers, 0 to 3FFF, and so do the functions here; the last step turns
 * them into loudness and side. Its options go from 0 to 31. Two things differ: the port has no phase to turn round
 * ("wide" sounds are plain), and all volumes are halved, because the CD could play at twice its own loudness and
 * audio.h cannot; effects and music keep their balance. */
#include "menu_local.h"

#include "n2o/audio.h"
#include "n2o/game/level.h"
#include "n2o/game/path.h"
#include "n2o/game/sound.h"

#include <stdio.h>

enum { FULL = 0x3FFF, HEARD_TO = 0x3830, SIDE_MOST = 0xC0, FOLLOWERS = 8, SOUNDS = 71, LOOP = 51, TRACKS = 10, WIDE = 368, WIDE_SPLIT = 512 };
#define OUTPUT 0.5f

typedef struct { n2o_voice voice; int level; uint8_t used, slot, serial, sfx; } follower;

/* What sounds now. None of it matters to the game, so it is not in n2o_game. */
static struct {
    int effect_volume, ambient_volume, music_volume;
    bool mono, rumble_on;
    int listener;                           /* whose engine is heard; 1 only for the second player of a network game */
    n2o_voice last[SOUNDS];                 /* 8004BFD4: a sound that starts again ends itself */
    follower follow[FOLLOWERS];             /* 8008F9A4 */
    int next_follower;
    n2o_voice engine, wind;                 /* voices 18 and 19 */
    float wind_pitch;
    uint16_t random;
    int chain;                              /* the chain's length the last time */
    int music_choice, track, list[TRACKS], list_left;
    int32_t track_steps;                    /* until the next one; 0: this one repeats */
    float music_now;
    int rumble_left[2];
    uint8_t rumble_kind[2];
} heard = { .effect_volume = 22, .ambient_volume = 22, .music_volume = 22, .rumble_on = true, .wind_pitch = 900.0f, .random = 0x1D35, .music_choice = -1, .music_now = -1.0f };

/* ---------------------------------------------------------------- loudness and side */

/* Loud in front of the ship, silent 28 rings ahead; `ahead` counts from the camera. */
int n2o_sound_near(int32_t ahead, bool never_out)
{
    enum { LAST = 0x363C };
    if (never_out && (uint32_t)ahead > LAST)        /* also what lies behind */
        ahead = LAST;
    const int32_t level = HEARD_TO - ahead;
    return level > FULL ? FULL : level < 0 ? 0 : (int)level;
}

sound_level n2o_sound_sides(int level, int from_centre, int option, int limit_option)
{
    const int full = level * option >> 5, most = limit_option * FULL >> 5;
    int off = from_centre < 0 ? -from_centre : from_centre;
    off = off > SIDE_MOST ? SIDE_MOST : off;
    int other = (0xFF - off) * full >> 8;
    other = other > most ? most : other;
    return from_centre > 0 ? (sound_level){ full, other } : (sound_level){ other, full };
}

static void to_output(sound_level s, float *volume, float *pan)
{
    const int left = s.left > FULL ? FULL : s.left, right = s.right > FULL ? FULL : s.right, most = left > right ? left : right;
    *volume = (float)most * (OUTPUT / (float)FULL);
    *pan = most ? (float)(right - left) / (float)most : 0.0f;
    if (heard.mono) {
        *volume = (float)(left + right) * (0.5f * OUTPUT / (float)FULL);
        *pan = 0.0f;
    }
}

/* The original's distance, behind counting as negative for half a lap. */
static int32_t ahead_of(const n2o_game *g, int view, int32_t z)
{
    const int32_t d = z - g->camera[view].z;
    return d < -g->tube_length / 2 ? d + g->tube_length : d;
}

static int near_view(const n2o_game *g, int32_t z) { return g->split && ahead_of(g, 1, z) < ahead_of(g, 0, z) ? 1 : 0; }

/* How far left of the picture's middle something is seen, in its 368 columns (512 for two views). The original kept
 * the projected place in the object; here it is worked out, without the camera's pitch, which moves nothing sideways. */
static int from_centre(const n2o_game *g, int slot, int32_t z, int lane)
{
    const int view = near_view(g, z);
    const int middle = g->split ? WIDE_SPLIT / 2 : WIDE / 2, centre = g->split ? (view ? 384 : 128) : middle;
    if (slot < 2)
        return middle - g->player[slot].screen_x;
    if (!g->data || !g->tube_length)
        return 0;
    const n2o_camera *c = &g->camera[view];
    const n2o_frame eye = n2o_path_at(g, (float)c->z);
    const n2o_frame at = n2o_place_at(g, n2o_near(g, (float)z, (float)c->z), (float)(lane & 4095), 90.0f);
    const n2o_vec3 d = n2o_sub(at.pos, eye.pos);
    const float x = n2o_dot(d, eye.right) - c->eye[0], y = n2o_dot(d, eye.up) - c->eye[1], depth = n2o_dot(d, eye.fwd) - c->eye[2];
    const float side = x * cosf(c->turn) + y * sinf(c->turn);
    if (depth < 64.0f)                      /* beside or behind the eye: as far out as sounds go */
        return side < 0.0f ? SIDE_MOST : -SIDE_MOST;
    const float seen = n2o_clamp(side * (float)g->focus / depth, -400.0f, 400.0f);
    return middle - centre - (int)seen;
}

/* ---------------------------------------------------------------- events */

static float pitch_of(const n2o_event *e)
{
    static const uint16_t k_chain[28] = {   /* 8008F790 */
        0x400, 0x464, 0x4CC, 0x530, 0x598, 0x5FC, 0x660, 0x6C4, 0x730, 0x794, 0x800, 0x8D8, 0x9A0, 0xA68,
        0xB30, 0xBF8, 0xCC0, 0xD88, 0xE50, 0xF18, 0x1000, 0x1190, 0x1320, 0x14B0, 0x1640, 0x17D0, 0x1960, 0x1AF0 };
    const int number = e->b >> 16;
    if ((e->b & N2O_HOW_MASK) == N2O_HOW_CHAIN)
        return (float)k_chain[number < 0 ? 0 : number > 27 ? 27 : number] / 1024.0f;
    if (e->a == N2O_SND_FALL && number > 0)
        return (float)number / 2048.0f;     /* 8004C528; the pack has it at 0x800 */
    if (e->a == N2O_SND_OFFSPRING_NEAR) {   /* 80038C94 */
        heard.random = n2o_random(heard.random);
        return 1.0f + (float)(heard.random & 63) / 1024.0f;
    }
    return 1.0f;
}

/* 8004C594: a chain is heard from the third on, and once more when it breaks. */
static bool chain_heard(int length)
{
    const bool now = length >= 3 || heard.chain >= 3;
    heard.chain = length;
    return now;
}

/* The level of a placed sound, before the options. */
static int placed_level(const n2o_game *g, const n2o_event *e, bool never_out)
{
    const int level = n2o_sound_near(ahead_of(g, near_view(g, e->z), e->z), never_out);
    return e->b & N2O_SOUND_SOFT ? level >> 1 : level;
}

/* The registers of an event; false: not heard. */
static bool registers_of(const n2o_game *g, const n2o_event *e, sound_level *out)
{
    const int option = heard.effect_volume, master = option * FULL >> 5;
    switch (e->b & N2O_HOW_MASK) {
    case N2O_HOW_HALF: *out = (sound_level){ master >> 1, master >> 1 }; break;
    case N2O_HOW_LEFT: *out = (sound_level){ 0xFFF * option >> 5, 0x7FF * option >> 5 }; break;
    case N2O_HOW_RIGHT: *out = (sound_level){ 0x7FF * option >> 5, 0xFFF * option >> 5 }; break;
    case N2O_HOW_AT: case N2O_HOW_AT_WIDE: case N2O_HOW_FOLLOW:
        *out = n2o_sound_sides(placed_level(g, e, false), from_centre(g, e->slot, e->z, e->lane), option, option);
        break;
    case N2O_HOW_AT_NEAR: case N2O_HOW_AT_NEAR_WIDE:
        *out = n2o_sound_sides(placed_level(g, e, true), from_centre(g, e->slot, e->z, e->lane), option, option);
        break;
    case N2O_HOW_SHOT: *out = n2o_sound_sides(528 * 32, from_centre(g, e->slot, e->z, e->lane), option, option); break;
    case N2O_HOW_BANG: {
        const int level = placed_level(g, e, false) * option >> 5;
        *out = (sound_level){ level, level };
        break;
    }
    case N2O_HOW_CHAIN:
        if (!chain_heard(e->b >> 16))
            return false;
        *out = (sound_level){ master, master };
        break;
    default: *out = (sound_level){ master, master };        /* PLAIN, SHIP, NOTE and AWARD differ only in phase */
    }
    return out->left > 0 || out->right > 0;
}

bool n2o_sound_of(const n2o_game *g, const n2o_event *e, sound_call *out)
{
    sound_level level;
    if (e->kind != N2O_EV_SOUND || e->a >= SOUNDS || !registers_of(g, e, &level))
        return false;
    *out = (sound_call){ .sfx = e->a, .pitch = pitch_of(e), .follows = (e->b & N2O_HOW_MASK) == N2O_HOW_FOLLOW };
    to_output(level, &out->volume, &out->pan);
    return out->volume > 0.0f;
}

static n2o_voice start(int sfx, float volume, float pan, float pitch)
{
    au_stop(heard.last[sfx]);
    heard.last[sfx] = au_play(sfx, volume, pan, pitch);
    return heard.last[sfx];
}

static void forget(int slot)
{
    for (int i = 0; i < FOLLOWERS; i++)
        if (heard.follow[i].slot == slot)
            heard.follow[i].used = 0;       /* 8004D2EC: it plays on where it is */
}

static void play_event(const n2o_game *g, const n2o_event *e)
{
    sound_call call;
    if (!n2o_sound_of(g, e, &call))
        return;
    const n2o_voice voice = start(call.sfx, call.volume, call.pan, call.pitch);
    if (!call.follows || e->slot >= N2O_OBJECTS)
        return;
    int at = 0;
    while (at < FOLLOWERS && heard.follow[at].used)
        at++;
    if (at == FOLLOWERS) {                  /* 8004D328 */
        at = heard.next_follower;
        heard.next_follower = (at + 1) % FOLLOWERS;
    }
    heard.follow[at] = (follower){ .voice = voice, .level = placed_level(g, e, false), .used = 1, .slot = e->slot,
                                   .serial = g->objects[e->slot].serial, .sfx = e->a };
}

/* 8004D384: the side goes on following the object, the loudness stays. */
static void followers_step(const n2o_game *g)
{
    for (int i = 0; i < FOLLOWERS; i++) {
        follower *f = &heard.follow[i];
        if (!f->used)
            continue;
        const n2o_object *o = &g->objects[f->slot];
        if (!n2o_object_active(o) || o->serial != f->serial || heard.last[f->sfx] != f->voice) {
            f->used = 0;
            continue;
        }
        float volume, pan;
        to_output(n2o_sound_sides(f->level, from_centre(g, f->slot, o->z, o->lane), heard.effect_volume, MENU_VOLUME_MAX + 1), &volume, &pan);
        au_update(f->voice, volume, pan, 1.0f);
    }
}

/* ---------------------------------------------------------------- engine and wind */

static void ambient_stop(void)
{
    au_stop(heard.engine);
    au_stop(heard.wind);
    heard.engine = heard.wind = 0;
}

/* The engine rises with the ship's own speed and gets louder while it brakes. On one side it is twice as loud as on the
 * other, and changes over in the middle of the picture; the original does that too (>> 4 against >> 5). */
static void engine_step(const n2o_game *g)
{
    const int s = heard.ambient_volume, middle = (g->split ? WIDE_SPLIT : WIDE) / 2;
    const n2o_player *p = &g->player[heard.listener];
    int pitch = p->step * 512 / 70 + 256;
    int level = p->brake_lag * 2 + 0x2000;
    level = level > FULL ? FULL : level < 0 ? 0 : level;
    const int off = middle - p->screen_x, far = off < 0 ? -off : off;
    const int other = (0xFF - (far > SIDE_MOST ? SIDE_MOST : far)) * level >> 8;
    const int near_side = level * s >> 4, far_side = other * s >> 5;
    float volume, pan;
    to_output(off > 0 ? (sound_level){ near_side, far_side } : (sound_level){ far_side, near_side }, &volume, &pan);
    pitch = pitch < 0 ? 0 : pitch;
    if (!heard.engine)
        heard.engine = au_play(LOOP, volume, pan, (float)pitch / 1024.0f);
    else
        au_update(heard.engine, volume, pan, (float)pitch / 1024.0f);
}

/* The wind is the same sample, by how much the tube bends where the camera is. */
static void wind_step(const n2o_game *g)
{
    const n2o_segment *bend = &g->data->level.segment[g->camera[0].segment % N2O_SEGMENTS_MAX];
    const int sideways = bend->turn_y < 0 ? -bend->turn_y : bend->turn_y, t = sideways + (bend->turn_x > 0 ? bend->turn_x : 0);
    const int level = t * heard.ambient_volume * 2;
    float volume, pan;
    to_output((sound_level){ level, level }, &volume, &pan);
    heard.wind_pitch += ((float)(t * 16 + 900) - heard.wind_pitch) * 0.125f;
    if (!heard.wind)
        heard.wind = au_play(LOOP, volume, 0.0f, heard.wind_pitch / 1024.0f);
    else
        au_update(heard.wind, volume, 0.0f, heard.wind_pitch / 1024.0f);
}

/* 8004D1C0: in the tube, but not on pages. A stopped game is quiet (8004DE38). */
static void ambient_step(const n2o_game *g)
{
    const bool flying = n2o_menu_world(g) && !(g->pause_flags & N2O_PAUSE_FROZEN);
    if (!flying || !g->data || !g->tube_length) {
        ambient_stop();
        return;
    }
    engine_step(g);
    wind_step(g);
}

/* ---------------------------------------------------------------- music: 8004CC34, 8004CEDC */

/* The CD's tracks have nothing to do with stages or menus: they play one after the other from the start of the program,
 * in order or shuffled, or one of them for ever. audio.h does not say when a track ends, so its length is counted. */
static void track_start(int track, bool loop)
{
    enum { HEADER = 96, FRAME = 8, FRAME_SAMPLES = 14, RATE = 32000, GAP = 30 };
    uint32_t size = au_music_bytes(track);
    for (int i = 1; !loop && size <= HEADER && i < TRACKS; i++) {      /* one that is missing is passed over, not waited for */
        plat_log("music: track %d is missing", track + 1);
        track = (track + 1) % TRACKS;
        size = au_music_bytes(track);
    }
    const int32_t steps = size > HEADER ? (int32_t)((uint64_t)(size - HEADER) / FRAME * FRAME_SAMPLES * 60 / RATE) : 0;
    heard.track = track;
    /* No file at all, no music: look again in ten seconds rather than in every step. */
    heard.track_steps = loop ? 0 : steps ? steps + GAP : 600;
    plat_log("music: track %d, %d s%s", track + 1, (int)(steps / 60), loop ? ", again and again" : "");
    au_music_play(track, loop);
}

static int shuffled(void)
{
    if (!heard.list_left) {
        for (int i = 0; i < TRACKS; i++)
            heard.list[i] = i;
        for (int i = TRACKS - 1; i > 0; i--) {
            heard.random = n2o_random(heard.random);
            const int j = heard.random * (i + 1) >> 16, swap = heard.list[i];
            heard.list[i] = heard.list[j];
            heard.list[j] = swap;
        }
        heard.list_left = TRACKS;
    }
    return heard.list[--heard.list_left];
}

static void music_choose(int choice)
{
    if (choice == heard.music_choice)
        return;
    heard.music_choice = choice;
    if (choice >= 2)
        track_start(choice - 2, true);
    else
        track_start(choice ? shuffled() : 0, false);
}

static void music_step(const n2o_game *g)
{
    if (heard.music_choice < 0)
        music_choose(0);
    if (heard.track_steps && !--heard.track_steps)
        track_start(heard.music_choice == 1 ? shuffled() : (heard.track + 1) % TRACKS, false);
    /* 2108 / 256 of the CD's 128 a notch. Silent, not stopped, under "Paused": au_pause would take the menu's sounds too. */
    const float volume = g->pause_flags & N2O_PAUSE_PAUSED ? 0.0f : n2o_clamp((float)heard.music_volume * (2108.0f / 256.0f / 128.0f) * OUTPUT, 0.0f, 1.0f);
    if (volume < heard.music_now || volume > heard.music_now)
        au_music_volume(volume);
    heard.music_now = volume;
}

/* ---------------------------------------------------------------- rumble */

static void rumble_event(const n2o_event *e)
{
    for (int who = 0; who < 2; who++) {
        if (e->who != who && e->who != N2O_BOTH)
            continue;
        if (e->a == 1 && heard.rumble_left[who])        /* a light one never replaces one still running */
            continue;
        heard.rumble_kind[who] = e->a;
        heard.rumble_left[who] = (int)e->b;
    }
}

int n2o_sound_rumble(int who)
{
    return heard.rumble_on && heard.rumble_left[who & 1] ? heard.rumble_kind[who & 1] : 0;
}

/* ---------------------------------------------------------------- for the others */

void n2o_sound_step(const n2o_game *g, const n2o_event *events, int count)
{
    for (int who = 0; who < 2; who++)
        heard.rumble_left[who] -= heard.rumble_left[who] > 0;
    for (int i = 0; i < count; i++) {
        const n2o_event *e = &events[i];
        if (e->kind == N2O_EV_SOUND)
            play_event(g, e);
        else if (e->kind == N2O_EV_SOUND_STOP)
            forget(e->slot);
        else if (e->kind == N2O_EV_RUMBLE)
            rumble_event(e);
    }
    followers_step(g);
    ambient_step(g);
    music_step(g);
}

void n2o_sound_reset(void)
{
    for (int i = 0; i < FOLLOWERS; i++) {
        if (heard.follow[i].used)
            au_stop(heard.follow[i].voice);
        heard.follow[i].used = 0;
    }
    ambient_stop();
    heard.chain = 0;
    heard.rumble_left[0] = heard.rumble_left[1] = 0;
}

static void from_middle(int sound, int level)
{
    float volume, pan;
    if (sound < 0 || sound >= SOUNDS)
        return;
    to_output((sound_level){ level, level }, &volume, &pan);
    start(sound, volume, pan, 1.0f);
}

void n2o_sound_menu(int sound) { from_middle(sound, heard.effect_volume * FULL >> 6); }
void n2o_sound_full(int sound) { from_middle(sound, heard.effect_volume * FULL >> 5); }

void n2o_sound_listen(int who) { heard.listener = who & 1; }

void n2o_sound_options(const n2o_menu *m)
{
    heard.effect_volume = m->effect_volume;
    heard.ambient_volume = m->ambient_volume;
    heard.music_volume = m->music_volume;
    heard.mono = m->mono != 0;
    heard.rumble_on = m->rumble != 0;
    music_choose(m->music_choice);
}
