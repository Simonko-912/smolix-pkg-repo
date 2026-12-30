/*
 * libsmolix — Vulkan-like software graphics implementation (vk)
 */
#include <smolix/vk.h>
#ifdef SMOLIX_MUSL_BUILD
#include <string.h>
#include <stdlib.h>
#endif

#define VK_MAX_PHYS 8
#define VK_EINVAL (-22)
#define VK_ENOMEM (-12)
#define VK_ENODEV (-19)

struct VkQueue {
    VkDevice *device;
    int idle;
    uint32_t submits;
};

struct VkDevice {
    GpuInfo info;
    int index;
    VkQueue queue;
};

struct VkBuffer {
    VkDevice *device;
    uint8_t *data;
    size_t size;
    int usage;
    int mapped;
};

struct VkImage {
    VkDevice *device;
    uint32_t width, height;
    int format;
    uint32_t *pixels;
};

enum {
    VK_OP_CLEAR = 1,
    VK_OP_FILL,
    VK_OP_TRIANGLES,
    VK_OP_IMAGE_TO_BUFFER,
    VK_OP_BUFFER_TO_IMAGE,
    VK_OP_PRESENT
};

typedef struct {
    int type;
    VkImage *image;
    VkBuffer *buffer;
    int x, y, w, h;
    uint32_t color;
    VkVertex *verts;
    uint32_t vcount;
    int mode;
} VkOp;

struct VkCommandBuffer {
    VkDevice *device;
    VkOp *ops;
    size_t count, cap;
    int recording;
    uint32_t submitted;
};

static GpuInfo vk_phys[VK_MAX_PHYS];
static int vk_phys_count;
static int vk_inited;

static inline uint32_t blend(uint32_t dst, uint32_t rgba) {
    uint32_t a = (rgba >> 24) & 0xFF;
    if (a == 0) return dst;
    if (a == 255) return rgba & 0xFFFFFF;
    uint32_t sr = (rgba >> 16) & 0xFF, sg = (rgba >> 8) & 0xFF, sb = rgba & 0xFF;
    uint32_t dr = (dst >> 16) & 0xFF, dg = (dst >> 8) & 0xFF, db = dst & 0xFF;
    uint32_t r = (sr * a + dr * (255 - a)) / 255;
    uint32_t g = (sg * a + dg * (255 - a)) / 255;
    uint32_t b = (sb * a + db * (255 - a)) / 255;
    return (r << 16) | (g << 8) | b;
}

static int op_push(VkCommandBuffer *c, const VkOp *op) {
    if (c->count == c->cap) {
        size_t ncap = c->cap ? c->cap * 2 : 16;
        VkOp *n = (VkOp *)realloc(c->ops, ncap * sizeof(VkOp));
        if (!n) return VK_ENOMEM;
        c->ops = n; c->cap = ncap;
    }
    c->ops[c->count++] = *op;
    return 0;
}

static void op_clear_image(VkImage *img, uint32_t rgba) {
    if (!img || !img->pixels) return;
    uint32_t rgb = rgba & 0xFFFFFF;
    size_t n = (size_t)img->width * img->height;
    for (size_t i = 0; i < n; i++) img->pixels[i] = rgb;
}

static void op_fill_rect(VkImage *img, int x, int y, int w, int h, uint32_t rgba) {
    if (!img || !img->pixels || w <= 0 || h <= 0) return;
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w, y1 = y + h;
    if (x1 > (int)img->width) x1 = (int)img->width;
    if (y1 > (int)img->height) y1 = (int)img->height;
    for (int py = y0; py < y1; py++)
        for (int px = x0; px < x1; px++)
            img->pixels[(size_t)py * img->width + px] =
                blend(img->pixels[(size_t)py * img->width + px], rgba);
}

typedef struct { float x, y; uint32_t rgba; } RVert;

