/* The renderer seam (n2o/render.h) on Vulkan 1.3: pipelines, frames, draws, capture.
 *
 * Every frame is drawn to an offscreen picture of rd_size() pixels and then copied to the window,
 * so headless runs, captures and what the player sees all take the same path. */
#include "render_vk.h"
#include "n2o/platform.h"

#include "mesh_frag.h"
#include "mesh_vert.h"
#include "moving_vert.h"
#include "walls_vert.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

vk_state vk;

/* std140 mirror of mesh.vert's View. */
typedef struct {
    float view[3][4], proj[4], light_dir[3][4], light_color[3][4], ambient[4], far_color[4], fade[4], tube_fade[4], wave[4];
} view_uniforms;
_Static_assert(sizeof(view_uniforms) == 15 * 16, "view uniform layout");

/* Push constants, shared by both stages. */
typedef struct { n2o_mat34 model; float color[4]; uint32_t flags; float path; uint32_t first_handle, handle_count, first_row; } draw_constants;
_Static_assert(sizeof(draw_constants) == 84, "push constant layout");
enum { SHADER_FLAT_2D = 256, SHADER_TEXTURED = 512, SHADER_BENT = 1024, SHADER_GLOWING = 2048 };   /* beside n2o_draw_flags */

#define PUSH_STAGES (VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT)

/* ---- set-up ---- */

static bool create_descriptors(void)
{
    const VkDescriptorSetLayoutBinding view = { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_VERTEX_BIT, NULL };
    const VkDescriptorSetLayoutBinding image = { 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, NULL };
    VkDescriptorSetLayoutCreateInfo layout = { .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = 1, .pBindings = &view };
    if (!vk_ok(vkCreateDescriptorSetLayout(vk.device, &layout, NULL, &vk.view_layout), "view set layout"))
        return false;
    layout.pBindings = &image;
    if (!vk_ok(vkCreateDescriptorSetLayout(vk.device, &layout, NULL, &vk.texture_layout), "texture set layout"))
        return false;

    const VkDescriptorSetLayoutBinding handles = { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, NULL };
    layout.pBindings = &handles;
    if (!vk_ok(vkCreateDescriptorSetLayout(vk.device, &layout, NULL, &vk.handle_layout), "handle set layout"))
        return false;

    const VkDescriptorPoolSize sizes[3] = { { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, FRAMES_IN_FLIGHT },
                                            { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, MAX_TEXTURES },
                                            { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, FRAMES_IN_FLIGHT } };
    const VkDescriptorPoolCreateInfo pool = { .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .maxSets = 2 * FRAMES_IN_FLIGHT + MAX_TEXTURES, .poolSizeCount = 3, .pPoolSizes = sizes };
    if (!vk_ok(vkCreateDescriptorPool(vk.device, &pool, NULL, &vk.descriptors), "vkCreateDescriptorPool"))
        return false;
    VkDescriptorSetAllocateInfo allocate = { .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .descriptorPool = vk.descriptors, .descriptorSetCount = 1, .pSetLayouts = &vk.texture_layout };
    for (uint32_t i = 0; i < MAX_TEXTURES; i++)
        if (!vk_ok(vkAllocateDescriptorSets(vk.device, &allocate, &vk.texture_sets[i]), "texture set"))
            return false;
    allocate.pSetLayouts = &vk.view_layout;
    for (int i = 0; i < FRAMES_IN_FLIGHT; i++)
        if (!vk_ok(vkAllocateDescriptorSets(vk.device, &allocate, &vk.frames[i].view_set), "view set"))
            return false;
    allocate.pSetLayouts = &vk.handle_layout;
    for (int i = 0; i < FRAMES_IN_FLIGHT; i++)
        if (!vk_ok(vkAllocateDescriptorSets(vk.device, &allocate, &vk.frames[i].handle_set), "handle set"))
            return false;

    const VkDescriptorSetLayout sets[3] = { vk.view_layout, vk.texture_layout, vk.handle_layout };
    const VkPushConstantRange push = { PUSH_STAGES, 0, sizeof(draw_constants) };
    const VkPipelineLayoutCreateInfo info = { .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 3, .pSetLayouts = sets, .pushConstantRangeCount = 1, .pPushConstantRanges = &push };
    return vk_ok(vkCreatePipelineLayout(vk.device, &info, NULL, &vk.layout), "vkCreatePipelineLayout");
}

/* The fragment's alpha weighs F in every blended mode, so clear texels add nothing and a draw can
 * be faded by its colour's alpha. At alpha 1 these are exactly the PS1's four modes. */
