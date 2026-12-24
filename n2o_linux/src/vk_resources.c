/* Buffers, images, uploads, and the mesh and texture tables. */
#include "render_vk.h"
#include "n2o/platform.h"

#include <stdlib.h>
#include <string.h>

static bool allocate(VkMemoryRequirements need, VkMemoryPropertyFlags wanted, VkDeviceMemory* out)
{
    for (uint32_t i = 0; i < vk.memory.memoryTypeCount; i++) {
        if (!(need.memoryTypeBits & 1u << i) || (vk.memory.memoryTypes[i].propertyFlags & wanted) != wanted)
            continue;
        const VkMemoryAllocateInfo info = { .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
            .allocationSize = need.size, .memoryTypeIndex = i };
        if (vkAllocateMemory(vk.device, &info, NULL, out) == VK_SUCCESS)
            return true;                /* else another type may have room */
    }
    plat_log("vulkan: out of memory (%u KB)", (unsigned)(need.size / 1024u));
    return false;
}

bool vk_buffer_create(vk_buffer* out, VkDeviceSize size, VkBufferUsageFlags usage, bool host_visible)
{
    *out = (vk_buffer){ .size = size };
    const VkBufferCreateInfo info = { .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size, .usage = usage };
    if (!vk_ok(vkCreateBuffer(vk.device, &info, NULL, &out->buffer), "vkCreateBuffer"))
        return false;
    VkMemoryRequirements need;
    vkGetBufferMemoryRequirements(vk.device, out->buffer, &need);
    if (!allocate(need, host_visible ? VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
                                     : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &out->memory) ||
        !vk_ok(vkBindBufferMemory(vk.device, out->buffer, out->memory, 0), "vkBindBufferMemory") ||
        (host_visible && !vk_ok(vkMapMemory(vk.device, out->memory, 0, VK_WHOLE_SIZE, 0, &out->map), "vkMapMemory"))) {
        vk_buffer_destroy(out);
        return false;
    }
    return true;
}

void vk_buffer_destroy(vk_buffer* buffer)
{
    vkDestroyBuffer(vk.device, buffer->buffer, NULL);
    vkFreeMemory(vk.device, buffer->memory, NULL);
    *buffer = (vk_buffer){ 0 };
}

bool vk_image_create(vk_image* out, VkFormat format, uint32_t width, uint32_t height, uint32_t mips,
                     VkSampleCountFlagBits samples, VkImageUsageFlags usage)
{
    *out = (vk_image){ 0 };
    const VkImageCreateInfo info = { .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D,
        .format = format, .extent = { width, height, 1 }, .mipLevels = mips, .arrayLayers = 1, .samples = samples,
        .tiling = VK_IMAGE_TILING_OPTIMAL, .usage = usage };
    if (!vk_ok(vkCreateImage(vk.device, &info, NULL, &out->image), "vkCreateImage"))
        return false;
    VkMemoryRequirements need;
    vkGetImageMemoryRequirements(vk.device, out->image, &need);
    const VkImageAspectFlags aspect = format == DEPTH_FORMAT ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
    VkImageViewCreateInfo view = { .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = out->image,
        .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = format, .subresourceRange = { aspect, 0, mips, 0, 1 } };
    if (!allocate(need, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &out->memory) ||
        !vk_ok(vkBindImageMemory(vk.device, out->image, out->memory, 0), "vkBindImageMemory") ||
        !vk_ok(vkCreateImageView(vk.device, &view, NULL, &out->view), "vkCreateImageView")) {
        vk_image_destroy(out);
        return false;
    }
    return true;
}

void vk_image_destroy(vk_image* image)
{
    vkDestroyImageView(vk.device, image->view, NULL);
    vkDestroyImage(vk.device, image->image, NULL);
    vkFreeMemory(vk.device, image->memory, NULL);
    *image = (vk_image){ 0 };
}