static void raster_tri(VkImage *img, RVert a, RVert b, RVert c) {
    float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (area == 0.0f) return;
    int minx = (int)((a.x < b.x ? (a.x < c.x ? a.x : c.x) : (b.x < c.x ? b.x : c.x)));
    int maxx = (int)((a.x > b.x ? (a.x > c.x ? a.x : c.x) : (b.x > c.x ? b.x : c.x))) + 1;
    int miny = (int)((a.y < b.y ? (a.y < c.y ? a.y : c.y) : (b.y < c.y ? b.y : c.y)));
    int maxy = (int)((a.y > b.y ? (a.y > c.y ? a.y : c.y) : (b.y > c.y ? b.y : c.y))) + 1;
    if (minx < 0) minx = 0;
    if (miny < 0) miny = 0;
    if (maxx > (int)img->width) maxx = (int)img->width;
    if (maxy > (int)img->height) maxy = (int)img->height;
    float inv = 1.0f / area;
    int ar = (a.rgba >> 16) & 0xFF, ag = (a.rgba >> 8) & 0xFF, ab = a.rgba & 0xFF, aa = (a.rgba >> 24) & 0xFF;
    int br = (b.rgba >> 16) & 0xFF, bg = (b.rgba >> 8) & 0xFF, bb = b.rgba & 0xFF, ba = (b.rgba >> 24) & 0xFF;
    int cr = (c.rgba >> 16) & 0xFF, cg = (c.rgba >> 8) & 0xFF, cb = c.rgba & 0xFF, ca = (c.rgba >> 24) & 0xFF;
    for (int py = miny; py < maxy; py++) {
        float fy = (float)py + 0.5f;
        for (int px = minx; px < maxx; px++) {
            float fx = (float)px + 0.5f;
            float w0 = ((b.x - fx) * (c.y - fy) - (b.y - fy) * (c.x - fx)) * inv;
            float w1 = ((c.x - fx) * (a.y - fy) - (c.y - fy) * (a.x - fx)) * inv;
            float w2 = 1.0f - w0 - w1;
            if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;
            int r = (int)(w0 * ar + w1 * br + w2 * cr + 0.5f);
            int g = (int)(w0 * ag + w1 * bg + w2 * cg + 0.5f);
            int bl = (int)(w0 * ab + w1 * bb + w2 * cb + 0.5f);
            int al = (int)(w0 * aa + w1 * ba + w2 * ca + 0.5f);
            if (r < 0) { r = 0; }
            if (r > 255) { r = 255; }
            if (g < 0) { g = 0; }
            if (g > 255) { g = 255; }
            if (bl < 0) { bl = 0; }
            if (bl > 255) { bl = 255; }
            if (al < 0) { al = 0; }
            if (al > 255) { al = 255; }
            uint32_t rgba = ((uint32_t)al << 24) | ((uint32_t)r << 16) |
                            ((uint32_t)g << 8) | (uint32_t)bl;
            size_t idx = (size_t)py * img->width + px;
            img->pixels[idx] = blend(img->pixels[idx], rgba);
        }
    }
}

static void op_draw_triangles(VkImage *img, const VkVertex *v, uint32_t n) {
    if (!img || !img->pixels || !v) return;
    for (uint32_t i = 0; i + 2 < n; i += 3) {
        RVert a = { (v[i].x * 0.5f + 0.5f) * (float)img->width,
                    (v[i].y * 0.5f + 0.5f) * (float)img->height, v[i].rgba };
        RVert b = { (v[i+1].x * 0.5f + 0.5f) * (float)img->width,
                    (v[i+1].y * 0.5f + 0.5f) * (float)img->height, v[i+1].rgba };
        RVert c = { (v[i+2].x * 0.5f + 0.5f) * (float)img->width,
                    (v[i+2].y * 0.5f + 0.5f) * (float)img->height, v[i+2].rgba };
        raster_tri(img, a, b, c);
    }
}

static void op_copy_image_to_buffer(VkImage *img, VkBuffer *buf) {
    if (!img || !buf || !img->pixels || !buf->data) return;
    size_t n = (size_t)img->width * img->height * 4;
    if (n > buf->size) n = buf->size;
    memcpy(buf->data, img->pixels, n);
}

static void op_copy_buffer_to_image(VkBuffer *buf, VkImage *img) {
    if (!img || !buf || !img->pixels || !buf->data) return;
    size_t n = (size_t)img->width * img->height * 4;
    if (n > buf->size) n = buf->size;
    memcpy(img->pixels, buf->data, n);
}

static void op_present(VkImage *img, int mode, int x, int y) {
    if (!img || !img->pixels) return;
    if (mode == VK_PRESENT_1TO1)
        fb_blit_rect(x, y, img->pixels, img->width, img->height);
    else
        fb_blit(img->pixels, img->width, img->height);
}

int vk_init(void) {
    if (vk_inited) return 0;
    int n = gpu_info(vk_phys, VK_MAX_PHYS);
    if (n < 0) n = 0;
    if (n > VK_MAX_PHYS) n = VK_MAX_PHYS;
    vk_phys_count = n;
    vk_inited = 1;
    return 0;
}

void vk_shutdown(void) {
    vk_phys_count = 0;
    vk_inited = 0;
}

int vk_physical_device_count(void) {
    if (!vk_inited) vk_init();
    return vk_phys_count;
}

int vk_physical_device(int index, GpuInfo *out) {
    if (!vk_inited) vk_init();
    if (index < 0 || index >= vk_phys_count || !out) return VK_EINVAL;
    memcpy(out, &vk_phys[index], sizeof(*out));
    return 0;
}

