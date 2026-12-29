/* Window, input, command line and the main loop. */
#include "platform.h"
#include "render_vk.h"
#include "n2o/bench.h"
#include "n2o/platform.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STICK_DEAD_ZONE 0.2f
#define TRIGGER_HELD 8000

typedef struct {
    n2o_config game;
    const char* data;
    int width, height;
    bool headless;
} options;

static int shown_update;                    /* --update */
static const char k_usage[] =
    "usage: n2o [options]\n"
    "  --data DIR        converted assets (default: ../build-assets/linux beside the program)\n"
    "  --level N         start in tube N, 0-29\n"
    "  --size WxH        window or picture size (default 1280x720)\n"
    "  --headless        no window: draw offscreen\n"
    "  --frames N        quit after N frames\n"
    "  --capture FILE    write the last of --frames as a PPM\n"
    "  --dt SECONDS      fixed time per frame instead of the clock\n"
    "  --script FILE     scripted input\n"
    "  --lod CHAINS      detailed insects near/middle/far, such as 1200/600/0:160/48x8 (n2o/look.h)\n"
    "  --look DIGITS     instead of the saved look: 0 new, 1 original, for textures, models, walls, motion\n"
    "  --tour N          let the computer fly every stage from --level on, showing N steps of each, then quit\n"
    "  --bench N         compare chains of detailed insects over N pictures of each scene, then quit\n"
    "  --net-host        wait for a player at once, as on the network page\n"
    "  --net-join ADDR   join the game at this IPv4 address at once\n"
    "  --net-port N      UDP port instead of 27100\n"
    "  --net-local       use the network only inside this machine: 127.0.0.1, no announcements to others\n"
    "  --net-pilot N     in a network game: 1 the computer plays, 2 and the host leaves a while after the first level\n"
    "  --update N        show the 3DS's line about a newer version: 1 offered, 2 loading, 3 installing, 4 ready, 5 failed\n"
    "N2O_VALIDATION=1 in the environment turns on the Vulkan validation layer.\n";

static bool parse_int(const char* text, int lowest, int* out)
{
    char* end;
    errno = 0;
    const long v = strtol(text, &end, 10);
    if (end == text || *end || errno || v < lowest || v > INT_MAX)
        return false;
    *out = (int)v;
    return true;
}

static bool parse_float(const char* text, float* out)
{
    char* end;
    *out = strtof(text, &end);
    return end != text && !*end && isfinite(*out) && *out > 0.0f;
}

static bool parse_size(const char* text, int* width, int* height)
{
    char left[16];
    const char* x = strchr(text, 'x');
    if (!x || (size_t)(x - text) >= sizeof left)
        return false;
    memcpy(left, text, (size_t)(x - text));
    left[x - text] = 0;
    return parse_int(left, 1, width) && parse_int(x + 1, 1, height) && *width <= 16384 && *height <= 16384;
}

