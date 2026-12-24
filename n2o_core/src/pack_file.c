/* Loads the resident part of a pack from disk; textures are read when a level needs them. */
#include "n2o/pack.h"
#include "n2o/platform.h"

#include <stdlib.h>

#define MAX_ENTRIES 4096u

void* n2o_pack_load(n2o_pack* pack, const char* path)
{
    const uint32_t file_size = plat_file_size(path);
    n2o_pack_header header;
    *pack = (n2o_pack){ 0 };
    if (file_size < sizeof header || !plat_read_range(path, 0, &header, sizeof header) ||
        header.magic != N2O_PACK_MAGIC || header.data_size != file_size || header.count > MAX_ENTRIES)
        return NULL;
    const uint32_t table_size = header.count * (uint32_t)sizeof(n2o_pack_entry);
    n2o_pack_entry* entries = malloc(table_size + 1u);
    uint32_t resident = 0;
    if (entries && plat_read_range(path, sizeof header, entries, table_size))
        resident = n2o_pack_resident_size(&header, entries);
    free(entries);
    void* data = resident && resident <= file_size ? malloc(resident) : NULL;
    if (data && plat_read_range(path, 0, data, resident) && n2o_pack_open_partial(pack, data, resident, file_size))
        return data;
    free(data);
    return NULL;
}
