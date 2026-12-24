#include "n2o/pack.h"

#include <string.h>

uint32_t n2o_pack_resident_size(const n2o_pack_header* header, const n2o_pack_entry* entries)
{
    uint32_t end = (uint32_t)sizeof *header, streamed = header->data_size;
    for (uint32_t i = 0; i < header->count; i++) {
        const n2o_pack_entry* e = &entries[i];
        if (strncmp(e->name, "tex/", 4) == 0 || strncmp(e->name, "old/", 4) == 0)
            streamed = e->offset < streamed ? e->offset : streamed;
        else if (e->offset + e->size > end)
            end = e->offset + e->size;
    }
    return end <= streamed ? streamed : header->data_size;      /* textures not last: keep it all */
}

bool n2o_pack_open_partial(n2o_pack* pack, const void* data, size_t resident, size_t file_size)
{
    const n2o_pack_header* header = data;
    memset(pack, 0, sizeof *pack);
    if (!data || resident < sizeof *header || resident > file_size || file_size > UINT32_MAX ||
        header->magic != N2O_PACK_MAGIC || header->version != N2O_PACK_VERSION || header->data_size != file_size ||
        header->count > (resident - sizeof *header) / sizeof(n2o_pack_entry))
        return false;
    const n2o_pack_entry* entries = (const n2o_pack_entry*)(header + 1);
    for (uint32_t i = 0; i < header->count; i++) {
        const n2o_pack_entry* e = &entries[i];
        if (!memchr(e->name, 0, sizeof e->name) || e->offset % 128u != 0 ||
            e->offset > file_size || e->size > file_size - e->offset ||
            (i > 0 && strcmp(entries[i - 1].name, e->name) >= 0))
            return false;
    }
    *pack = (n2o_pack){ data, entries, header->count, (uint32_t)resident };
    return true;
}

bool n2o_pack_open(n2o_pack* pack, const void* data, size_t size)
{
    return n2o_pack_open_partial(pack, data, size, size);
}

const n2o_pack_entry* n2o_pack_entry_of(const n2o_pack* pack, const char* name)
{
    uint32_t lo = 0, hi = pack->count;
    while (lo < hi) {
        const uint32_t mid = lo + (hi - lo) / 2u;
        const int order = strcmp(name, pack->entries[mid].name);
        if (order == 0)
            return &pack->entries[mid];
        if (order < 0)
            hi = mid;
        else
            lo = mid + 1;
    }
    return NULL;
}

const void* n2o_pack_find(const n2o_pack* pack, const char* name, uint32_t* size)
{
    const n2o_pack_entry* e = n2o_pack_entry_of(pack, name);
    const bool here = e && e->offset <= pack->resident && e->size <= pack->resident - e->offset;
    if (size)
        *size = here ? e->size : 0;
    return here ? pack->base + e->offset : NULL;
}
