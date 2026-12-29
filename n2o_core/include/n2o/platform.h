/* What the core needs from a target besides drawing and sound. */
#ifndef N2O_PLATFORM_H
#define N2O_PLATFORM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The PS1 pad, bit set = held. */
enum {
    N2O_PAD_SELECT = 1 << 0, N2O_PAD_START = 1 << 3,
    N2O_PAD_UP = 1 << 4, N2O_PAD_RIGHT = 1 << 5, N2O_PAD_DOWN = 1 << 6, N2O_PAD_LEFT = 1 << 7,
    N2O_PAD_L2 = 1 << 8, N2O_PAD_R2 = 1 << 9, N2O_PAD_L1 = 1 << 10, N2O_PAD_R1 = 1 << 11,
    N2O_PAD_TRIANGLE = 1 << 12, N2O_PAD_CIRCLE = 1 << 13, N2O_PAD_CROSS = 1 << 14, N2O_PAD_SQUARE = 1 << 15,
};
typedef struct { uint32_t held; float stick_x, stick_y; } n2o_pad;   /* stick -1..1, y up */
/* What is printed on the buttons of a controller. The place of a button counts, not its letter: B of a 3DS and A of an Xbox
 * controller are both N2O_PAD_CROSS. */
typedef enum { N2O_SIGNS_AUTO, N2O_SIGNS_PLAYSTATION, N2O_SIGNS_3DS, N2O_SIGNS_XBOX, N2O_SIGNS_COUNT } n2o_signs;
/* The signs of the controller in use; never N2O_SIGNS_AUTO. */
n2o_signs plat_signs(void);

void plat_log(const char* format, ...) __attribute__((format(printf, 1, 2)));
uint64_t plat_time_ns(void);    /* monotonic */
/* Vibration of player `who` (0 or 1): 0 none, 1 light, 2 strong. Call every step; the 3DS has none. */
void plat_rumble(int who, int strength);
bool plat_has_rumble(void);     /* false: the option for it is not shown */
bool plat_local_players(void);  /* false: one set of buttons (3DS), so no games for two on one screen */
bool plat_has_wide_mode(void);  /* false: no 800x240 top screen here (Linux, the Old 2DS), so the option is not shown */
bool plat_has_aa_2x(void);  /* false: no display-transfer supersampling here (Linux), so the option is not shown; every 3DS model has it */
/* Any thread. Whole file into malloc'd memory, relative to the data directory; NULL if missing or short. */
void* plat_read_file(const char* path, size_t* size);
/* Any thread. `size` bytes at `offset` of such a file; false if they are not all there. */
bool plat_read_range(const char* path, uint32_t offset, void* data, uint32_t size);
/* 0 if missing. */
uint32_t plat_file_size(const char* path);
/* Saves live outside the read-only data. */
bool plat_save_write(const char* name, const void* data, size_t size);
bool plat_save_read(const char* name, void* data, size_t size);
void* plat_save_load(const char* name, size_t* size);     /* whatever its size, into malloc'd memory; NULL if there is none */

/* A newer version of the program itself, on the 3DS's installed title only (n2o_3ds/src/update_3ds.cpp); elsewhere there never is
 * one. Neither call waits for the network. Ask in every step of the title page. */
typedef enum { N2O_UPDATE_NONE, N2O_UPDATE_OFFERED, N2O_UPDATE_LOADING, N2O_UPDATE_INSTALLING, N2O_UPDATE_READY, N2O_UPDATE_FAILED } n2o_update_state;
typedef struct { n2o_update_state state; int percent; } n2o_update;
n2o_update plat_update(void);
/* INSTALL what is offered; CANCEL the download; RESTART into it once the program ends; DROP: give its memory back, which is needed
 * before a level is loaded for play. That may take a second. Without an updater nothing happens. */
typedef enum { N2O_UPDATE_INSTALL, N2O_UPDATE_CANCEL, N2O_UPDATE_RESTART, N2O_UPDATE_DROP } n2o_update_wish;
void plat_update_do(n2o_update_wish wish);

/* Sockets, for as long as something is open on the network page or a network game goes on (n2o/net.h). ENet uses them.
 * False: there is no network. The 3DS lends its socket service a megabyte between the two calls. */
bool plat_net_start(void);
void plat_net_stop(void);
/* This machine's IPv4 address on its network, for the page of a host; false if there is none. After plat_net_start. */
bool plat_net_address(uint8_t ip[4]);

/* The core's whole life, called by each target's main(). */
typedef struct {
    int start_level;            /* -1: normal boot */
    int max_frames;             /* 0: run until quit */
    const char* capture_path;   /* NULL, or where to write the last frame of a max_frames run */
    const char* script_path;    /* NULL, or a scripted input file (tests) */
    float fixed_dt;             /* 0: real clock; else seconds per rendered frame (tests) */
    const char* lod;            /* NULL: the target's own chain of detailed models; else as n2o_lod_parse (look.h) reads it */
    const char* look;           /* NULL: what the player chose; else four digits, 0 new and 1 original: textures, models, walls, motion */
    int tour;                   /* 0, or steps to show of each stage from start_level on, flown by the computer, then quit (tests) */
    int bench;                  /* 0, or bench.h instead of the game: 1, or that many pictures of each scene */
    int net;                    /* 0, or into a network game at once: 1 as host, 2 joining net_address (tests) */
    const char* net_address;    /* "127.0.0.1" */
    int net_port;               /* 0: the usual one */
    int net_local;              /* 1: the network is only this machine: nothing is sent to any other (tests) */
    int net_pilot;              /* 1: in a network game the computer flies and agrees to every page; 2: and quits after a level (tests) */
    int cpu_walls;              /* 1 or 2: walls that move are made by the CPU, the picture to compare with (tests) */
} n2o_config;

bool n2o_app_init(const n2o_config* config);
/* One rendered frame. pads[1] is all zero without a second controller. False = quit. */
bool n2o_app_frame(const n2o_pad pads[2]);
void n2o_app_shutdown(void);

#endif