static const struct { bool blend; VkBlendFactor dst; VkBlendOp op; float alpha_scale; } k_blend[N2O_BLEND_COUNT] = {
    [N2O_BLEND_OPAQUE] = { false, VK_BLEND_FACTOR_ZERO, VK_BLEND_OP_ADD, 1.0f },
    [N2O_BLEND_CUTOUT] = { false, VK_BLEND_FACTOR_ZERO, VK_BLEND_OP_ADD, 1.0f },
    [N2O_BLEND_MIX] = { true, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_OP_ADD, 0.5f },
    [N2O_BLEND_ADD] = { true, VK_BLEND_FACTOR_ONE, VK_BLEND_OP_ADD, 1.0f },
    [N2O_BLEND_SUB] = { true, VK_BLEND_FACTOR_ONE, VK_BLEND_OP_REVERSE_SUBTRACT, 1.0f },
    [N2O_BLEND_ADD_QUARTER] = { true, VK_BLEND_FACTOR_ONE, VK_BLEND_OP_ADD, 0.25f },
    [N2O_BLEND_ALPHA] = { true, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_OP_ADD, 1.0f },
};

static bool create_pipeline(int kind, n2o_blend blend, VkShaderModule vertex, VkShaderModule fragment)
{
    const struct { VkBool32 cutout; float alpha_scale; } constants = { blend == N2O_BLEND_CUTOUT, k_blend[blend].alpha_scale };
    static const VkSpecializationMapEntry entries[2] = { { 0, 0, 4 }, { 1, 4, 4 } };
    const VkSpecializationInfo special = { 2, entries, sizeof constants, &constants };
    const VkPipelineShaderStageCreateInfo stages[2] = {
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT,
          .module = vertex, .pName = "main" },
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
          .module = fragment, .pName = "main", .pSpecializationInfo = &special },
    };
    static const uint32_t k_size[MESH_KINDS] = { sizeof(n2o_vertex), sizeof(n2o_hd_vertex), sizeof(n2o_wall_vertex) };
    const VkVertexInputBindingDescription bindings[2] = { { 0, k_size[kind], VK_VERTEX_INPUT_RATE_VERTEX },
                                                          { 1, 4 * sizeof(int16_t), VK_VERTEX_INPUT_RATE_VERTEX } };
    VkVertexInputAttributeDescription attributes[7] = {                       /* the others start with a n2o_vertex */
        { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(n2o_vertex, pos) },
        { 1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(n2o_vertex, uv) },
        { 2, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(n2o_vertex, color) },
        { 3, 0, VK_FORMAT_R8G8B8A8_SNORM, offsetof(n2o_vertex, normal) },
        { 4, 0, VK_FORMAT_R8G8_UINT, offsetof(n2o_hd_vertex, handle) },
        { 5, 0, VK_FORMAT_R8G8_UNORM, offsetof(n2o_hd_vertex, weight) },
    };
    if (kind == MESH_WALLS) {
        attributes[4] = (VkVertexInputAttributeDescription){ 4, 0, VK_FORMAT_R16G16B16A16_SINT, offsetof(n2o_wall_vertex, right) };
        attributes[5] = (VkVertexInputAttributeDescription){ 5, 0, VK_FORMAT_R16G16B16A16_SINT, offsetof(n2o_wall_vertex, down) };
        attributes[6] = (VkVertexInputAttributeDescription){ 6, 1, VK_FORMAT_R16G16B16A16_SINT, 0 };      /* light */
    }
    const VkPipelineVertexInputStateCreateInfo input = { .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
        .vertexBindingDescriptionCount = kind == MESH_WALLS ? 2 : 1, .pVertexBindingDescriptions = bindings,
        .vertexAttributeDescriptionCount = kind == MESH_WALLS ? 7 : kind == MESH_HANDLES ? 6 : 4, .pVertexAttributeDescriptions = attributes };
    const VkPipelineInputAssemblyStateCreateInfo assembly = { .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST };
    const VkPipelineViewportStateCreateInfo viewport = { .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .viewportCount = 1, .scissorCount = 1 };
    const VkPipelineRasterizationStateCreateInfo raster = { .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .polygonMode = VK_POLYGON_MODE_FILL, .frontFace = VK_FRONT_FACE_CLOCKWISE, .lineWidth = 1.0f };
    const VkPipelineMultisampleStateCreateInfo multisample = { .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = vk.samples };
    const VkPipelineDepthStencilStateCreateInfo depth = { .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
        .depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL };
    const VkPipelineColorBlendAttachmentState attachment = {
        .blendEnable = k_blend[blend].blend,
        .srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA, .dstColorBlendFactor = k_blend[blend].dst, .colorBlendOp = k_blend[blend].op,
        .srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO, .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE, .alphaBlendOp = VK_BLEND_OP_ADD,
        .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT };
    const VkPipelineColorBlendStateCreateInfo blending = { .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = 1, .pAttachments = &attachment };
    static const VkDynamicState dynamic[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR,
        VK_DYNAMIC_STATE_CULL_MODE, VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE, VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE };
    const VkPipelineDynamicStateCreateInfo dynamics = { .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
        .dynamicStateCount = sizeof dynamic / sizeof *dynamic, .pDynamicStates = dynamic };
    static const VkFormat format = TARGET_FORMAT;
    const VkPipelineRenderingCreateInfo rendering = { .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
        .colorAttachmentCount = 1, .pColorAttachmentFormats = &format, .depthAttachmentFormat = DEPTH_FORMAT };
    const VkGraphicsPipelineCreateInfo info = { .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .pNext = &rendering,
        .stageCount = 2, .pStages = stages, .pVertexInputState = &input, .pInputAssemblyState = &assembly,
        .pViewportState = &viewport, .pRasterizationState = &raster, .pMultisampleState = &multisample,
        .pDepthStencilState = &depth, .pColorBlendState = &blending, .pDynamicState = &dynamics, .layout = vk.layout };
    return vk_ok(vkCreateGraphicsPipelines(vk.device, VK_NULL_HANDLE, 1, &info, NULL, &vk.pipelines[kind][blend]), "pipeline");
}

