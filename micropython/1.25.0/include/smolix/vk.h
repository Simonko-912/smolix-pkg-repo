/*
 * Smolix OS — Vulkan-like graphics API (nx_vk)
 *
 * A small, real software-rendering API modeled after Vulkan's object model:
 * physical devices are discovered from Smolix GPU/PCI info, logical devices
 * own queues, buffers, images and command buffers; commands are recorded
 * and submitted to a queue which rasterizes into an RGBA image and can
 * present it to the UEFI framebuffer.
 *
 * Colors are packed 0xAARRGGBB. Image pixels are stored as 0x00RRGGBB.
 * Vertex coordinates are normalized device coordinates: (-1,-1) is the
 * top-left of the image and (1,1) is the bottom-right.
 */
#pragma once
#include <smolix/libc.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct NxVkDevice NxVkDevice;
typedef struct NxVkQueue NxVkQueue;
typedef struct NxVkBuffer NxVkBuffer;
typedef struct NxVkImage NxVkImage;
typedef struct NxVkCommandBuffer NxVkCommandBuffer;

#define NX_VK_FORMAT_R8G8B8A8_UNORM 0

#define NX_VK_BUFFER_USAGE_HOST         0x1
#define NX_VK_BUFFER_USAGE_TRANSFER_SRC 0x2
#define NX_VK_BUFFER_USAGE_TRANSFER_DST 0x4

#define NX_VK_IMAGE_USAGE_COLOR_ATTACHMENT 0x1
#define NX_VK_IMAGE_USAGE_TRANSFER_SRC     0x2
#define NX_VK_IMAGE_USAGE_TRANSFER_DST     0x4

#define NX_VK_PRESENT_SCALED 0
#define NX_VK_PRESENT_1TO1   1

typedef struct {
    float    x, y, z;
    uint32_t rgba; /* 0xAARRGGBB */
} NxVkVertex;

/* Instance / physical devices */
int  nx_vk_init(void);
void nx_vk_shutdown(void);
int  nx_vk_physical_device_count(void);
int  nx_vk_physical_device(int index, NxGpuInfo *out);

/* Logical device and queue */
NxVkDevice *nx_vk_device_create(int physical_index);
void        nx_vk_device_destroy(NxVkDevice *device);
NxVkQueue  *nx_vk_device_queue(NxVkDevice *device);
int         nx_vk_queue_wait_idle(NxVkQueue *queue);
int         nx_vk_queue_submit(NxVkQueue *queue, NxVkCommandBuffer *cmd);
int         nx_vk_wait_idle(NxVkDevice *device);

/* Host-visible buffers */
NxVkBuffer *nx_vk_buffer_create(NxVkDevice *device, size_t size, int usage);
void       *nx_vk_buffer_map(NxVkBuffer *buffer);
void        nx_vk_buffer_unmap(NxVkBuffer *buffer);
int         nx_vk_buffer_write(NxVkBuffer *buffer, const void *data, size_t size, size_t offset);
int         nx_vk_buffer_read(NxVkBuffer *buffer, void *data, size_t size, size_t offset);
size_t      nx_vk_buffer_size(NxVkBuffer *buffer);
void        nx_vk_buffer_destroy(NxVkBuffer *buffer);

/* Render-target storage images */
NxVkImage  *nx_vk_image_create(NxVkDevice *device, uint32_t width, uint32_t height, int format);
uint32_t    nx_vk_image_width(NxVkImage *image);
uint32_t    nx_vk_image_height(NxVkImage *image);
uint32_t   *nx_vk_image_pixels(NxVkImage *image);
size_t      nx_vk_image_bytes(NxVkImage *image);
void        nx_vk_image_destroy(NxVkImage *image);

/* Command recording */
NxVkCommandBuffer *nx_vk_cmd_create(NxVkDevice *device);
void nx_vk_cmd_destroy(NxVkCommandBuffer *cmd);
int  nx_vk_cmd_begin(NxVkCommandBuffer *cmd);
int  nx_vk_cmd_end(NxVkCommandBuffer *cmd);
int  nx_vk_cmd_clear_image(NxVkCommandBuffer *cmd, NxVkImage *image, uint32_t rgba);
int  nx_vk_cmd_fill_rect(NxVkCommandBuffer *cmd, NxVkImage *image,
                         int x, int y, int w, int h, uint32_t rgba);
int  nx_vk_cmd_draw_triangles(NxVkCommandBuffer *cmd, NxVkImage *image,
                              const NxVkVertex *vertices, uint32_t vertex_count);
int  nx_vk_cmd_copy_image_to_buffer(NxVkCommandBuffer *cmd, NxVkImage *image, NxVkBuffer *buffer);
int  nx_vk_cmd_copy_buffer_to_image(NxVkCommandBuffer *cmd, NxVkBuffer *buffer, NxVkImage *image);
int  nx_vk_cmd_present(NxVkCommandBuffer *cmd, NxVkImage *image, int mode, int x, int y);

#ifdef __cplusplus
}
#endif