VkDevice *vk_device_create(int physical_index) {
    if (!vk_inited) vk_init();
    if (physical_index < 0 || physical_index >= vk_phys_count) return NULL;
    VkDevice *d = (VkDevice *)malloc(sizeof(VkDevice));
    if (!d) return NULL;
    memset(d, 0, sizeof(*d));
    memcpy(&d->info, &vk_phys[physical_index], sizeof(d->info));
    d->index = physical_index;
    d->queue.device = d;
    d->queue.idle = 1;
    return d;
}

void vk_device_destroy(VkDevice *device) {
    if (!device) return;
    free(device);
}

VkQueue *vk_device_queue(VkDevice *device) {
    return device ? &device->queue : NULL;
}

int vk_queue_wait_idle(VkQueue *queue) {
    if (!queue) return VK_EINVAL;
    queue->idle = 1;
    return 0;
}

int vk_wait_idle(VkDevice *device) {
    if (!device) return VK_EINVAL;
    return vk_queue_wait_idle(&device->queue);
}

VkBuffer *vk_buffer_create(VkDevice *device, size_t size, int usage) {
    if (!device || size == 0) return NULL;
    VkBuffer *b = (VkBuffer *)malloc(sizeof(VkBuffer));
    if (!b) return NULL;
    memset(b, 0, sizeof(*b));
    b->data = (uint8_t *)malloc(size);
    if (!b->data) { free(b); return NULL; }
    memset(b->data, 0, size);
    b->device = device;
    b->size = size;
    b->usage = usage ? usage : VK_BUFFER_USAGE_HOST;
    return b;
}

void *vk_buffer_map(VkBuffer *buffer) {
    if (!buffer) return NULL;
    buffer->mapped = 1;
    return buffer->data;
}

void vk_buffer_unmap(VkBuffer *buffer) {
    if (buffer) buffer->mapped = 0;
}

int vk_buffer_write(VkBuffer *buffer, const void *data, size_t size, size_t offset) {
    if (!buffer || !data) return VK_EINVAL;
    if (offset > buffer->size || size > buffer->size - offset) return VK_EINVAL;
    memcpy(buffer->data + offset, data, size);
    return 0;
}

int vk_buffer_read(VkBuffer *buffer, void *data, size_t size, size_t offset) {
    if (!buffer || !data) return VK_EINVAL;
    if (offset > buffer->size || size > buffer->size - offset) return VK_EINVAL;
    memcpy(data, buffer->data + offset, size);
    return 0;
}

size_t vk_buffer_size(VkBuffer *buffer) {
    return buffer ? buffer->size : 0;
}

void vk_buffer_destroy(VkBuffer *buffer) {
    if (!buffer) return;
    if (buffer->data) free(buffer->data);
    free(buffer);
}

VkImage *vk_image_create(VkDevice *device, uint32_t width, uint32_t height, int format) {
    if (!device || width == 0 || height == 0) return NULL;
    if ((uint64_t)width * height > (uint64_t)16000000ULL) return NULL;
    if (format != VK_FORMAT_R8G8B8A8_UNORM) return NULL;
    VkImage *img = (VkImage *)malloc(sizeof(VkImage));
    if (!img) return NULL;
    memset(img, 0, sizeof(*img));
    size_t bytes = (size_t)width * height * 4;
    img->pixels = (uint32_t *)malloc(bytes);
    if (!img->pixels) { free(img); return NULL; }
    memset(img->pixels, 0, bytes);
    img->device = device;
    img->width = width;
    img->height = height;
    img->format = format;
    return img;
}

uint32_t vk_image_width(VkImage *image) { return image ? image->width : 0; }
uint32_t vk_image_height(VkImage *image) { return image ? image->height : 0; }
uint32_t *vk_image_pixels(VkImage *image) { return image ? image->pixels : NULL; }
size_t vk_image_bytes(VkImage *image) {
    return image ? (size_t)image->width * image->height * 4 : 0;
}

void vk_image_destroy(VkImage *image) {
    if (!image) return;
    if (image->pixels) free(image->pixels);
    free(image);
}

VkCommandBuffer *vk_cmd_create(VkDevice *device) {
    if (!device) return NULL;
    VkCommandBuffer *c = (VkCommandBuffer *)malloc(sizeof(VkCommandBuffer));
    if (!c) return NULL;
    memset(c, 0, sizeof(*c));
    c->device = device;
    return c;
}

void vk_cmd_destroy(VkCommandBuffer *cmd) {
    if (!cmd) return;
    for (size_t i = 0; i < cmd->count; i++)
        if (cmd->ops[i].type == VK_OP_TRIANGLES && cmd->ops[i].verts)
            free(cmd->ops[i].verts);
    if (cmd->ops) free(cmd->ops);
    free(cmd);
}

