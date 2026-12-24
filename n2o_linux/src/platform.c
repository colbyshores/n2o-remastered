/* n2o/platform.h on Linux: log, clock and files. */
#include "platform.h"
#include "n2o/platform.h"

#include <SDL3/SDL.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_PATH 4096

static char data_dir[MAX_PATH] = ".";

void platform_set_data_dir(const char* path) { snprintf(data_dir, sizeof data_dir, "%s", path); }

void plat_log(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
}

uint64_t plat_time_ns(void) { return SDL_GetTicksNS(); }

void* plat_read_file(const char* path, size_t* size)
{
    char full[2 * MAX_PATH];
    *size = 0;
    if (path[0] == '/')                 /* --script names a file outside the data */
        snprintf(full, sizeof full, "%s", path);
    else
        snprintf(full, sizeof full, "%s/%s", data_dir, path);
    FILE* file = fopen(full, "rb");
    if (!file) {
        plat_log("cannot open %s", full);
        return NULL;
    }
    void* data = NULL;
    long length = -1;
    if (fseek(file, 0, SEEK_END) == 0 && (length = ftell(file)) > 0 && fseek(file, 0, SEEK_SET) == 0)
        data = malloc((size_t)length);
    if (data && fread(data, 1, (size_t)length, file) != (size_t)length) {
        free(data);
        data = NULL;
    }
    fclose(file);
    if (data)
        *size = (size_t)length;
    else
        plat_log("cannot read %s", full);
    return data;
}

static FILE* open_data(const char* path)
{
    char full[2 * MAX_PATH];
    snprintf(full, sizeof full, "%s/%s", data_dir, path);
    return fopen(full, "rb");
}

bool plat_read_range(const char* path, uint32_t offset, void* data, uint32_t size)
{
    FILE* file = open_data(path);
    const bool ok = file && fseek(file, (long)offset, SEEK_SET) == 0 && fread(data, 1, size, file) == size;
    if (file)
        fclose(file);
    return ok;
}

uint32_t plat_file_size(const char* path)
{
    FILE* file = open_data(path);
    long length = -1;
    if (file && fseek(file, 0, SEEK_END) == 0)
        length = ftell(file);
    if (file)
        fclose(file);
    return length > 0 && length <= (long)UINT32_MAX ? (uint32_t)length : 0;
}

static bool save_path(char out[MAX_PATH], const char* name, const char* suffix)
{
    static char* folder;                /* SDL makes the folder; kept for the whole run */
    if (!name[0] || name[0] == '.' || strchr(name, '/'))
        return false;
    if (!folder && !(folder = SDL_GetPrefPath("n2o_remix", "n2o"))) {
        plat_log("no folder for saves: %s", SDL_GetError());
        return false;
    }
    return snprintf(out, MAX_PATH, "%s%s%s", folder, name, suffix) < MAX_PATH;
}

/* Through a temporary file, so a crash cannot leave half a save. */
bool plat_save_write(const char* name, const void* data, size_t size)
{
    char path[MAX_PATH], temporary[MAX_PATH];
    if (!save_path(path, name, "") || !save_path(temporary, name, ".new"))
        return false;
    FILE* file = fopen(temporary, "wb");
    if (!file)
        return false;
    bool ok = fwrite(data, 1, size, file) == size;
    ok = fclose(file) == 0 && ok;
    return ok && rename(temporary, path) == 0;
}

bool plat_save_read(const char* name, void* data, size_t size)
{
    char path[MAX_PATH];
    FILE* file = save_path(path, name, "") ? fopen(path, "rb") : NULL;
    if (!file)
        return false;
    const bool ok = fread(data, 1, size, file) == size && fgetc(file) == EOF;
    fclose(file);
    return ok;
}

#define SAVE_MOST 65536L
void* plat_save_load(const char* name, size_t* size)
{
    char path[MAX_PATH];
    FILE* file = save_path(path, name, "") ? fopen(path, "rb") : NULL;
    void* data = NULL;
    long length = -1;
    *size = 0;
    if (file && fseek(file, 0, SEEK_END) == 0 && (length = ftell(file)) > 0 && length <= SAVE_MOST && fseek(file, 0, SEEK_SET) == 0)
        data = malloc((size_t)length);
    if (data && fread(data, 1, (size_t)length, file) != (size_t)length) {
        free(data);
        data = NULL;
    }
    if (file)
        fclose(file);
    if (data)
        *size = (size_t)length;
    return data;
}