void vk_image_barrier(VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect,
                      VkPipelineStageFlags2 src_stage, VkAccessFlags2 src_access, VkImageLayout from,
                      VkPipelineStageFlags2 dst_stage, VkAccessFlags2 dst_access, VkImageLayout to)
{
    const VkImageMemoryBarrier2 barrier = { .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
        .srcStageMask = src_stage, .srcAccessMask = src_access, .dstStageMask = dst_stage, .dstAccessMask = dst_access,
        .oldLayout = from, .newLayout = to,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = image, .subresourceRange = { aspect, 0, VK_REMAINING_MIP_LEVELS, 0, 1 } };
    const VkDependencyInfo info = { .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &barrier };
    vkCmdPipelineBarrier2(cmd, &info);
}

VkCommandBuffer vk_transfer_begin(void)
{
    const VkCommandBufferBeginInfo begin = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT };
    if (!vk_ok(vkResetCommandPool(vk.device, vk.transfer_pool, 0), "vkResetCommandPool") ||
        !vk_ok(vkBeginCommandBuffer(vk.transfer_cmd, &begin), "vkBeginCommandBuffer"))
        return VK_NULL_HANDLE;
    return vk.transfer_cmd;
}

bool vk_transfer_end(void)
{
    const VkCommandBufferSubmitInfo cmd = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
        .commandBuffer = vk.transfer_cmd };
    const VkSubmitInfo2 submit = { .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
        .commandBufferInfoCount = 1, .pCommandBufferInfos = &cmd };
    return vk_ok(vkEndCommandBuffer(vk.transfer_cmd), "vkEndCommandBuffer") &&
           vk_ok(vkResetFences(vk.device, 1, &vk.transfer_done), "vkResetFences") &&
           vk_ok(vkQueueSubmit2(vk.queue, 1, &submit, vk.transfer_done), "vkQueueSubmit2") &&
           vk_ok(vkWaitForFences(vk.device, 1, &vk.transfer_done, VK_TRUE, UINT64_MAX), "vkWaitForFences");
}

void* vk_staging(VkDeviceSize size)
{
    if (vk.staging.size < size) {
        vk_buffer_destroy(&vk.staging);         /* every transfer has been waited for */
        const VkDeviceSize least = 4u << 20;
        if (!vk_buffer_create(&vk.staging, size > least ? size : least,
                              VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, true))
            return NULL;
    }
    return vk.staging.map;
}

/* ---- meshes ---- */

static bool make_light(vk_mesh* mesh)
{
    const VkDeviceSize bytes = (VkDeviceSize)mesh->vertex_count * 4 * sizeof(int16_t);
    mesh->light = calloc(1, sizeof *mesh->light);
    for (int f = 0; mesh->light && f < FRAMES_IN_FLIGHT; f++)
        for (int set = 0; set < N2O_LIGHT_SETS; set++) {
            vk_light* l = &mesh->light->set[f][set];
            if (!vk_buffer_create(&l->buffer, bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true))
                return false;
            memset(l->buffer.map, 0, (size_t)bytes);
        }
    return mesh->light != NULL;
}

void vk_mesh_destroy(vk_mesh* mesh)
{
    for (int f = 0; mesh->light && f < FRAMES_IN_FLIGHT; f++)
        for (int set = 0; set < N2O_LIGHT_SETS; set++)
            vk_buffer_destroy(&mesh->light->set[f][set].buffer);
    free(mesh->light);
    mesh->light = NULL;
    vk_buffer_destroy(&mesh->buffer);
}

int16_t (*rd_mesh_light(n2o_mesh handle, int set, uint32_t first, uint32_t count))[4]
{
    const vk_mesh* mesh = handle < MAX_MESHES ? &vk.meshes[handle] : NULL;
    if (!vk.recording || !mesh || !mesh->light || set < 0 || set >= N2O_LIGHT_SETS || first > mesh->vertex_count ||
        count > mesh->vertex_count - first)
        return NULL;
    vk_light* l = &mesh->light->set[vk.frame][set];
    int16_t (*at)[4] = l->buffer.map;
    if (l->frame != vk.frame_number) {          /* put out what was lit when this one was last used */
        l->frame = vk.frame_number;
        for (uint32_t i = 0; i < l->lit_count; i++)
            memset(at[l->lit[i].first], 0, l->lit[i].count * sizeof *at);
        l->lit_count = 0;
    }
    if (l->lit_count == MAX_LIT)
        return NULL;
    l->lit[l->lit_count].first = first;
    l->lit[l->lit_count++].count = count;
    return at + first;
}

