/* A little JSON, for the files a player may read and change: objects, whole numbers, true and false, words. A value is known by
 * its path, "sound.music". Lists and fractions are read but not used. */
#ifndef N2O_GAME_JSON_H
#define N2O_GAME_JSON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { JSON_PATH = 64, JSON_TEXT = 64, JSON_DEPTH = 8 };

typedef struct { char *out; size_t size, used; char path[JSON_PATH]; bool any; } json_out;
void json_begin(json_out *j, char *out, size_t size);
/* Values of one object have to come one after the other. */
void json_number(json_out *j, const char *path, int32_t value);
void json_truth(json_out *j, const char *path, bool value);
void json_word(json_out *j, const char *path, const char *value);
size_t json_end(json_out *j);               /* its length; 0: `size` was too little */

typedef enum { JSON_NUMBER, JSON_TRUTH, JSON_WORD } json_kind;
typedef struct { const char *path; json_kind kind; int32_t number; const char *word; } json_value;      /* number: also 0 or 1 of a truth */
typedef void (*json_take)(void *to, const json_value *value);
/* False: it is no JSON, or cut off; then `take` has not been called at all. */
bool json_read(const char *text, size_t size, json_take take, void *to);

#endif