static bool parse_options(int argc, char** argv, options* o)
{
    static char script[PATH_MAX];
    *o = (options){ .game.start_level = -1, .width = 1280, .height = 720 };
    for (int i = 1; i < argc; i++) {
        const char* name = argv[i];
        if (!strcmp(name, "--headless")) {
            o->headless = true;
            continue;
        }
        if (!strcmp(name, "--net-host")) {
            o->game.net = 1;
            continue;
        }
        if (!strcmp(name, "--net-local")) {
            o->game.net_local = 1;
            continue;
        }
        const char* value = i + 1 < argc ? argv[++i] : NULL;
        bool ok = value != NULL;
        if (!strcmp(name, "--data"))
            o->data = value;
        else if (!strcmp(name, "--lod"))
            o->game.lod = value;
        else if (!strcmp(name, "--look"))
            o->game.look = value;
        else if (!strcmp(name, "--net-join")) {
            o->game.net = 2;
            o->game.net_address = value;
        } else if (!strcmp(name, "--net-port"))
            ok = ok && parse_int(value, 1, &o->game.net_port) && o->game.net_port < 65536;
        else if (!strcmp(name, "--net-pilot"))
            ok = ok && parse_int(value, 1, &o->game.net_pilot) && o->game.net_pilot < 3;
        else if (!strcmp(name, "--tour"))
            ok = ok && parse_int(value, 1, &o->game.tour);
        else if (!strcmp(name, "--bench"))
            ok = ok && parse_int(value, 1, &o->game.bench);
        else if (!strcmp(name, "--level"))
            ok = ok && parse_int(value, 0, &o->game.start_level) && o->game.start_level < 30;
        else if (!strcmp(name, "--frames"))
            ok = ok && parse_int(value, 1, &o->game.max_frames);
        else if (!strcmp(name, "--capture"))
            o->game.capture_path = value;
        else if (!strcmp(name, "--script")) {
            ok = ok && realpath(value, script);     /* absolute: the core reads files from the data folder */
            o->game.script_path = script;
        } else if (!strcmp(name, "--dt"))
            ok = ok && parse_float(value, &o->game.fixed_dt);
        else if (!strcmp(name, "--update"))
            ok = ok && parse_int(value, 1, &shown_update) && shown_update <= N2O_UPDATE_FAILED;
        else if (!strcmp(name, "--size"))
            ok = ok && parse_size(value, &o->width, &o->height);
        else
            ok = false;
        if (!ok) {
            fprintf(stderr, "n2o: bad option %s%s%s\n%s", name, value ? " " : "", value ? value : "", k_usage);
            return false;
        }
    }
    if (o->game.capture_path && !o->game.max_frames) {
        fprintf(stderr, "n2o: --capture needs --frames\n");
        return false;
    }
    return true;
}

/* ---- input ---- */

static const struct { SDL_Scancode key; uint32_t button; } k_keys[] = {
    { SDL_SCANCODE_UP, N2O_PAD_UP }, { SDL_SCANCODE_DOWN, N2O_PAD_DOWN },
    { SDL_SCANCODE_LEFT, N2O_PAD_LEFT }, { SDL_SCANCODE_RIGHT, N2O_PAD_RIGHT },
    { SDL_SCANCODE_X, N2O_PAD_CROSS }, { SDL_SCANCODE_SPACE, N2O_PAD_CROSS },
    { SDL_SCANCODE_C, N2O_PAD_CIRCLE }, { SDL_SCANCODE_Z, N2O_PAD_SQUARE }, { SDL_SCANCODE_S, N2O_PAD_TRIANGLE },
    { SDL_SCANCODE_Q, N2O_PAD_L1 }, { SDL_SCANCODE_E, N2O_PAD_R1 },
    { SDL_SCANCODE_1, N2O_PAD_L2 }, { SDL_SCANCODE_3, N2O_PAD_R2 },
    { SDL_SCANCODE_RETURN, N2O_PAD_START }, { SDL_SCANCODE_BACKSPACE, N2O_PAD_SELECT },
};

/* By position, so the bottom button is Cross on any controller. */
static const struct { SDL_GamepadButton from; uint32_t button; } k_buttons[] = {
    { SDL_GAMEPAD_BUTTON_DPAD_UP, N2O_PAD_UP }, { SDL_GAMEPAD_BUTTON_DPAD_DOWN, N2O_PAD_DOWN },
    { SDL_GAMEPAD_BUTTON_DPAD_LEFT, N2O_PAD_LEFT }, { SDL_GAMEPAD_BUTTON_DPAD_RIGHT, N2O_PAD_RIGHT },
    { SDL_GAMEPAD_BUTTON_SOUTH, N2O_PAD_CROSS }, { SDL_GAMEPAD_BUTTON_EAST, N2O_PAD_CIRCLE },
    { SDL_GAMEPAD_BUTTON_WEST, N2O_PAD_SQUARE }, { SDL_GAMEPAD_BUTTON_NORTH, N2O_PAD_TRIANGLE },
    { SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, N2O_PAD_L1 }, { SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, N2O_PAD_R1 },
    { SDL_GAMEPAD_BUTTON_START, N2O_PAD_START }, { SDL_GAMEPAD_BUTTON_BACK, N2O_PAD_SELECT },
};

