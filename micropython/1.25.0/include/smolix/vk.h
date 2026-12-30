/*
 * Smolix OS — Vulkan-like graphics API (vk)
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
#ifndef SMOLIX_MUSL_BUILD
#include <smolix/libc.h>
#else
#include <stdint.h>
#include <stddef.h>
#define GPU_MAX 8
typedef struct {
    uint64_t bar_base[6];
    uint64_t bar_size[6];
    uint64_t vram_bytes;
    uint64_t shared_bytes;
    uint64_t aperture_bytes;
    uint64_t fb_phys;
    uint64_t fb_size;
    uint32_t index;
    uint32_t fb_width;
    uint32_t fb_height;
    uint32_t fb_pitch;
    uint32_t fb_format;
    uint16_t vendor;
    uint16_t device;
    uint8_t  bus, dev, func;
    uint8_t  cls, subclass, progif;
    uint8_t  integrated;
    uint8_t  active;
    uint8_t  bar_count;
    uint8_t  header_type;
    uint8_t  _pad[2];
    uint32_t reserved;
    char     name[64];
    char     vendor_name[32];
    char     driver[32];
    char     vram_type[24];
} GpuInfo;
typedef struct {
    uint32_t pid;
    uint32_t ppid;
    uint32_t state;
    uint32_t uid;
    uint64_t cpu_ticks;
    uint64_t start_ms;
    char     name[24];
    uint64_t rss_bytes;
    char     username[32];
    int32_t  level;
    int32_t  _pad;
} ProcInfo;
typedef struct {
    uint64_t total_mem;
    uint64_t free_mem;
    uint64_t heap_total;
    uint64_t uptime_ms;
    uint32_t task_count;
    uint32_t max_tasks;
} SysInfo;
typedef struct {
    char vendor[13];
    char brand[49];
    uint32_t family, model, stepping, cpu_count;
} CpuInfo;
typedef struct {
    uint16_t year;
    uint8_t  month, day;
    uint8_t  hour, minute, second;
} Time;
typedef struct {
    uint8_t bus, dev, func, cls, subclass, progif;
    uint16_t vendor, device;
} PciInfo;
int gpu_info(GpuInfo *out, int max_count);
int fb_blit(const uint32_t *pixels, uint32_t width, uint32_t height);
int fb_blit_rect(int x, int y, const uint32_t *pixels, uint32_t width, uint32_t height);
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct VkDevice VkDevice;
typedef struct VkQueue VkQueue;
typedef struct VkBuffer VkBuffer;
typedef struct VkImage VkImage;
typedef struct VkCommandBuffer VkCommandBuffer;

#define VK_FORMAT_R8G8B8A8_UNORM 0

#define VK_BUFFER_USAGE_HOST         0x1
#define VK_BUFFER_USAGE_TRANSFER_SRC 0x2
#define VK_BUFFER_USAGE_TRANSFER_DST 0x4

#define VK_IMAGE_USAGE_COLOR_ATTACHMENT 0x1
#define VK_IMAGE_USAGE_TRANSFER_SRC     0x2
#define VK_IMAGE_USAGE_TRANSFER_DST     0x4

#define VK_PRESENT_SCALED 0
#define VK_PRESENT_1TO1   1

typedef struct {
    float    x, y, z;
    uint32_t rgba; /* 0xAARRGGBB */
} VkVertex;

/* Instance / physical devices */
int  vk_init(void);
void vk_shutdown(void);
int  vk_physical_device_count(void);
int  vk_physical_device(int index, GpuInfo *out);

/* Logical device and queue */
VkDevice *vk_device_create(int physical_index);
void        vk_device_destroy(VkDevice *device);
VkQueue  *vk_device_queue(VkDevice *device);
int         vk_queue_wait_idle(VkQueue *queue);
int         vk_queue_submit(VkQueue *queue, VkCommandBuffer *cmd);
int         vk_wait_idle(VkDevice *device);

/* Host-visible buffers */
VkBuffer *vk_buffer_create(VkDevice *device, size_t size, int usage);
void       *vk_buffer_map(VkBuffer *buffer);
void        vk_buffer_unmap(VkBuffer *buffer);
int         vk_buffer_write(VkBuffer *buffer, const void *data, size_t size, size_t offset);
int         vk_buffer_read(VkBuffer *buffer, void *data, size_t size, size_t offset);
size_t      vk_buffer_size(VkBuffer *buffer);
void        vk_buffer_destroy(VkBuffer *buffer);

/* Render-target storage images */
VkImage  *vk_image_create(VkDevice *device, uint32_t width, uint32_t height, int format);
uint32_t    vk_image_width(VkImage *image);
uint32_t    vk_image_height(VkImage *image);
uint32_t   *vk_image_pixels(VkImage *image);
size_t      vk_image_bytes(VkImage *image);
void        vk_image_destroy(VkImage *image);

/* Command recording */
VkCommandBuffer *vk_cmd_create(VkDevice *device);
void vk_cmd_destroy(VkCommandBuffer *cmd);
int  vk_cmd_begin(VkCommandBuffer *cmd);
int  vk_cmd_end(VkCommandBuffer *cmd);
int  vk_cmd_clear_image(VkCommandBuffer *cmd, VkImage *image, uint32_t rgba);
int  vk_cmd_fill_rect(VkCommandBuffer *cmd, VkImage *image,
                         int x, int y, int w, int h, uint32_t rgba);
int  vk_cmd_draw_triangles(VkCommandBuffer *cmd, VkImage *image,
                              const VkVertex *vertices, uint32_t vertex_count);
int  vk_cmd_copy_image_to_buffer(VkCommandBuffer *cmd, VkImage *image, VkBuffer *buffer);
int  vk_cmd_copy_buffer_to_image(VkCommandBuffer *cmd, VkBuffer *buffer, VkImage *image);
int  vk_cmd_present(VkCommandBuffer *cmd, VkImage *image, int mode, int x, int y);

#ifdef __cplusplus
}
#endif