static n2o_mesh create_mesh(const void* vertices, uint32_t vertex_count, size_t vertex_size, int kind,
                            const uint16_t* indices, uint32_t index_count)
{
    if (!vk.ready || !vertices || !indices || !vertex_count || !index_count)
        return 0;
    uint32_t slot = 1;
    while (slot < MAX_MESHES && vk.meshes[slot].buffer.buffer)
        slot++;
    if (slot == MAX_MESHES) {
        plat_log("rd_mesh_create: all %u slots are used", MAX_MESHES);
        return 0;
    }
    vk_mesh* mesh = &vk.meshes[slot];
    const VkDeviceSize vertex_bytes = (VkDeviceSize)vertex_count * vertex_size;
    const VkDeviceSize index_bytes = (VkDeviceSize)index_count * sizeof *indices;
    uint8_t* staging = vk_staging(vertex_bytes + index_bytes);
    if (!staging || !vk_buffer_create(&mesh->buffer, vertex_bytes + index_bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
                                      VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false))
        return 0;
    memcpy(staging, vertices, vertex_bytes);
    memcpy(staging + vertex_bytes, indices, index_bytes);
    mesh->index_offset = vertex_bytes;
    mesh->index_count = index_count;
    mesh->kind = kind;
    mesh->vertex_count = vertex_count;
    if (kind == MESH_WALLS && !make_light(mesh)) {
        vk_mesh_destroy(mesh);
        return 0;
    }

    const VkCommandBuffer cmd = vk_transfer_begin();
    if (cmd) {
        const VkBufferCopy copy = { 0, 0, vertex_bytes + index_bytes };
        vkCmdCopyBuffer(cmd, vk.staging.buffer, mesh->buffer.buffer, 1, &copy);
        const VkMemoryBarrier2 barrier = { .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
            .srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT, .srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT,
            .dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT,
            .dstAccessMask = VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_2_INDEX_READ_BIT };
        const VkDependencyInfo info = { .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
            .memoryBarrierCount = 1, .pMemoryBarriers = &barrier };
        vkCmdPipelineBarrier2(cmd, &info);
        if (vk_transfer_end())
            return (n2o_mesh)slot;
    }
    vk_mesh_destroy(mesh);
    return 0;
}

n2o_mesh rd_mesh_create(const n2o_vertex* vertices, uint32_t vertex_count,
                        const uint16_t* indices, uint32_t index_count)
{
    return create_mesh(vertices, vertex_count, sizeof *vertices, MESH_PLAIN, indices, index_count);
}

n2o_mesh rd_mesh_create_moving(const n2o_hd_vertex* vertices, uint32_t vertex_count,
                               const uint16_t* indices, uint32_t index_count)
{
    return create_mesh(vertices, vertex_count, sizeof *vertices, MESH_HANDLES, indices, index_count);
}

n2o_mesh rd_mesh_create_walls(const n2o_wall_vertex* vertices, uint32_t vertex_count,
                              const uint16_t* indices, uint32_t index_count)
{
    return create_mesh(vertices, vertex_count, sizeof *vertices, MESH_WALLS, indices, index_count);
}

void rd_mesh_destroy(n2o_mesh mesh)
{
    if (!vk.ready || !mesh || mesh >= MAX_MESHES)
        return;
    vk_wait_idle();
    vk_mesh_destroy(&vk.meshes[mesh]);
}

/* ---- textures ---- */

