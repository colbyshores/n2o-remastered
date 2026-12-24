/* Host tool: synthetic music and effects for the probe.  make_assets ROMFS_DIR */
#include "test_pack.h"

static int save(const char* folder, const char* name, uint8_t* data, size_t size)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", folder, name);
    FILE* f = fopen(path, "wb");
    const int bad = !f || fwrite(data, 1, size, f) != size || fclose(f) != 0;
    free(data);
    if (bad)
        fprintf(stderr, "cannot write %s\n", path);
    return bad;
}

int main(int argc, char** argv)
{
    size_t size;
    if (argc != 2)
        return 2;
    uint8_t* data = test_pack_make(&size);
    int bad = save(argv[1], "n2o.pak", data, size);
    /* 320 Hz, 5.3 s, whole periods and whole ADPCM frames: a seamless loop */
    data = test_track_make(170100, 100.0f, &size);
    bad |= save(argv[1], "music/track02.dsp", data, size);
    data = test_track_make(60003, 64.0f, &size);        /* 500 Hz, 1.9 s, short last frame */
    bad |= save(argv[1], "music/track03.dsp", data, size - 5);
    return bad;
}