static SDL_Gamepad* gamepads[2];

static void gamepad_added(SDL_JoystickID id)
{
    for (int i = 0; i < 2; i++)
        if (!gamepads[i]) {
            gamepads[i] = SDL_OpenGamepad(id);
            if (gamepads[i])
                plat_log("pad %d: %s", i + 1, SDL_GetGamepadName(gamepads[i]));
            return;
        }
}

static void gamepad_removed(SDL_JoystickID id)
{
    for (int i = 0; i < 2; i++)
        if (gamepads[i] && SDL_GetGamepadID(gamepads[i]) == id) {
            SDL_CloseGamepad(gamepads[i]);
            gamepads[i] = NULL;
        }
}

void plat_rumble(int who, int strength)
{
    static int current[2];
    if (who < 0 || who > 1 || !gamepads[who] || (strength == 0 && current[who] == 0))
        return;
    current[who] = strength;                    /* renewed every step, so it stops by itself if we stall */
    SDL_RumbleGamepad(gamepads[who], strength == 2 ? 0xC000 : 0, strength ? 0x6000 : 0, 100);
}

bool plat_has_rumble(void) { return true; }     /* a gamepad may be plugged in later */
bool plat_local_players(void) { return true; }  /* two gamepads */
bool plat_has_wide_mode(void) { return false; } /* no 800x240 here: that is the 3DS's other top-screen mode */
bool plat_has_aa_2x(void) { return false; }   /* no display-transfer supersampling here: that is the 3DS's */

/* Only the 3DS updates itself. --update shows what it says there, as one of n2o_update_state. */
n2o_update plat_update(void) { return (n2o_update){ (n2o_update_state)shown_update, 40 }; }
void plat_update_do(n2o_update_wish wish) { (void)wish; }

/* The keyboard has the PS1's, like the original's texts. */
n2o_signs plat_signs(void)
{
    SDL_Gamepad* pad = gamepads[0] ? gamepads[0] : gamepads[1];
    if (!pad)
        return N2O_SIGNS_PLAYSTATION;
    switch (SDL_GetGamepadType(pad)) {
    case SDL_GAMEPAD_TYPE_PS3: case SDL_GAMEPAD_TYPE_PS4: case SDL_GAMEPAD_TYPE_PS5: return N2O_SIGNS_PLAYSTATION;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO: case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT: case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: return N2O_SIGNS_3DS;      /* the same letters at the same places */
    default: return N2O_SIGNS_XBOX;
    }
}

