/*
 * libsmolix — Vulkan-like software graphics implementation (nx_vk)
 */
#include <smolix/vk.h>

#define VK_MAX_PHYS 8
#define VK_EINVAL (-22)
#define VK_ENOMEM (-12)
#define VK_ENODEV (-19)

struct NxVkQueue {
    NxVkDevice *device;
    int idle;
    uint32_t submits;
};

struct NxVkDevice {
    NxGpuInfo info;
    int index;
    NxVkQueue queue;
};

struct NxVkBuffer {
    NxVkDevice *device;
    uint8_t *data;
    size_t size;
    int usage;
    int mapped;
};

struct NxVkImage {
    NxVkDevice *device;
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
    NxVkImage *image;
    NxVkBuffer *buffer;
    int x, y, w, h;
    uint32_t color;
    NxVkVertex *verts;
    uint32_t vcount;
    int mode;
} NxVkOp;

struct NxVkCommandBuffer {
    NxVkDevice *device;
    NxVkOp *ops;
    size_t count, cap;
    int recording;
    uint32_t submitted;
};

static NxGpuInfo vk_phys[VK_MAX_PHYS];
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

static int op_push(NxVkCommandBuffer *c, const NxVkOp *op) {
    if (c->count == c->cap) {
        size_t ncap = c->cap ? c->cap * 2 : 16;
        NxVkOp *n = (NxVkOp *)nx_realloc(c->ops, ncap * sizeof(NxVkOp));
        if (!n) return VK_ENOMEM;
        c->ops = n; c->cap = ncap;
    }
    c->ops[c->count++] = *op;
    return 0;
}

static void op_clear_image(NxVkImage *img, uint32_t rgba) {
    if (!img || !img->pixels) return;
    uint32_t rgb = rgba & 0xFFFFFF;
    size_t n = (size_t)img->width * img->height;
    for (size_t i = 0; i < n; i++) img->pixels[i] = rgb;
}

