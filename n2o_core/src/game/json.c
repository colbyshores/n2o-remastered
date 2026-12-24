/* json.h: written value by value, read by going down into each object. */
#include "json.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* ---------------------------------------------------------------- writing */

static void put(json_out *j, const char *form, ...) __attribute__((format(printf, 2, 3)));
static void put(json_out *j, const char *form, ...)
{
    va_list values;
    if (j->used >= j->size)
        return;
    va_start(values, form);
    const int n = vsnprintf(j->out + j->used, j->size - j->used, form, values);
    va_end(values);
    j->used = n < 0 ? j->size : j->used + (size_t)n;
}

static void new_line(json_out *j, int depth) { put(j, "\n%*s", depth * 2, ""); }

static int depth_of(const char *path)
{
    int n = 1;
    for (; *path; path++)
        n += *path == '.';
    return n;
}

/* Closes and opens objects between the last value and this one, and writes the name. */
static void name(json_out *j, const char *path)
{
    size_t same = 0;                        /* what both paths have in common, up to and with a full stop */
    for (size_t i = 0; path[i] && path[i] == j->path[i]; i++)
        if (path[i] == '.')
            same = i + 1;
    for (int depth = depth_of(j->path + same); j->any && depth > 1; depth--) {
        new_line(j, depth_of(j->path) - (depth_of(j->path + same) - depth) - 1);
        put(j, "}");
    }
    if (j->any)
        put(j, ",");
    const char *part = path + same;
    int depth = depth_of(path) - depth_of(part) + 1;
    for (const char *stop; (stop = strchr(part, '.')); part = stop + 1, depth++) {
        new_line(j, depth);
        put(j, "\"%.*s\": {", (int)(stop - part), part);
    }
    new_line(j, depth);
    put(j, "\"%s\": ", part);
    snprintf(j->path, sizeof j->path, "%s", path);
    j->any = true;
}

void json_begin(json_out *j, char *out, size_t size)
{
    *j = (json_out){ .out = out, .size = size };
    put(j, "{");
}

void json_number(json_out *j, const char *path, int32_t value) { name(j, path); put(j, "%ld", (long)value); }
void json_truth(json_out *j, const char *path, bool value) { name(j, path); put(j, "%s", value ? "true" : "false"); }

void json_word(json_out *j, const char *path, const char *value)
{
    name(j, path);
    put(j, "\"");
    for (; *value; value++)
        if (*value == '"' || *value == '\\')
            put(j, "\\%c", *value);
        else if ((unsigned char)*value >= ' ')
            put(j, "%c", *value);
    put(j, "\"");
}

size_t json_end(json_out *j)
{
    for (int depth = j->any ? depth_of(j->path) - 1 : 0; depth >= 0; depth--) {
        new_line(j, depth);
        put(j, "}");
    }
    put(j, "\n");
    return j->used < j->size ? j->used : 0;
}

/* ---------------------------------------------------------------- reading */

typedef struct { const char *at, *end; json_take take; void *to; char path[JSON_PATH]; } reader;

static void blank(reader *r)
{
    while (r->at < r->end && (*r->at == ' ' || *r->at == '\t' || *r->at == '\n' || *r->at == '\r'))
        r->at++;
}

static bool is(reader *r, char c)
{
    blank(r);
    if (r->at >= r->end || *r->at != c)
        return false;
    r->at++;
    return true;
}

static bool literal(reader *r, const char *text)
{
    const size_t n = strlen(text);
    if ((size_t)(r->end - r->at) < n || memcmp(r->at, text, n))
        return false;
    r->at += n;
    return true;
}

/* What is longer than `out` is cut; letters beyond ASCII become '?'. */
static bool word(reader *r, char out[JSON_TEXT])
{
    size_t n = 0;
    if (!is(r, '"'))
        return false;
    while (r->at < r->end && *r->at != '"') {
        char c = *r->at++;
        if ((unsigned char)c < ' ')
            return false;
        if (c == '\\') {
            if (r->at >= r->end)
                return false;
            c = *r->at++;
            if (c == 'u') {
                for (int i = 0; i < 4; i++, r->at++)
                    if (r->at >= r->end || !strchr("0123456789abcdefABCDEF", *r->at) || !*r->at)
                        return false;
                c = '?';
            } else if (c != '"' && c != '\\' && c != '/') {
                if (!c || !strchr("bfnrt", c))
                    return false;
                c = ' ';
            }
        }
        if (n + 1 < JSON_TEXT)
            out[n++] = (unsigned char)c < 128 ? c : '?';
    }
    out[n] = '\0';
    return is(r, '"');
}

static bool digits(reader *r, int32_t *value)
{
    const char *from = r->at;
    int32_t v = 0;
    for (; r->at < r->end && *r->at >= '0' && *r->at <= '9'; r->at++)
        v = v > 99999999 ? 999999999 : v * 10 + (*r->at - '0');
    if (value)
        *value = v;
    return r->at > from;
}

static bool number(reader *r, int32_t *value)
{
    const bool minus = r->at < r->end && *r->at == '-';
    r->at += minus;
    if (!digits(r, value))
        return false;
    if (minus)
        *value = -*value;
    if (r->at < r->end && *r->at == '.') {
        r->at++;
        if (!digits(r, NULL))
            return false;
    }
    if (r->at < r->end && (*r->at == 'e' || *r->at == 'E')) {
        r->at++;
        r->at += r->at < r->end && (*r->at == '-' || *r->at == '+');
        if (!digits(r, NULL))
            return false;
    }
    return true;
}

static bool any_value(reader *r, int depth);

static bool object(reader *r, int depth)
{
    const size_t before = strlen(r->path);
    if (is(r, '}'))
        return true;
    do {
        char key[JSON_TEXT];
        if (!word(r, key) || !is(r, ':'))
            return false;
        snprintf(r->path + before, sizeof r->path - before, "%s%s", before ? "." : "", key);
        if (!any_value(r, depth + 1))
            return false;
        r->path[before] = '\0';
    } while (is(r, ','));
    return is(r, '}');
}

static bool list(reader *r, int depth)      /* read past: nobody takes what is in it */
{
    const json_take take = r->take;
    bool good = true;
    r->take = NULL;
    if (!is(r, ']')) {
        do
            good = any_value(r, depth + 1);
        while (good && is(r, ','));
        good = good && is(r, ']');
    }
    r->take = take;
    return good;
}

static bool any_value(reader *r, int depth)
{
    char text[JSON_TEXT];
    json_value v = { .path = r->path, .word = "" };
    blank(r);
    if (depth > JSON_DEPTH || r->at >= r->end)
        return false;
    switch (*r->at) {
    case '{': r->at++; return object(r, depth);
    case '[': r->at++; return list(r, depth);
    case '"':
        if (!word(r, text))
            return false;
        v.kind = JSON_WORD;
        v.word = text;
        break;
    case 't': case 'f':
        v.kind = JSON_TRUTH;
        v.number = *r->at == 't';
        if (!literal(r, v.number ? "true" : "false"))
            return false;
        break;
    case 'n': return literal(r, "null");
    default:
        if (!number(r, &v.number))
            return false;
    }
    if (r->take)
        r->take(r->to, &v);
    return true;
}

bool json_read(const char *text, size_t size, json_take take, void *to)
{
    for (int pass = 0; pass < 2; pass++) {  /* first only whether it is whole */
        reader r = { .at = text, .end = text + size, .take = pass ? take : NULL, .to = to };
        blank(&r);
        if (r.at >= r.end || *r.at != '{' || !any_value(&r, 0))
            return false;
        blank(&r);
        if (r.at != r.end)
            return false;
    }
    return true;
}