static bool create_pipelines(void)
{
    VkShaderModule vertex[MESH_KINDS] = { VK_NULL_HANDLE }, fragment = VK_NULL_HANDLE;
    static const struct { const uint32_t* code; size_t size; } k_vertex[MESH_KINDS] = {
        { mesh_vert, sizeof mesh_vert }, { moving_vert, sizeof moving_vert }, { walls_vert, sizeof walls_vert } };
    const VkShaderModuleCreateInfo fragment_info = { .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = sizeof mesh_frag, .pCode = mesh_frag };
    bool ok = vk_ok(vkCreateShaderModule(vk.device, &fragment_info, NULL, &fragment), "fragment shader");
    for (int kind = 0; ok && kind < MESH_KINDS; kind++) {
        const VkShaderModuleCreateInfo info = { .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
            .codeSize = k_vertex[kind].size, .pCode = k_vertex[kind].code };
        ok = vk_ok(vkCreateShaderModule(vk.device, &info, NULL, &vertex[kind]), "vertex shader");
        for (int b = 0; ok && b < N2O_BLEND_COUNT; b++)
            ok = create_pipeline(kind, (n2o_blend)b, vertex[kind], fragment);
        vkDestroyShaderModule(vk.device, vertex[kind], NULL);
    }
    vkDestroyShaderModule(vk.device, fragment, NULL);
    return ok;
}

static bool create_commands(VkCommandPool* pool, VkCommandBuffer* cmd, VkFence* fence, VkFenceCreateFlags flags)
{
    const VkCommandPoolCreateInfo pool_info = { .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT, .queueFamilyIndex = vk.family };
    if (!vk_ok(vkCreateCommandPool(vk.device, &pool_info, NULL, pool), "vkCreateCommandPool"))
        return false;
    const VkCommandBufferAllocateInfo cmd_info = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = *pool, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1 };
    const VkFenceCreateInfo fence_info = { .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = flags };
    return vk_ok(vkAllocateCommandBuffers(vk.device, &cmd_info, cmd), "vkAllocateCommandBuffers") &&
           vk_ok(vkCreateFence(vk.device, &fence_info, NULL, fence), "vkCreateFence");
}

