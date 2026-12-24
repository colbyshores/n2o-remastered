/* The Vulkan renderer's own parts. main.c and the tests use only the first block. */
#ifndef N2O_RENDER_VK_H
#define N2O_RENDER_VK_H

#include "n2o/render.h"

#include <vulkan/vulkan.h>

struct SDL_Window;

/* Call before rd_init. window NULL: render offscreen, no surface. */
void rdvk_configure(struct SDL_Window* window, int width, int height);
/* Between frames. A zero size (minimised) keeps the old one. */
void rdvk_resize(int width, int height);
bool rdvk_failed(void);                 /* the device is lost: quit */
uint32_t rdvk_validation_errors(void);  /* counted when N2O_VALIDATION=1 is in the environment */

/* ---- internal ---- */

#define FRAMES_IN_FLIGHT 2
#define MAX_MESHES 1024u                /* slot 0 unused */
#define MAX_TEXTURES 1024u              /* slot 0 is white, for untextured draws */
#define MAX_DYNAMIC_MESHES 1024u
#define DYNAMIC_MESH 0x8000u            /* handle bit */
#define MAX_HANDLES 16384u              /* of all draws of a frame; a row of a bent wall takes three */
#define MAX_VIEWS 64u                   /* rd_draw_* calls per frame */
#define MAX_SWAP_IMAGES 8u
#define TARGET_FORMAT VK_FORMAT_R8G8B8A8_UNORM   /* colours stay in the PS1's own gamma space */
#define DEPTH_FORMAT VK_FORMAT_D32_SFLOAT        /* reversed: near = 1, far = 0 */

typedef struct { VkBuffer buffer; VkDeviceMemory memory; void* map; VkDeviceSize size; } vk_buffer;
typedef struct { VkImage image; VkImageView view; VkDeviceMemory memory; } vk_image;
/* What a mesh's vertices are: n2o_vertex, n2o_hd_vertex, n2o_wall_vertex. */
enum { MESH_PLAIN, MESH_HANDLES, MESH_WALLS, MESH_KINDS };
/* Light beside the vertices of walls: for each frame in flight and view, and what of each is not zero. */
#define MAX_LIT 512u
typedef struct { vk_buffer buffer; struct { uint32_t first, count; } lit[MAX_LIT]; uint32_t lit_count; uint64_t frame; } vk_light;
typedef struct { vk_light set[FRAMES_IN_FLIGHT][N2O_LIGHT_SETS]; } vk_wall_light;
typedef struct { vk_buffer buffer; VkDeviceSize index_offset; uint32_t vertex_count, index_count; int kind; vk_wall_light* light; } vk_mesh;
typedef struct { uint32_t first_vertex, first_index, index_count; } vk_dynamic_mesh;

typedef struct {
    VkCommandPool pool;
    VkCommandBuffer cmd;
    VkFence done;
    VkSemaphore acquired;
    vk_buffer vertices, indices, views, handles;        /* host visible */
    VkDescriptorSet view_set, handle_set;
} vk_frame;

typedef struct {
    struct SDL_Window* window;
    int width, height;                  /* of the render target */
    bool ready, lost, idle;             /* idle: nothing submitted since the last wait */

    VkInstance instance;
    VkDebugUtilsMessengerEXT messenger;
    VkSurfaceKHR surface;
    VkPhysicalDevice physical;
    VkPhysicalDeviceProperties properties;
    VkPhysicalDeviceMemoryProperties memory;
    VkDevice device;
    uint32_t family;
    VkQueue queue;
    VkSampleCountFlagBits samples;

    VkSwapchainKHR swapchain;
    VkExtent2D swap_extent;
    uint32_t swap_count;
    VkImage swap_images[MAX_SWAP_IMAGES];
    VkSemaphore swap_ready[MAX_SWAP_IMAGES];
    bool swap_dirty;

    vk_image color, multisampled, depth;
    bool has_picture;                   /* color holds a finished frame, in TRANSFER_SRC layout */

    VkCommandPool transfer_pool;
    VkCommandBuffer transfer_cmd;
    VkFence transfer_done;
    vk_buffer staging;

    VkSampler samplers[4];              /* clamp, repeat; the same without filtering */
    VkDescriptorSetLayout view_layout, texture_layout, handle_layout;
    VkDescriptorPool descriptors;
    VkDescriptorSet texture_sets[MAX_TEXTURES];
    VkPipelineLayout layout;
    VkPipeline pipelines[MESH_KINDS][N2O_BLEND_COUNT];

    vk_mesh meshes[MAX_MESHES];
    vk_image textures[MAX_TEXTURES];

    vk_frame frames[FRAMES_IN_FLIGHT];
    uint32_t frame;                     /* index into frames */
    uint64_t frame_number;              /* from 1 */
    bool recording;
    uint32_t view_stride, view_count, dynamic_vertices, dynamic_indices, dynamic_count, handle_count;
    vk_dynamic_mesh dynamic[MAX_DYNAMIC_MESHES];
} vk_state;

extern vk_state vk;

/* vk_device.c */
bool vk_ok(VkResult result, const char* what);          /* logs failures; notes a lost device */
bool vk_device_create(void);
void vk_device_destroy(void);
void vk_wait_idle(void);
bool vk_swapchain_build(void);          /* false: nothing to present to at the moment */
void vk_swapchain_destroy(void);

/* vk_resources.c */
void vk_mesh_destroy(vk_mesh* mesh);     /* the device must be idle */
bool vk_buffer_create(vk_buffer* out, VkDeviceSize size, VkBufferUsageFlags usage, bool host_visible);
void vk_buffer_destroy(vk_buffer* buffer);
bool vk_image_create(vk_image* out, VkFormat format, uint32_t width, uint32_t height, uint32_t mips,
                     VkSampleCountFlagBits samples, VkImageUsageFlags usage);
void vk_image_destroy(vk_image* image);
/* One-off commands on the queue; vk_transfer_end waits for them. */
VkCommandBuffer vk_transfer_begin(void);
bool vk_transfer_end(void);
void* vk_staging(VkDeviceSize size);    /* mapped and valid until the next call; NULL on failure */
void vk_image_barrier(VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect,
                      VkPipelineStageFlags2 src_stage, VkAccessFlags2 src_access, VkImageLayout from,
                      VkPipelineStageFlags2 dst_stage, VkAccessFlags2 dst_access, VkImageLayout to);
bool vk_white_texture_create(void);

#endif