int vk_cmd_begin(VkCommandBuffer *cmd) {
    if (!cmd) return VK_EINVAL;
    if (cmd->recording) return -1;
    for (size_t i = 0; i < cmd->count; i++)
        if (cmd->ops[i].type == VK_OP_TRIANGLES && cmd->ops[i].verts)
            free(cmd->ops[i].verts);
    cmd->count = 0;
    cmd->recording = 1;
    return 0;
}

int vk_cmd_end(VkCommandBuffer *cmd) {
    if (!cmd || !cmd->recording) return VK_EINVAL;
    cmd->recording = 0;
    return 0;
}

int vk_cmd_clear_image(VkCommandBuffer *cmd, VkImage *image, uint32_t rgba) {
    if (!cmd || !image || !cmd->recording) return VK_EINVAL;
    VkOp op;
    memset(&op, 0, sizeof(op));
    op.type = VK_OP_CLEAR; op.image = image; op.color = rgba;
    return op_push(cmd, &op);
}

int vk_cmd_fill_rect(VkCommandBuffer *cmd, VkImage *image,
                        int x, int y, int w, int h, uint32_t rgba) {
    if (!cmd || !image || !cmd->recording || w <= 0 || h <= 0) return VK_EINVAL;
    VkOp op;
    memset(&op, 0, sizeof(op));
    op.type = VK_OP_FILL; op.image = image;
    op.x = x; op.y = y; op.w = w; op.h = h; op.color = rgba;
    return op_push(cmd, &op);
}

int vk_cmd_draw_triangles(VkCommandBuffer *cmd, VkImage *image,
                             const VkVertex *vertices, uint32_t vertex_count) {
    if (!cmd || !image || !vertices || !cmd->recording || vertex_count < 3) return VK_EINVAL;
    VkOp op;
    memset(&op, 0, sizeof(op));
    op.type = VK_OP_TRIANGLES; op.image = image;
    op.vcount = vertex_count;
    op.verts = (VkVertex *)malloc((size_t)vertex_count * sizeof(VkVertex));
    if (!op.verts) return VK_ENOMEM;
    memcpy(op.verts, vertices, (size_t)vertex_count * sizeof(VkVertex));
    int r = op_push(cmd, &op);
    if (r != 0) free(op.verts);
    return r;
}

int vk_cmd_copy_image_to_buffer(VkCommandBuffer *cmd, VkImage *image, VkBuffer *buffer) {
    if (!cmd || !image || !buffer || !cmd->recording) return VK_EINVAL;
    VkOp op;
    memset(&op, 0, sizeof(op));
    op.type = VK_OP_IMAGE_TO_BUFFER; op.image = image; op.buffer = buffer;
    return op_push(cmd, &op);
}

int vk_cmd_copy_buffer_to_image(VkCommandBuffer *cmd, VkBuffer *buffer, VkImage *image) {
    if (!cmd || !image || !buffer || !cmd->recording) return VK_EINVAL;
    VkOp op;
    memset(&op, 0, sizeof(op));
    op.type = VK_OP_BUFFER_TO_IMAGE; op.image = image; op.buffer = buffer;
    return op_push(cmd, &op);
}

int vk_cmd_present(VkCommandBuffer *cmd, VkImage *image, int mode, int x, int y) {
    if (!cmd || !image || !cmd->recording) return VK_EINVAL;
    VkOp op;
    memset(&op, 0, sizeof(op));
    op.type = VK_OP_PRESENT; op.image = image; op.mode = mode; op.x = x; op.y = y;
    return op_push(cmd, &op);
}

int vk_queue_submit(VkQueue *queue, VkCommandBuffer *cmd) {
    if (!queue || !cmd || cmd->recording) return VK_EINVAL;
    if (cmd->device != queue->device) return VK_EINVAL;
    queue->idle = 0;
    for (size_t i = 0; i < cmd->count; i++) {
        VkOp *op = &cmd->ops[i];
        switch (op->type) {
        case VK_OP_CLEAR: op_clear_image(op->image, op->color); break;
        case VK_OP_FILL: op_fill_rect(op->image, op->x, op->y, op->w, op->h, op->color); break;
        case VK_OP_TRIANGLES: op_draw_triangles(op->image, op->verts, op->vcount); break;
        case VK_OP_IMAGE_TO_BUFFER: op_copy_image_to_buffer(op->image, op->buffer); break;
        case VK_OP_BUFFER_TO_IMAGE: op_copy_buffer_to_image(op->buffer, op->image); break;
        case VK_OP_PRESENT: op_present(op->image, op->mode, op->x, op->y); break;
        default: break;
        }
    }
    for (size_t i = 0; i < cmd->count; i++)
        if (cmd->ops[i].type == VK_OP_TRIANGLES && cmd->ops[i].verts) {
            free(cmd->ops[i].verts);
            cmd->ops[i].verts = NULL;
        }
    cmd->count = 0;
    cmd->submitted++;
    queue->submits++;
    queue->idle = 1;
    return 0;
}
