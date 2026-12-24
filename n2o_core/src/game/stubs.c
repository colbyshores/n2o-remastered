/* Stand-ins for the modules that are not written yet, so that everything links. All are weak: the real function in any
 * other file simply wins. Delete a module's block here when the module is complete. */
#include "n2o/game/camera.h"
#include "n2o/game/enemy.h"
#include "n2o/game/menu.h"
#include "n2o/game/rules.h"
#include "n2o/game/sound.h"
#include "n2o/game/view.h"
#include "n2o/game/weapon.h"

#define STUB __attribute__((weak))
#define U(x) (void)(x)

/* ---- module 2: ship and camera */
STUB void n2o_ship_step(n2o_game *g, int who, const n2o_input *in) { U(g); U(who); U(in); }
STUB n2o_touch n2o_ship_touch(n2o_game *g, int who, const n2o_object *o) { U(g); U(who); U(o); return N2O_MISS; }
STUB void n2o_ship_hit(n2o_game *g, int who, const n2o_object *o) { U(g); U(who); U(o); }
STUB void n2o_ship_grazed(n2o_game *g, int who, const n2o_object *o) { U(g); U(who); U(o); }
STUB void n2o_ship_wall(n2o_game *g, int who, bool right) { U(g); U(who); U(right); }
STUB void n2o_ships_place(n2o_game *g) { U(g); }
STUB void n2o_ships_reset(n2o_game *g, int fly) { U(g); U(fly); }
STUB int n2o_ship_brake_limit(int ship) { U(ship); return 4000; }
STUB void n2o_camera_step(n2o_game *g, int view) { U(g); U(view); }
STUB void n2o_camera_reset(n2o_game *g) { U(g); }

/* ---- module 3: weapons */
STUB bool n2o_fire(n2o_game *g, int who, n2o_trigger t) { U(g); U(who); U(t); return false; }
STUB bool n2o_shot_step(n2o_game *g, n2o_object *o) { U(g); U(o); return false; }
STUB void n2o_weapon_give(n2o_game *g, int who, int weapon, int shots) { U(g); U(who); U(weapon); U(shots); }
STUB int n2o_weapon_shots(int ship, int weapon) { U(ship); U(weapon); return 0; }
STUB void n2o_weapon_reset(n2o_game *g, int who) { U(g); U(who); }
STUB void n2o_stock_add(n2o_game *g, int who, int shields, int firewalls) { U(g); U(who); U(shields); U(firewalls); }
STUB n2o_object *n2o_hit_test(n2o_game *g, const n2o_object *o, int behind, int length, int half_lanes, uint16_t mask, bool skip_pickups)
{
    U(g); U(o); U(behind); U(length); U(half_lanes); U(mask); U(skip_pickups);
    return NULL;
}

/* ---- module 4: enemies */
STUB void n2o_enemy_spawn(n2o_game *g, n2o_object *egg) { U(g); U(egg); }
STUB bool n2o_enemy_step(n2o_game *g, n2o_object *o) { U(g); U(o); return false; }
STUB void n2o_enemy_seen(n2o_game *g, n2o_object *o, int ring) { U(g); U(o); U(ring); }
STUB void n2o_enemy_passed(n2o_game *g, n2o_object *o) { U(g); U(o); }
STUB int32_t n2o_spawn_ahead(n2o_game *g, int turn) { U(turn); return n2o_wrap(g, g->camera[0].z + 0x3400); }
STUB int32_t n2o_spawn_behind(const n2o_game *g, int turn) { U(turn); return g->camera[0].z; }
STUB void n2o_caterpillar_split(n2o_game *g, int id) { U(g); U(id); }