static bool create_texture(uint32_t slot, uint32_t width, uint32_t height, uint32_t mips,
                           const void* pixels, VkDeviceSize bytes, int sampler)
{
    void* staging = vk_staging(bytes);
    vk_image* image = &vk.textures[slot];
    if (!staging || !vk_image_create(image, VK_FORMAT_R8G8B8A8_UNORM, width, height, mips, VK_SAMPLE_COUNT_1_BIT,
                                     VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT))
        return false;
    memcpy(staging, pixels, bytes);
    const VkCommandBuffer cmd = vk_transfer_begin();
    if (cmd) {
        vk_image_barrier(cmd, image->image, VK_IMAGE_ASPECT_COLOR_BIT, VK_PIPELINE_STAGE_2_NONE, 0,
                         VK_IMAGE_LAYOUT_UNDEFINED, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy copies[16];
        VkDeviceSize offset = 0;
        for (uint32_t m = 0; m < mips; m++) {
            const uint32_t w = width >> m ? width >> m : 1, h = height >> m ? height >> m : 1;
            copies[m] = (VkBufferImageCopy){ .bufferOffset = offset,
                .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, m, 0, 1 }, .imageExtent = { w, h, 1 } };
            offset += (VkDeviceSize)w * h * 4u;
        }
        vkCmdCopyBufferToImage(cmd, vk.staging.buffer, image->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, mips, copies);
        vk_image_barrier(cmd, image->image, VK_IMAGE_ASPECT_COLOR_BIT, VK_PIPELINE_STAGE_2_COPY_BIT,
                         VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                         VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                         VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        if (vk_transfer_end()) {
            const VkDescriptorImageInfo info = { vk.samplers[sampler], image->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
            const VkWriteDescriptorSet write = { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstSet = vk.texture_sets[slot], .descriptorCount = 1,
                .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &info };
            vkUpdateDescriptorSets(vk.device, 1, &write, 0, NULL);
            return true;
        }
    }
    vk_image_destroy(image);
    return false;
}

bool vk_white_texture_create(void)
{
    static const uint8_t white[4] = { 255, 255, 255, 255 };
    return create_texture(0, 1, 1, 1, white, sizeof white, 0);
}

static n2o_texture load_texture(const void* blob, uint32_t size, int sampler)
{
    n2o_image image;
    if (!vk.ready || !blob || size < sizeof image)
        return 0;
    memcpy(&image, blob, sizeof image);
    const uint32_t limit = vk.properties.limits.maxImageDimension2D;
    uint32_t largest = image.width > image.height ? image.width : image.height, levels = 0;
    for (; largest; largest >>= 1)
        levels++;
    VkDeviceSize bytes = 0;
    for (uint32_t m = 0; m < image.mips && m < levels; m++)
        bytes += (VkDeviceSize)(image.width >> m ? image.width >> m : 1) * (image.height >> m ? image.height >> m : 1) * 4u;
    if (!image.width || !image.height || image.width > limit || image.height > limit ||
        !image.mips || image.mips > levels || bytes > size - sizeof image) {
        plat_log("rd_texture_create: bad image %ux%u, %u mips, %u bytes", image.width, image.height, image.mips, size);
        return 0;
    }
    uint32_t slot = 1;
    while (slot < MAX_TEXTURES && vk.textures[slot].image)
        slot++;
    if (slot == MAX_TEXTURES) {
        plat_log("rd_texture_create: all %u slots are used", MAX_TEXTURES);
        return 0;
    }
    return create_texture(slot, image.width, image.height, image.mips, (const uint8_t*)blob + sizeof image, bytes, sampler)
         ? (n2o_texture)slot : 0;
}

n2o_texture rd_texture_create(const void* blob, uint32_t size, bool repeat) { return load_texture(blob, size, repeat); }
n2o_texture rd_texture_create_plain(const void* blob, uint32_t size, bool repeat) { return load_texture(blob, size, 2 + repeat); }

void rd_texture_destroy(n2o_texture texture)
{
    if (!vk.ready || !texture || texture >= MAX_TEXTURES)
        return;
    vk_wait_idle();
    vk_image_destroy(&vk.textures[texture]);
}