static bool create_frames(void)
{
    const uint32_t align = (uint32_t)vk.properties.limits.minUniformBufferOffsetAlignment;
    vk.view_stride = ((uint32_t)sizeof(view_uniforms) + align - 1u) & ~(align - 1u);
    for (int i = 0; i < FRAMES_IN_FLIGHT; i++) {
        vk_frame* f = &vk.frames[i];
        const VkSemaphoreCreateInfo semaphore = { .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
        if (!create_commands(&f->pool, &f->cmd, &f->done, VK_FENCE_CREATE_SIGNALED_BIT) ||
            !vk_ok(vkCreateSemaphore(vk.device, &semaphore, NULL, &f->acquired), "vkCreateSemaphore") ||
            !vk_buffer_create(&f->vertices, N2O_MAX_DYNAMIC_VERTICES * sizeof(n2o_vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true) ||
            !vk_buffer_create(&f->indices, N2O_MAX_DYNAMIC_INDICES * sizeof(uint16_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT, true) ||
            !vk_buffer_create(&f->handles, MAX_HANDLES * 4 * sizeof(float), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true) ||
            !vk_buffer_create(&f->views, (VkDeviceSize)MAX_VIEWS * vk.view_stride, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true))
            return false;
        const VkDescriptorBufferInfo info = { f->views.buffer, 0, sizeof(view_uniforms) };
        const VkWriteDescriptorSet write = { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = f->view_set,
            .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, .pBufferInfo = &info };
        vkUpdateDescriptorSets(vk.device, 1, &write, 0, NULL);
        const VkDescriptorBufferInfo handles = { f->handles.buffer, 0, VK_WHOLE_SIZE };
        const VkWriteDescriptorSet more = { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = f->handle_set,
            .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &handles };
        vkUpdateDescriptorSets(vk.device, 1, &more, 0, NULL);
    }
    return true;
}

static void destroy_targets(void)
{
    vk_image_destroy(&vk.color);
    vk_image_destroy(&vk.multisampled);
    vk_image_destroy(&vk.depth);
    vk.has_picture = false;
}

static bool create_targets(void)
{
    const uint32_t w = (uint32_t)vk.width, h = (uint32_t)vk.height;
    return vk_image_create(&vk.color, TARGET_FORMAT, w, h, 1, VK_SAMPLE_COUNT_1_BIT,
                           VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT) &&
           (vk.samples == VK_SAMPLE_COUNT_1_BIT ||
            vk_image_create(&vk.multisampled, TARGET_FORMAT, w, h, 1, vk.samples,
                            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT)) &&
           vk_image_create(&vk.depth, DEPTH_FORMAT, w, h, 1, vk.samples,
                           VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT);
}

void rdvk_configure(struct SDL_Window* window, int width, int height)
{
    vk.window = window;
    vk.width = width;
    vk.height = height;
}

bool rd_init(void)
{
    if (vk.width <= 0 || vk.height <= 0) {
        plat_log("rd_init: rdvk_configure was not called");
        return false;
    }
    vk.ready = vk_device_create() &&
               create_commands(&vk.transfer_pool, &vk.transfer_cmd, &vk.transfer_done, 0) &&
               create_descriptors() && create_pipelines() && create_frames() &&
               vk_white_texture_create() && create_targets();
    return vk.ready;
}

void rd_shutdown(void)
{
    if (vk.device) {
        vk_wait_idle();
        destroy_targets();
        for (uint32_t i = 0; i < MAX_MESHES; i++)
            if (vk.meshes[i].buffer.buffer)
                vk_mesh_destroy(&vk.meshes[i]);
        for (uint32_t i = 0; i < MAX_TEXTURES; i++)
            if (vk.textures[i].image)
                vk_image_destroy(&vk.textures[i]);
        for (int i = 0; i < FRAMES_IN_FLIGHT; i++) {
            vk_frame* f = &vk.frames[i];
            vk_buffer_destroy(&f->vertices);
            vk_buffer_destroy(&f->indices);
            vk_buffer_destroy(&f->views);
            vk_buffer_destroy(&f->handles);
            vkDestroySemaphore(vk.device, f->acquired, NULL);
            vkDestroyFence(vk.device, f->done, NULL);
            vkDestroyCommandPool(vk.device, f->pool, NULL);
        }
        vk_buffer_destroy(&vk.staging);
        vkDestroyFence(vk.device, vk.transfer_done, NULL);
        vkDestroyCommandPool(vk.device, vk.transfer_pool, NULL);
        for (int b = 0; b < N2O_BLEND_COUNT; b++)
            for (int kind = 0; kind < MESH_KINDS; kind++)
                vkDestroyPipeline(vk.device, vk.pipelines[kind][b], NULL);
        vkDestroyPipelineLayout(vk.device, vk.layout, NULL);
        vkDestroyDescriptorPool(vk.device, vk.descriptors, NULL);
        vkDestroyDescriptorSetLayout(vk.device, vk.view_layout, NULL);
        vkDestroyDescriptorSetLayout(vk.device, vk.texture_layout, NULL);
        vkDestroyDescriptorSetLayout(vk.device, vk.handle_layout, NULL);
    }
    vk_device_destroy();
    vk = (vk_state){ .lost = vk.lost };
}

bool rdvk_failed(void) { return vk.lost; }

void rd_stereo_depth(float factor) { (void)factor; }
void rd_wide_mode(bool enable) { (void)enable; }        /* the window is whatever size it is */
void rd_aa_2x(bool enable) { (void)enable; }            /* the window is whatever size it is */

void rd_size(int* width, int* height)
{
    *width = vk.width;
    *height = vk.height;
}

void rdvk_resize(int width, int height)
{
    if (!vk.ready || vk.recording || width <= 0 || height <= 0)
        return;
    vk.swap_dirty = true;
    if (width == vk.width && height == vk.height)
        return;
    vk_wait_idle();
    destroy_targets();
    vk.width = width;
    vk.height = height;
    if (!create_targets())
        vk.lost = true;
}

/* ---- one frame ---- */

void rd_frame_begin(const float clear_color[3])
{
    if (!vk.ready || vk.lost || vk.recording)
        return;
    if (vk.surface && vk.swap_dirty)
        vk_swapchain_build();
    vk_frame* f = &vk.frames[vk.frame];
    const VkCommandBufferBeginInfo begin = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT };
    if (!vk_ok(vkWaitForFences(vk.device, 1, &f->done, VK_TRUE, UINT64_MAX), "vkWaitForFences") ||
        !vk_ok(vkResetCommandPool(vk.device, f->pool, 0), "vkResetCommandPool") ||
        !vk_ok(vkBeginCommandBuffer(f->cmd, &begin), "vkBeginCommandBuffer")) {
        vk.lost = true;
        return;
    }
    vk.view_count = vk.dynamic_vertices = vk.dynamic_indices = vk.dynamic_count = vk.handle_count = 0;
    vk.recording = true;
    vk.frame_number++;

    /* The targets are shared by both frames in flight, so each frame first waits for the other. */
    const bool msaa = vk.samples != VK_SAMPLE_COUNT_1_BIT;
    const VkPipelineStageFlags2 color_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    const VkPipelineStageFlags2 depth_stage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
    const VkAccessFlags2 color_access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT;
    const VkAccessFlags2 depth_access = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
    vk_image_barrier(f->cmd, vk.color.image, VK_IMAGE_ASPECT_COLOR_BIT,
                     color_stage | VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                     color_stage, color_access, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    if (msaa)
        vk_image_barrier(f->cmd, vk.multisampled.image, VK_IMAGE_ASPECT_COLOR_BIT,
                         color_stage, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                         color_stage, color_access, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    vk_image_barrier(f->cmd, vk.depth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
                     depth_stage, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                     depth_stage, depth_access, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);

    const VkRenderingAttachmentInfo color = { .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        .imageView = msaa ? vk.multisampled.view : vk.color.view, .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .resolveMode = msaa ? VK_RESOLVE_MODE_AVERAGE_BIT : VK_RESOLVE_MODE_NONE,
        .resolveImageView = msaa ? vk.color.view : VK_NULL_HANDLE,
        .resolveImageLayout = msaa ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
        .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = msaa ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE,
        .clearValue.color.float32 = { clear_color[0], clear_color[1], clear_color[2], 1.0f } };
    const VkRenderingAttachmentInfo depth = { .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        .imageView = vk.depth.view, .imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
        .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
        .clearValue.depthStencil.depth = 0.0f };
    const VkRenderingInfo info = { .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
        .renderArea.extent = { (uint32_t)vk.width, (uint32_t)vk.height }, .layerCount = 1,
        .colorAttachmentCount = 1, .pColorAttachments = &color, .pDepthAttachment = &depth };
    vkCmdBeginRendering(f->cmd, &info);
}

n2o_mesh rd_mesh_dynamic(const n2o_vertex* vertices, uint32_t vertex_count,
                         const uint16_t* indices, uint32_t index_count)
{
    if (!vk.recording || !vertices || !indices || !vertex_count || !index_count ||
        vertex_count > N2O_MAX_DYNAMIC_VERTICES - vk.dynamic_vertices ||
        index_count > N2O_MAX_DYNAMIC_INDICES - vk.dynamic_indices || vk.dynamic_count == MAX_DYNAMIC_MESHES)
        return 0;
    const vk_frame* f = &vk.frames[vk.frame];
    memcpy((n2o_vertex*)f->vertices.map + vk.dynamic_vertices, vertices, vertex_count * sizeof *vertices);
    memcpy((uint16_t*)f->indices.map + vk.dynamic_indices, indices, index_count * sizeof *indices);
    vk.dynamic[vk.dynamic_count] = (vk_dynamic_mesh){ vk.dynamic_vertices, vk.dynamic_indices, index_count };
    vk.dynamic_vertices += vertex_count;
    vk.dynamic_indices += index_count;
    return (n2o_mesh)(DYNAMIC_MESH | vk.dynamic_count++);
}

/* Copies a draw's handles into the frame's buffer; false: it is full, and the model stands still. */
static bool add_handles(const n2o_draw* d, uint32_t most, uint32_t* first)
{
    if (d->handle_count > most || d->handle_count > MAX_HANDLES - vk.handle_count)
        return false;
    float (*out)[4] = (float(*)[4])vk.frames[vk.frame].handles.map + vk.handle_count;
    for (int i = 0; i < d->handle_count; i++)
        memcpy(out[i], (const float[4]){ d->handles[i].x, d->handles[i].y, d->handles[i].z, 0.0f }, sizeof out[i]);
    *first = vk.handle_count;
    vk.handle_count += d->handle_count;
    return true;
}

/* The same for the rows a bent wall stands on, three entries each. */
static bool add_rows(const n2o_mat34* rows, uint32_t* first)
{
    if (3 * N2O_WALL_ROWS > MAX_HANDLES - vk.handle_count)
        return false;
    memcpy((float(*)[4])vk.frames[vk.frame].handles.map + vk.handle_count, rows, N2O_WALL_ROWS * sizeof *rows);
    *first = vk.handle_count;
    vk.handle_count += 3 * N2O_WALL_ROWS;
    return true;
}

static void draw_list(const view_uniforms* view, const n2o_draw* draws, uint32_t count, bool flat)
{
    const vk_frame* f = &vk.frames[vk.frame];
    if (vk.view_count == MAX_VIEWS) {
        plat_log("rd_draw: more than %u lists in one frame", MAX_VIEWS);
        return;
    }
    const uint32_t offset = vk.view_count++ * vk.view_stride;
    memcpy((uint8_t*)f->views.map + offset, view, sizeof *view);
    vkCmdBindDescriptorSets(f->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, vk.layout, 0, 1, &f->view_set, 1, &offset);

    int blend = -1, pipeline = -1;      /* what the command buffer has bound */
    uint32_t mesh = 0, texture = UINT32_MAX, first_handle = 0, first_row = 0;
    const n2o_vec3* handles = NULL;     /* of the last draw that had some: the parts of a model share them */
    const n2o_mat34* rows = NULL;       /* likewise */
    bool handles_bound = false;
    /* 3D lists go round twice: every solid surface, then the blended ones over them in list order.
     * 2D has no depth buffer to sort it out, so its order is the list's alone. */
    const uint32_t steps = flat ? count : 2 * count;
    for (uint32_t i = 0; i < steps; i++) {
        const n2o_draw* d = &draws[i < count ? i : i - count];
        if (!flat && (d->blend >= N2O_BLEND_MIX) != (i >= count))
            continue;
        uint32_t first = d->first_index, available;
        int32_t base = 0;
        VkBuffer vertices, indices;
        VkDeviceSize index_offset = 0;
        int kind = MESH_PLAIN;
        if (d->mesh & DYNAMIC_MESH) {
            const uint32_t slot = d->mesh & ~DYNAMIC_MESH;
            if (slot >= vk.dynamic_count)
                continue;
            available = vk.dynamic[slot].index_count;
            first += vk.dynamic[slot].first_index;
            base = (int32_t)vk.dynamic[slot].first_vertex;
            vertices = f->vertices.buffer;
            indices = f->indices.buffer;
        } else {
            if (!d->mesh || d->mesh >= MAX_MESHES || !vk.meshes[d->mesh].buffer.buffer)
                continue;
            const vk_mesh* m = &vk.meshes[d->mesh];
            available = m->index_count;
            vertices = indices = m->buffer.buffer;
            index_offset = m->index_offset;
            kind = m->kind;
        }
        if (!d->index_count || d->first_index > available || d->index_count > available - d->first_index ||
            d->blend >= N2O_BLEND_COUNT)
            continue;

        if (d->blend + kind * N2O_BLEND_COUNT != pipeline) {
            blend = d->blend;
            pipeline = blend + kind * N2O_BLEND_COUNT;
            vkCmdBindPipeline(f->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, vk.pipelines[kind][blend]);
            vkCmdSetDepthTestEnable(f->cmd, !flat);
            vkCmdSetDepthWriteEnable(f->cmd, !flat && blend < N2O_BLEND_MIX);
        }
        const uint32_t bound = d->mesh & DYNAMIC_MESH ? DYNAMIC_MESH : d->mesh;     /* dynamic meshes share buffers */
        if (bound != mesh) {
            const VkDeviceSize zero = 0;
            mesh = bound;
            vkCmdBindVertexBuffers(f->cmd, 0, 1, &vertices, &zero);
            vkCmdBindIndexBuffer(f->cmd, indices, index_offset, VK_INDEX_TYPE_UINT16);
        }
        const uint32_t image = d->texture < MAX_TEXTURES && vk.textures[d->texture].image ? d->texture : 0;
        if (image != texture) {
            texture = image;
            vkCmdBindDescriptorSets(f->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, vk.layout, 1, 1, &vk.texture_sets[image], 0, NULL);
        }
        vkCmdSetCullMode(f->cmd, d->flags & N2O_DRAW_TWO_SIDED ? VK_CULL_MODE_NONE : VK_CULL_MODE_BACK_BIT);
        draw_constants push = { .model = d->model, .flags = d->flags, .path = d->path };
        memcpy(push.color, d->color, sizeof push.color);
        if (kind != MESH_PLAIN) {
            if (!handles_bound)
                vkCmdBindDescriptorSets(f->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, vk.layout, 2, 1, &f->handle_set, 0, NULL);
            handles_bound = true;
            if (d->handles && d->handles != handles)
                handles = add_handles(d, kind == MESH_WALLS ? N2O_WALL_PLACES : N2O_MAX_HANDLES, &first_handle) ? d->handles : NULL;
            push.first_handle = first_handle;
            push.handle_count = d->handles && d->handles == handles ? d->handle_count : 0;
            if (d->rows && d->rows != rows)
                rows = add_rows(d->rows, &first_row) ? d->rows : NULL;
            if (kind == MESH_WALLS && d->rows && !rows)
                continue;               /* no room: its vertices mean nothing without them */
            if (kind == MESH_WALLS) {
                const vk_light* light = &vk.meshes[d->mesh].light->set[vk.frame][d->light < N2O_LIGHT_SETS ? d->light : 0];
                const VkDeviceSize zero = 0;
                vkCmdBindVertexBuffers(f->cmd, 1, 1, &light->buffer.buffer, &zero);
                push.flags |= light->frame == vk.frame_number ? SHADER_GLOWING : 0u;
            }
            push.first_row = first_row;
            push.flags |= kind == MESH_WALLS && d->rows ? SHADER_BENT : 0u;
        }
        push.flags |= (flat ? SHADER_FLAT_2D : 0u) | (image ? SHADER_TEXTURED : 0u);
        vkCmdPushConstants(f->cmd, vk.layout, PUSH_STAGES, 0, kind != MESH_PLAIN ? sizeof push : offsetof(draw_constants, first_handle), &push);
        vkCmdDrawIndexed(f->cmd, d->index_count, 1, first, base, 0);
    }
}

static void set_viewport(int x, int y, int w, int h)
{
    const VkCommandBuffer cmd = vk.frames[vk.frame].cmd;
    const VkViewport viewport = { (float)x, (float)y, (float)w, (float)h, 0.0f, 1.0f };
    const int left = x > 0 ? x : 0, top = y > 0 ? y : 0;
    const int right = x + w < vk.width ? x + w : vk.width, bottom = y + h < vk.height ? y + h : vk.height;
    const VkRect2D scissor = { { left, top },
        { right > left ? (uint32_t)(right - left) : 0u, bottom > top ? (uint32_t)(bottom - top) : 0u } };
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
}

void rd_draw_3d(const n2o_view* view, const n2o_draw* draws, uint32_t count)
{
    if (!vk.recording || !count)
        return;
    int x = 0, y = 0, w = vk.width, h = vk.height;
    if (view->viewport[2] > 0 && view->viewport[3] > 0) {
        x = view->viewport[0]; y = view->viewport[1];
        w = view->viewport[2]; h = view->viewport[3];
    }
    const float scale = 1.0f / view->tan_half_fov_y, across = scale * (view->squeeze > 0.0f ? view->squeeze : 1.0f), n = view->z_near, range = view->z_far - view->z_near;
    view_uniforms u = {
        .proj = { across * (float)h / (float)w, -scale, -n / range, n * view->z_far / range },
        .fade = { view->fade_a, view->fade_b, n, view->tube_first },
        .tube_fade = { view->tube_fade[0], view->tube_fade[1], view->tube_fade[2], view->tube_fade[3] },
        .wave = { view->wave[0], view->wave[1], view->wave[2], view->wave[3] },
    };
    memcpy(u.view, &view->view, sizeof u.view);
    for (int i = 0; i < 3; i++) {
        memcpy(u.light_dir[i], view->light_dir[i], sizeof view->light_dir[i]);
        memcpy(u.light_color[i], view->light_color[i], sizeof view->light_color[i]);
    }
    memcpy(u.ambient, view->ambient, sizeof view->ambient);
    memcpy(u.far_color, view->far_color, sizeof view->far_color);
    set_viewport(x, y, w, h);
    draw_list(&u, draws, count, false);
}

void rd_draw_2d(const n2o_draw* draws, uint32_t count)
{
    if (!vk.recording || !count)
        return;
    /* The largest centred 4:3 area. */
    const float w = (float)vk.width, h = (float)vk.height;
    const float pixels = w * 240.0f < h * 320.0f ? w / 320.0f : h / 240.0f;
    const view_uniforms u = { .proj = { 2.0f * pixels / w, 2.0f * pixels / h, -320.0f * pixels / w, -240.0f * pixels / h } };
    set_viewport(0, 0, vk.width, vk.height);
    draw_list(&u, draws, count, true);
}

/* Copies the picture into the next window image. False: nothing to present this frame. */
static bool record_present(VkCommandBuffer cmd, VkSemaphore acquired, uint32_t* image)
{
    if (!vk.swapchain)
        return false;
    /* A bounded wait: some compositors stop handing out images for a hidden window. */
    const VkResult r = vkAcquireNextImageKHR(vk.device, vk.swapchain, 500000000u, acquired, VK_NULL_HANDLE, image);
    if (r == VK_TIMEOUT || r == VK_NOT_READY)
        return false;
    if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR)
        vk.swap_dirty = true;
    if (r != VK_SUBOPTIMAL_KHR && r != VK_SUCCESS) {
        if (r != VK_ERROR_OUT_OF_DATE_KHR)
            vk_ok(r, "vkAcquireNextImageKHR");
        return false;
    }
    const VkImage target = vk.swap_images[*image];
    vk_image_barrier(cmd, target, VK_IMAGE_ASPECT_COLOR_BIT, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, 0, VK_IMAGE_LAYOUT_UNDEFINED,
                     VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    const VkImageBlit region = {
        .srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, .srcOffsets[1] = { vk.width, vk.height, 1 },
        .dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
        .dstOffsets[1] = { (int32_t)vk.swap_extent.width, (int32_t)vk.swap_extent.height, 1 } };
    vkCmdBlitImage(cmd, vk.color.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                   1, &region, VK_FILTER_LINEAR);
    vk_image_barrier(cmd, target, VK_IMAGE_ASPECT_COLOR_BIT, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                     VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, 0, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);   /* chained to the signal below */
    return true;
}

void rd_frame_end(void)
{
    if (!vk.recording)
        return;
    vk_frame* f = &vk.frames[vk.frame];
    vk.recording = false;
    vkCmdEndRendering(f->cmd);
    vk_image_barrier(f->cmd, vk.color.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                     VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                     VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    uint32_t image = 0;
    const bool present = record_present(f->cmd, f->acquired, &image);

    const VkSemaphoreSubmitInfo wait = { .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
        .semaphore = f->acquired, .stageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT };
    const VkSemaphoreSubmitInfo signal = { .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
        .semaphore = vk.swap_ready[image], .stageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT };
    const VkCommandBufferSubmitInfo cmd = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO, .commandBuffer = f->cmd };
    const VkSubmitInfo2 submit = { .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
        .waitSemaphoreInfoCount = present, .pWaitSemaphoreInfos = &wait,
        .commandBufferInfoCount = 1, .pCommandBufferInfos = &cmd,
        .signalSemaphoreInfoCount = present, .pSignalSemaphoreInfos = &signal };
    if (!vk_ok(vkEndCommandBuffer(f->cmd), "vkEndCommandBuffer") ||
        !vk_ok(vkResetFences(vk.device, 1, &f->done), "vkResetFences") ||
        !vk_ok(vkQueueSubmit2(vk.queue, 1, &submit, f->done), "vkQueueSubmit2")) {
        vk.lost = true;
        return;
    }
    vk.idle = false;
    vk.has_picture = true;
    vk.frame = (vk.frame + 1u) % FRAMES_IN_FLIGHT;
    if (!present)
        return;
    const VkPresentInfoKHR info = { .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
        .waitSemaphoreCount = 1, .pWaitSemaphores = &vk.swap_ready[image],
        .swapchainCount = 1, .pSwapchains = &vk.swapchain, .pImageIndices = &image };
    const VkResult r = vkQueuePresentKHR(vk.queue, &info);
    if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR)
        vk.swap_dirty = true;
    else
        vk_ok(r, "vkQueuePresentKHR");
}

bool rd_capture(const char* path)
{
    if (!vk.ready || !vk.has_picture || vk.recording)
        return false;
    const size_t pixels = (size_t)vk.width * (size_t)vk.height;
    uint8_t* data = vk_staging(pixels * 4u);
    const VkCommandBuffer cmd = data ? vk_transfer_begin() : VK_NULL_HANDLE;
    if (!cmd)
        return false;
    const VkBufferImageCopy copy = { .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
        .imageExtent = { (uint32_t)vk.width, (uint32_t)vk.height, 1 } };
    vkCmdCopyImageToBuffer(cmd, vk.color.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, vk.staging.buffer, 1, &copy);
    const VkMemoryBarrier2 barrier = { .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
        .srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT, .srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT,
        .dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT, .dstAccessMask = VK_ACCESS_2_HOST_READ_BIT };
    const VkDependencyInfo info = { .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .memoryBarrierCount = 1, .pMemoryBarriers = &barrier };
    vkCmdPipelineBarrier2(cmd, &info);
    if (!vk_transfer_end())
        return false;

    uint8_t* rgb = malloc(pixels * 3u);
    FILE* file = rgb ? fopen(path, "wb") : NULL;
    bool ok = file != NULL;
    if (ok) {
        for (size_t i = 0; i < pixels; i++)
            memcpy(rgb + 3u * i, data + 4u * i, 3);
        ok = fprintf(file, "P6\n%d %d\n255\n", vk.width, vk.height) > 0 && fwrite(rgb, 3, pixels, file) == pixels;
        ok = fclose(file) == 0 && ok;
    }
    free(rgb);
    return ok;
}