/* ---- module 5: rules */
STUB void n2o_step(n2o_game *g, const n2o_input in[2]) { U(g); U(in); }
STUB void n2o_kill(n2o_game *g, n2o_object *o, int who, bool special) { U(g); U(o); U(who); U(special); }
STUB void n2o_life_lost(n2o_game *g, int who) { U(g); U(who); }
STUB void n2o_population_add(n2o_game *g, int count) { U(g); U(count); }
STUB void n2o_score_add(n2o_game *g, int who, int32_t points) { U(g); U(who); U(points); }
STUB void n2o_coins_add(n2o_game *g, int who, int32_t coins) { U(g); U(who); U(coins); }
STUB void n2o_life_add(n2o_game *g, int who) { U(g); U(who); }
STUB void n2o_star_add(n2o_game *g, int who, int stars) { U(g); U(who); U(stars); }
STUB bool n2o_play_start(n2o_game *g, int stage, n2o_players players) { U(g); U(stage); U(players); return false; }
STUB bool n2o_play_next(n2o_game *g, int stage, int bonus) { U(g); U(stage); U(bonus); return false; }
STUB n2o_result n2o_play_result(const n2o_game *g) { U(g); return N2O_GOING; }
STUB void n2o_pause_set(n2o_game *g, n2o_pause flags, bool on) { U(g); U(flags); U(on); }
STUB void n2o_help_done(n2o_game *g) { U(g); }
STUB void n2o_attract_set(n2o_game *g, bool on) { U(g); U(on); }

/* ---- module 6: view */
STUB bool n2o_art_load(const n2o_pack *pack) { U(pack); return false; }
STUB bool n2o_art_level(const n2o_game *g) { U(g); return false; }
STUB void n2o_art_free(void) { }
STUB void n2o_view_reset(void) { }
STUB void n2o_view_events(const n2o_game *now) { U(now); }
STUB void n2o_scene_clear(n2o_scene *out) { out->world_count[0] = out->world_count[1] = out->flat_count = 0; }
STUB void n2o_view_build(const n2o_game *before, const n2o_game *now, float t, int view, n2o_scene *out)
{
    U(before); U(now); U(t); U(view); U(out);
}
STUB void n2o_hud_build(const n2o_game *now, n2o_scene *out) { U(now); U(out); }
STUB void n2o_flat_image(n2o_scene *out, int image, float x, float y, float w, float h, const float color[4], int blend)
{
    U(out); U(image); U(x); U(y); U(w); U(h); U(color); U(blend);
}
STUB float n2o_flat_text(n2o_scene *out, const char *text, float x, float y, float scale, const float color[4])
{
    U(out); U(text); U(x); U(y); U(scale); U(color);
    return 0.0f;
}
STUB float n2o_flat_text_width(const char *text, float scale) { U(text); U(scale); return 0.0f; }
STUB void n2o_flat_model(n2o_scene *out, int model, float x, float y, float size, float spin)
{
    U(out); U(model); U(x); U(y); U(size); U(spin);
}

/* ---- module 7: menus, saves, sound */
STUB void n2o_menu_init(n2o_menu *m, const n2o_pack *pack) { U(m); U(pack); }
STUB void n2o_menu_open(n2o_menu *m, n2o_page page) { m->page = (uint8_t)page; }
STUB void n2o_menu_step(n2o_menu *m, n2o_game *g, const n2o_input in[2]) { U(m); U(g); U(in); }
STUB void n2o_menu_build(const n2o_menu *m, n2o_scene *out) { U(m); U(out); }
STUB bool n2o_menu_running(const n2o_menu *m) { U(m); return true; }
STUB void n2o_menu_input(n2o_menu *m, const n2o_pad pads[2], bool in_menu, n2o_input out[2]) { U(m); U(pads); U(in_menu); U(out); }
STUB bool n2o_save_write(const n2o_menu *m, const n2o_game *g) { U(m); U(g); return false; }
STUB bool n2o_save_read(n2o_menu *m, n2o_game *g) { U(m); U(g); return false; }
STUB const char *n2o_text(int number) { U(number); return ""; }
STUB void n2o_sound_step(const n2o_game *g, const n2o_event *events, int count) { U(g); U(events); U(count); }
STUB void n2o_sound_reset(void) { }
STUB void n2o_sound_menu(int sound) { U(sound); }
STUB void n2o_sound_options(const n2o_menu *m) { U(m); }