static void read_gamepad(SDL_Gamepad* from, n2o_pad* pad)
{
    for (size_t i = 0; i < sizeof k_buttons / sizeof *k_buttons; i++)
        if (SDL_GetGamepadButton(from, k_buttons[i].from))
            pad->held |= k_buttons[i].button;
    if (SDL_GetGamepadAxis(from, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > TRIGGER_HELD)
        pad->held |= N2O_PAD_L2;
    if (SDL_GetGamepadAxis(from, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > TRIGGER_HELD)
        pad->held |= N2O_PAD_R2;
    const float x = (float)SDL_GetGamepadAxis(from, SDL_GAMEPAD_AXIS_LEFTX) / 32767.0f;
    const float y = -(float)SDL_GetGamepadAxis(from, SDL_GAMEPAD_AXIS_LEFTY) / 32767.0f;     /* SDL's y grows down */
    const float length = sqrtf(x * x + y * y);
    if (length > STICK_DEAD_ZONE) {
        /* Starts at zero at the edge of the dead zone and is never longer than 1. */
        const float scale = n2o_clamp((length - STICK_DEAD_ZONE) / (1.0f - STICK_DEAD_ZONE), 0.0f, 1.0f) / length;
        pad->stick_x = x * scale;
        pad->stick_y = y * scale;
    }
}

static void read_pads(n2o_pad pads[2])
{
    memset(pads, 0, 2 * sizeof *pads);
    const bool* keys = SDL_GetKeyboardState(NULL);
    if (!(SDL_GetModState() & SDL_KMOD_ALT))        /* Alt+Enter is not Start */
        for (size_t i = 0; i < sizeof k_keys / sizeof *k_keys; i++)
            if (keys[k_keys[i].key])
                pads[0].held |= k_keys[i].button;
    for (int i = 0; i < 2; i++)
        if (gamepads[i])
            read_gamepad(gamepads[i], &pads[i]);
}

/* ---- main loop ---- */

/* The CPU's time only: this machine's say nothing about a console, but the draws and vertices do. */
static void bench_line(const char* text) { plat_log("%s", text); }
static bool frame(const n2o_config* game, const n2o_pad pads[2])
{
    const uint64_t begin = plat_time_ns();
    const bool more = n2o_app_frame(pads);
    const uint32_t us = (uint32_t)((plat_time_ns() - begin) / 1000u);
    if (game->bench && more)
        n2o_bench_add(&(n2o_bench_sample){ .cpu_us = us, .frame_us = us });
    else if (game->bench)
        n2o_bench_report(bench_line);
    return more;
}

static bool handle_events(SDL_Window* window)
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_EVENT_QUIT:
            return false;
        case SDL_EVENT_KEY_DOWN:
            if (e.key.scancode == SDL_SCANCODE_ESCAPE)
                return false;
            if (!e.key.repeat && (e.key.scancode == SDL_SCANCODE_F11 ||
                                  (e.key.scancode == SDL_SCANCODE_RETURN && e.key.mod & SDL_KMOD_ALT)))
                SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
            break;
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            rdvk_resize(e.window.data1, e.window.data2);
            break;
        case SDL_EVENT_GAMEPAD_ADDED:
            gamepad_added(e.gdevice.which);
            break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            gamepad_removed(e.gdevice.which);
            break;
        default:
            break;
        }
    }
    return true;
}

static SDL_Window* open_window(const options* o)
{
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        plat_log("SDL: %s", SDL_GetError());
        return NULL;
    }
    SDL_Window* window = SDL_CreateWindow("N2O", o->width, o->height,
        SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!window) {
        plat_log("SDL: no window: %s", SDL_GetError());
        return NULL;
    }
    int width = o->width, height = o->height;
    SDL_GetWindowSizeInPixels(window, &width, &height);
    rdvk_configure(window, width, height);
    return window;
}

int main(int argc, char** argv)
{
    options o;
    if (!parse_options(argc, argv, &o))
        return 2;
    if (o.data) {
        platform_set_data_dir(o.data);
    } else {
        char path[PATH_MAX];
        const char* base = SDL_GetBasePath();
        snprintf(path, sizeof path, "%s../build-assets/linux", base ? base : "./");
        platform_set_data_dir(path);
    }

    SDL_Window* window = NULL;
    if (o.headless) {
        SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");    /* test runs are silent */
        rdvk_configure(NULL, o.width, o.height);
    } else if (!(window = open_window(&o))) {
        SDL_Quit();
        return 1;
    }

    const bool started = n2o_app_init(&o.game);
    if (started) {
        for (;;) {
            n2o_pad pads[2] = { { 0 } };
            if (window) {
                if (!handle_events(window))
                    break;
                read_pads(pads);
                if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED)
                    SDL_Delay(10);      /* nothing is presented, so nothing paces the loop */
            } else if (o.game.net)
                SDL_Delay(16);          /* the other machine's clock runs as fast as any other */
            if (!frame(&o.game, pads) || rdvk_failed())
                break;
        }
    }
    const bool failed = !started || rdvk_failed();
    n2o_app_shutdown();
    for (int i = 0; i < 2; i++)
        if (gamepads[i])
            SDL_CloseGamepad(gamepads[i]);
    if (window)
        SDL_DestroyWindow(window);
    SDL_Quit();
    if (rdvk_validation_errors()) {
        plat_log("%u validation messages", rdvk_validation_errors());
        return 3;
    }
    return failed ? 1 : 0;
}