static void op_fill_rect(NxVkImage *img, int x, int y, int w, int h, uint32_t rgba) {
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

static void raster_tri(NxVkImage *img, RVert a, RVert b, RVert c) {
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

static void op_draw_triangles(NxVkImage *img, const NxVkVertex *v, uint32_t n) {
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

static void op_copy_image_to_buffer(NxVkImage *img, NxVkBuffer *buf) {
    if (!img || !buf || !img->pixels || !buf->data) return;
    size_t n = (size_t)img->width * img->height * 4;
    if (n > buf->size) n = buf->size;
    nx_memcpy(buf->data, img->pixels, n);
}

static void op_copy_buffer_to_image(NxVkBuffer *buf, NxVkImage *img) {
    if (!img || !buf || !img->pixels || !buf->data) return;
    size_t n = (size_t)img->width * img->height * 4;
    if (n > buf->size) n = buf->size;
    nx_memcpy(img->pixels, buf->data, n);
}

static void op_present(NxVkImage *img, int mode, int x, int y) {
    if (!img || !img->pixels) return;
    if (mode == NX_VK_PRESENT_1TO1)
        nx_fb_blit_rect(x, y, img->pixels, img->width, img->height);
    else
        nx_fb_blit(img->pixels, img->width, img->height);
}

int nx_vk_init(void) {
    if (vk_inited) return 0;
    int n = nx_gpu_info(vk_phys, VK_MAX_PHYS);
    if (n < 0) n = 0;
    if (n > VK_MAX_PHYS) n = VK_MAX_PHYS;
    vk_phys_count = n;
    vk_inited = 1;
    return 0;
}

void nx_vk_shutdown(void) {
    vk_phys_count = 0;
    vk_inited = 0;
}

int nx_vk_physical_device_count(void) {
    if (!vk_inited) nx_vk_init();
    return vk_phys_count;
}

int nx_vk_physical_device(int index, NxGpuInfo *out) {
    if (!vk_inited) nx_vk_init();
    if (index < 0 || index >= vk_phys_count || !out) return VK_EINVAL;
    nx_memcpy(out, &vk_phys[index], sizeof(*out));
    return 0;
}

NxVkDevice *nx_vk_device_create(int physical_index) {
    if (!vk_inited) nx_vk_init();
    if (physical_index < 0 || physical_index >= vk_phys_count) return NULL;
    NxVkDevice *d = (NxVkDevice *)nx_malloc(sizeof(NxVkDevice));
    if (!d) return NULL;
    nx_memset(d, 0, sizeof(*d));
    nx_memcpy(&d->info, &vk_phys[physical_index], sizeof(d->info));
    d->index = physical_index;
    d->queue.device = d;
    d->queue.idle = 1;
    return d;
}

void nx_vk_device_destroy(NxVkDevice *device) {
    if (!device) return;
    nx_free(device);
}

NxVkQueue *nx_vk_device_queue(NxVkDevice *device) {
    return device ? &device->queue : NULL;
}

int nx_vk_queue_wait_idle(NxVkQueue *queue) {
    if (!queue) return VK_EINVAL;
    queue->idle = 1;
    return 0;
}

int nx_vk_wait_idle(NxVkDevice *device) {
    if (!device) return VK_EINVAL;
    return nx_vk_queue_wait_idle(&device->queue);
}

NxVkBuffer *nx_vk_buffer_create(NxVkDevice *device, size_t size, int usage) {
    if (!device || size == 0) return NULL;
    NxVkBuffer *b = (NxVkBuffer *)nx_malloc(sizeof(NxVkBuffer));
    if (!b) return NULL;
    nx_memset(b, 0, sizeof(*b));
    b->data = (uint8_t *)nx_malloc(size);
    if (!b->data) { nx_free(b); return NULL; }
    nx_memset(b->data, 0, size);
    b->device = device;
    b->size = size;
    b->usage = usage ? usage : NX_VK_BUFFER_USAGE_HOST;
    return b;
}

void *nx_vk_buffer_map(NxVkBuffer *buffer) {
    if (!buffer) return NULL;
    buffer->mapped = 1;
    return buffer->data;
}

void nx_vk_buffer_unmap(NxVkBuffer *buffer) {
    if (buffer) buffer->mapped = 0;
}

int nx_vk_buffer_write(NxVkBuffer *buffer, const void *data, size_t size, size_t offset) {
    if (!buffer || !data) return VK_EINVAL;
    if (offset > buffer->size || size > buffer->size - offset) return VK_EINVAL;
    nx_memcpy(buffer->data + offset, data, size);
    return 0;
}

int nx_vk_buffer_read(NxVkBuffer *buffer, void *data, size_t size, size_t offset) {
    if (!buffer || !data) return VK_EINVAL;
    if (offset > buffer->size || size > buffer->size - offset) return VK_EINVAL;
    nx_memcpy(data, buffer->data + offset, size);
    return 0;
}

size_t nx_vk_buffer_size(NxVkBuffer *buffer) {
    return buffer ? buffer->size : 0;
}

void nx_vk_buffer_destroy(NxVkBuffer *buffer) {
    if (!buffer) return;
    if (buffer->data) nx_free(buffer->data);
    nx_free(buffer);
}

NxVkImage *nx_vk_image_create(NxVkDevice *device, uint32_t width, uint32_t height, int format) {
    if (!device || width == 0 || height == 0) return NULL;
    if ((uint64_t)width * height > (uint64_t)16000000ULL) return NULL;
    if (format != NX_VK_FORMAT_R8G8B8A8_UNORM) return NULL;
    NxVkImage *img = (NxVkImage *)nx_malloc(sizeof(NxVkImage));
    if (!img) return NULL;
    nx_memset(img, 0, sizeof(*img));
    size_t bytes = (size_t)width * height * 4;
    img->pixels = (uint32_t *)nx_malloc(bytes);
    if (!img->pixels) { nx_free(img); return NULL; }
    nx_memset(img->pixels, 0, bytes);
    img->device = device;
    img->width = width;
    img->height = height;
    img->format = format;
    return img;
}

uint32_t nx_vk_image_width(NxVkImage *image) { return image ? image->width : 0; }
uint32_t nx_vk_image_height(NxVkImage *image) { return image ? image->height : 0; }
uint32_t *nx_vk_image_pixels(NxVkImage *image) { return image ? image->pixels : NULL; }
size_t nx_vk_image_bytes(NxVkImage *image) {
    return image ? (size_t)image->width * image->height * 4 : 0;
}

void nx_vk_image_destroy(NxVkImage *image) {
    if (!image) return;
    if (image->pixels) nx_free(image->pixels);
    nx_free(image);
}

NxVkCommandBuffer *nx_vk_cmd_create(NxVkDevice *device) {
    if (!device) return NULL;
    NxVkCommandBuffer *c = (NxVkCommandBuffer *)nx_malloc(sizeof(NxVkCommandBuffer));
    if (!c) return NULL;
    nx_memset(c, 0, sizeof(*c));
    c->device = device;
    return c;
}

void nx_vk_cmd_destroy(NxVkCommandBuffer *cmd) {
    if (!cmd) return;
    for (size_t i = 0; i < cmd->count; i++)
        if (cmd->ops[i].type == VK_OP_TRIANGLES && cmd->ops[i].verts)
            nx_free(cmd->ops[i].verts);
    if (cmd->ops) nx_free(cmd->ops);
    nx_free(cmd);
}

int nx_vk_cmd_begin(NxVkCommandBuffer *cmd) {
    if (!cmd) return VK_EINVAL;
    if (cmd->recording) return -1;
    for (size_t i = 0; i < cmd->count; i++)
        if (cmd->ops[i].type == VK_OP_TRIANGLES && cmd->ops[i].verts)
            nx_free(cmd->ops[i].verts);
    cmd->count = 0;
    cmd->recording = 1;
    return 0;
}

int nx_vk_cmd_end(NxVkCommandBuffer *cmd) {
    if (!cmd || !cmd->recording) return VK_EINVAL;
    cmd->recording = 0;
    return 0;
}

int nx_vk_cmd_clear_image(NxVkCommandBuffer *cmd, NxVkImage *image, uint32_t rgba) {
    if (!cmd || !image || !cmd->recording) return VK_EINVAL;
    NxVkOp op;
    nx_memset(&op, 0, sizeof(op));
    op.type = VK_OP_CLEAR; op.image = image; op.color = rgba;
    return op_push(cmd, &op);
}

int nx_vk_cmd_fill_rect(NxVkCommandBuffer *cmd, NxVkImage *image,
                        int x, int y, int w, int h, uint32_t rgba) {
    if (!cmd || !image || !cmd->recording || w <= 0 || h <= 0) return VK_EINVAL;
    NxVkOp op;
    nx_memset(&op, 0, sizeof(op));
    op.type = VK_OP_FILL; op.image = image;
    op.x = x; op.y = y; op.w = w; op.h = h; op.color = rgba;
    return op_push(cmd, &op);
}

int nx_vk_cmd_draw_triangles(NxVkCommandBuffer *cmd, NxVkImage *image,
                             const NxVkVertex *vertices, uint32_t vertex_count) {
    if (!cmd || !image || !vertices || !cmd->recording || vertex_count < 3) return VK_EINVAL;
    NxVkOp op;
    nx_memset(&op, 0, sizeof(op));
    op.type = VK_OP_TRIANGLES; op.image = image;
    op.vcount = vertex_count;
    op.verts = (NxVkVertex *)nx_malloc((size_t)vertex_count * sizeof(NxVkVertex));
    if (!op.verts) return VK_ENOMEM;
    nx_memcpy(op.verts, vertices, (size_t)vertex_count * sizeof(NxVkVertex));
    int r = op_push(cmd, &op);
    if (r != 0) nx_free(op.verts);
    return r;
}

int nx_vk_cmd_copy_image_to_buffer(NxVkCommandBuffer *cmd, NxVkImage *image, NxVkBuffer *buffer) {
    if (!cmd || !image || !buffer || !cmd->recording) return VK_EINVAL;
    NxVkOp op;
    nx_memset(&op, 0, sizeof(op));
    op.type = VK_OP_IMAGE_TO_BUFFER; op.image = image; op.buffer = buffer;
    return op_push(cmd, &op);
}

int nx_vk_cmd_copy_buffer_to_image(NxVkCommandBuffer *cmd, NxVkBuffer *buffer, NxVkImage *image) {
    if (!cmd || !image || !buffer || !cmd->recording) return VK_EINVAL;
    NxVkOp op;
    nx_memset(&op, 0, sizeof(op));
    op.type = VK_OP_BUFFER_TO_IMAGE; op.image = image; op.buffer = buffer;
    return op_push(cmd, &op);
}

int nx_vk_cmd_present(NxVkCommandBuffer *cmd, NxVkImage *image, int mode, int x, int y) {
    if (!cmd || !image || !cmd->recording) return VK_EINVAL;
    NxVkOp op;
    nx_memset(&op, 0, sizeof(op));
    op.type = VK_OP_PRESENT; op.image = image; op.mode = mode; op.x = x; op.y = y;
    return op_push(cmd, &op);
}

int nx_vk_queue_submit(NxVkQueue *queue, NxVkCommandBuffer *cmd) {
    if (!queue || !cmd || cmd->recording) return VK_EINVAL;
    if (cmd->device != queue->device) return VK_EINVAL;
    queue->idle = 0;
    for (size_t i = 0; i < cmd->count; i++) {
        NxVkOp *op = &cmd->ops[i];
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
            nx_free(cmd->ops[i].verts);
            cmd->ops[i].verts = NULL;
        }
    cmd->count = 0;
    cmd->submitted++;
    queue->submits++;
    queue->idle = 1;
    return 0;
}
