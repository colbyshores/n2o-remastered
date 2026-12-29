/* Compares the game's C with the original's results. How to use it: the top of diff.py. */
#ifndef N2O_TEST_DIFF_H
#define N2O_TEST_DIFF_H

#include "n2o/game/level.h"
#include "n2o/platform.h"

#include <stdio.h>

typedef struct { uint32_t address, arg[4]; } n2o_diff_call;
typedef struct {
    int count, calls;
    int32_t arg[16];                        /* the original's arguments, then `extra` */
    int32_t result;                         /* what it returned */
    n2o_diff_call call[32];                 /* calls to stubbed functions */
} n2o_diff_case;
typedef int32_t (*n2o_diff_fn)(n2o_game *g, const n2o_diff_case *c);
typedef enum { N2O_DIFF_NO_RESULT, N2O_DIFF_S32, N2O_DIFF_U16, N2O_DIFF_S16, N2O_DIFF_OBJECT } n2o_diff_result;

/* Runs every case of build-test/game/NAME.cases. `ignore`: field names, separated by spaces, that may differ.
 * Returns the number of cases that differ and prints the first few; a missing file is an error. */
int n2o_diff_run(const char *name, n2o_diff_fn fn, n2o_diff_result result, const char *ignore);
/* A table written by diff.rows; exits when it is missing. Not to be freed. */
const int32_t *n2o_diff_rows(const char *name, int width, int *count);

bool n2o_diff_available(void);              /* false: no disc, so nothing was generated */
/* The disc's levels and tables as the converter will pack them. */
n2o_data *n2o_diff_data(void);

n2o_object *n2o_diff_object(n2o_game *g, int32_t address);
int32_t n2o_diff_address(const n2o_game *g, const n2o_object *o);       /* NULL: 0 */
uint32_t n2o_diff_before(uint32_t address, int bytes);  /* the original's memory in the current case, little-endian */
uint32_t n2o_diff_after(uint32_t address, int bytes);
#define N2O_DIFF_GAME 0x8011B160u           /* + the offsets of STATE.md */

/* Plain checks. */
extern int n2o_failures;
extern bool n2o_test_local;                  /* seams.c: whether two can play on one machine */
extern bool n2o_test_rumble;                 /* seams.c: whether the controller has a motor */
extern bool n2o_test_wide;                   /* seams.c: whether the top screen can do 800x240 */
extern bool n2o_test_aa;                     /* seams.c: whether the target can do 2x1 display-transfer supersampling */
extern n2o_update n2o_test_update;           /* what plat_update says, and the last wish of plat_update_do */
extern int n2o_test_wish;
#define CHECK(x) do { if (!(x)) { printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #x); n2o_failures++; } } while (0)

#endif
