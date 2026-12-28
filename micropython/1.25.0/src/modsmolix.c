/*
 * Smolix MicroPython built-in module: import smolix
 *
 * Exposes Smolix OS information, the UEFI framebuffer, terminal/mouse
 * controls, process/PCI/GPU discovery and the nx_vk software renderer.
 * Talks to the kernel through the tagged Smolix syscall ABI (int 0x80).
 */
#include <stdlib.h>
#include <string.h>

#include "py/runtime.h"
#include "py/obj.h"
#include "smolix/vk.h"

/* Tagged Smolix syscall numbers (see user/libsmolix/include/smolix/syscalls.h) */
#define SYS_GETPID       39
#define SYS_GETPPID      110
#define SYS_GETUID       102
#define SYS_GETCWD       79
#define SYS_SLEEP        162
#define SYS_GETENV       310
#define SYS_TERM_SETFG   400
#define SYS_TERM_SETBG   401
#define SYS_TERM_CLEAR   402
#define SYS_TERM_ROWS    404
#define SYS_TERM_COLS    405
#define SYS_UPTIME       410
#define SYS_GETTIME      411
#define SYS_FB_INFO      420
#define SYS_FB_BLIT      421
#define SYS_FB_SETPX     422
#define SYS_FB_BLIT_RECT 423
#define SYS_FB_GETPX     424
#define SYS_FB_FILL_RECT 427
#define SYS_MOUSE_CTL    425
#define SYS_MOUSE_GET    426
#define SYS_SYSINFO      472
#define SYS_PROC_LIST    473
#define SYS_CPU_INFO     478
#define SYS_PCI_LIST     479
#define SYS_GPU_INFO     485
#define SYS_HTTP_REQUEST 509
#define SYS_POLLKEY      492

static long mp_sys3(long nr, long a1, long a2, long a3) {
    register long rax __asm__("rax") = nr | 0x1000;
    register long rdi __asm__("rdi") = a1;
    register long rsi __asm__("rsi") = a2;
    register long rdx __asm__("rdx") = a3;
    __asm__ volatile("int $0x80"
                     : "+r"(rax)
                     : "r"(rdi), "r"(rsi), "r"(rdx)
                     : "rcx", "r11", "memory");
    return rax;
}

/* ── libsmolix symbols required by the shared nx_vk implementation ── */
void *nx_malloc(size_t n) { return malloc(n); }
void nx_free(void *p) { free(p); }
void *nx_realloc(void *p, size_t n) { return realloc(p, n); }
void *nx_memcpy(void *d, const void *s, size_t n) { return memcpy(d, s, n); }
void *nx_memset(void *d, int c, size_t n) { return memset(d, c, n); }

int nx_gpu_info(NxGpuInfo *out, int max_count) {
    if (!out || max_count <= 0) return -1;
    return (int)mp_sys3(SYS_GPU_INFO, (long)(uintptr_t)out, max_count, 0);
}

int nx_fb_blit(const uint32_t *pixels, uint32_t width, uint32_t height) {
    return (int)mp_sys3(SYS_FB_BLIT, (long)(uintptr_t)pixels, (long)width, (long)height);
}

int nx_fb_blit_rect(int x, int y, const uint32_t *pixels, uint32_t width, uint32_t height) {
    struct { int x, y; uint32_t w, h; uint64_t src; } q =
        { x, y, width, height, (uint64_t)(uintptr_t)pixels };
    return (int)mp_sys3(SYS_FB_BLIT_RECT, (long)(uintptr_t)&q, 0, 0);
}

/* ── dictionary helpers ─────────────────────────────────────────── */
static void put_obj(mp_obj_t d, const char *key, mp_obj_t val) {
    mp_obj_dict_store(d, mp_obj_new_str(key, strlen(key)), val);
}

static void put_str(mp_obj_t d, const char *key, const char *val) {
    if (!val) val = "";
    put_obj(d, key, mp_obj_new_str(val, strlen(val)));
}

static void put_int(mp_obj_t d, const char *key, long long val) {
    put_obj(d, key, mp_obj_new_int((mp_int_t)val));
}

static void put_uint(mp_obj_t d, const char *key, unsigned long long val) {
    put_obj(d, key, mp_obj_new_int_from_uint((mp_uint_t)val));
}

static void put_bool(mp_obj_t d, const char *key, int val) {
    put_obj(d, key, mp_obj_new_bool(val != 0));
}

static void put_str_buf(mp_obj_t d, const char *key, const char *buf) {
    size_t n = 0;
    while (n < 256 && buf[n]) n++;
    put_obj(d, key, mp_obj_new_str(buf, n));
}

/* ── OS information ─────────────────────────────────────────────── */
static mp_obj_t mod_smolix_info(void) {
    mp_obj_t d = mp_obj_new_dict(0);
    put_str(d, "name", "Smolix");
    put_str(d, "version", "0.1");
    put_str(d, "machine", "x86_64");
    put_int(d, "pid", mp_sys3(SYS_GETPID, 0, 0, 0));
    put_int(d, "ppid", mp_sys3(SYS_GETPPID, 0, 0, 0));
    put_int(d, "uid", mp_sys3(SYS_GETUID, 0, 0, 0));
    put_uint(d, "uptime_ms", (unsigned long long)mp_sys3(SYS_UPTIME, 0, 0, 0));
    put_int(d, "rows", mp_sys3(SYS_TERM_ROWS, 0, 0, 0));
    put_int(d, "cols", mp_sys3(SYS_TERM_COLS, 0, 0, 0));
    char cwd[256];
    memset(cwd, 0, sizeof(cwd));
    if (mp_sys3(SYS_GETCWD, (long)(uintptr_t)cwd, sizeof(cwd), 0) >= 0)
        put_str(d, "cwd", cwd);
    else
        put_str(d, "cwd", "");
    return d;
}
static MP_DEFINE_CONST_FUN_OBJ_0(mod_smolix_info_obj, mod_smolix_info);

static mp_obj_t mod_smolix_sysinfo(void) {
    NxSysInfo si;
    memset(&si, 0, sizeof(si));
    long r = mp_sys3(SYS_SYSINFO, (long)(uintptr_t)&si, 0, 0);
    if (r < 0) mp_raise_OSError((int)-r);
    mp_obj_t d = mp_obj_new_dict(0);
    put_uint(d, "total_mem", (unsigned long long)si.total_mem);
    put_uint(d, "free_mem", (unsigned long long)si.free_mem);
    put_uint(d, "used_mem", (unsigned long long)(si.total_mem > si.free_mem ? si.total_mem - si.free_mem : 0));
    put_uint(d, "heap_total", (unsigned long long)si.heap_total);
    put_uint(d, "uptime_ms", (unsigned long long)si.uptime_ms);
    put_uint(d, "task_count", si.task_count);
    put_uint(d, "max_tasks", si.max_tasks);
    return d;
}
static MP_DEFINE_CONST_FUN_OBJ_0(mod_smolix_sysinfo_obj, mod_smolix_sysinfo);

static mp_obj_t mod_smolix_cpuinfo(void) {
    NxCpuInfo c;
    memset(&c, 0, sizeof(c));
    long r = mp_sys3(SYS_CPU_INFO, (long)(uintptr_t)&c, 0, 0);
    if (r < 0) mp_raise_OSError((int)-r);
    mp_obj_t d = mp_obj_new_dict(0);
    c.vendor[12] = 0; c.brand[48] = 0;
    put_str(d, "vendor", c.vendor);
    put_str(d, "brand", c.brand);
    put_uint(d, "family", c.family);
    put_uint(d, "model", c.model);
    put_uint(d, "stepping", c.stepping);
    put_uint(d, "count", c.cpu_count);
    return d;
}
static MP_DEFINE_CONST_FUN_OBJ_0(mod_smolix_cpuinfo_obj, mod_smolix_cpuinfo);

static mp_obj_t mod_smolix_time(void) {
    uint8_t buf[sizeof(NxTime)];
    memset(buf, 0, sizeof(buf));
    mp_sys3(SYS_GETTIME, (long)(uintptr_t)buf, 0, 0);
    NxTime t;
    memcpy(&t, buf, sizeof(t));
    mp_obj_t d = mp_obj_new_dict(0);
    put_uint(d, "year", t.year);
    put_uint(d, "month", t.month);
    put_uint(d, "day", t.day);
    put_uint(d, "hour", t.hour);
    put_uint(d, "minute", t.minute);
    put_uint(d, "second", t.second);
    return d;
}
static MP_DEFINE_CONST_FUN_OBJ_0(mod_smolix_time_obj, mod_smolix_time);

static mp_obj_t mod_smolix_getenv(size_t n_args, const mp_obj_t *args) {
    const char *name = mp_obj_str_get_str(args[0]);
    long r = mp_sys3(SYS_GETENV, (long)(uintptr_t)name, 0, 0);
    if (r == 0) {
        if (n_args >= 2) return args[1];
        return mp_const_none;
    }
    const char *v = (const char *)(uintptr_t)r;
    return mp_obj_new_str(v, strlen(v));
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(mod_smolix_getenv_obj, 1, 2, mod_smolix_getenv);

static mp_obj_t mod_smolix_getcwd(void) {
    char buf[512];
    memset(buf, 0, sizeof(buf));
    long r = mp_sys3(SYS_GETCWD, (long)(uintptr_t)buf, sizeof(buf), 0);
    if (r < 0) mp_raise_OSError((int)-r);
    return mp_obj_new_str(buf, strlen(buf));
}
static MP_DEFINE_CONST_FUN_OBJ_0(mod_smolix_getcwd_obj, mod_smolix_getcwd);

static mp_obj_t mod_smolix_sleep(mp_obj_t ms_in) {
    long ms = mp_obj_get_int(ms_in);
    if (ms < 0) ms = 0;
    mp_sys3(SYS_SLEEP, ms, 0, 0);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(mod_smolix_sleep_obj, mod_smolix_sleep);

static mp_obj_t mod_smolix_pollkey(void) {
    return mp_obj_new_int((mp_int_t)mp_sys3(SYS_POLLKEY, 0, 0, 0));
}
static MP_DEFINE_CONST_FUN_OBJ_0(mod_smolix_pollkey_obj, mod_smolix_pollkey);


/* ── HTTP/HTTPS client helper (kernel TLS + TCP) ─────────────────── */
static mp_obj_t mod_smolix_http_request(size_t n_args, const mp_obj_t *args) {
    typedef struct {
        char url[768];
        char method[16];
        char body[1024];
        char content_type[64];
        int body_len;
        int status;
        uint64_t hdr_out;
        int hdr_max;
        int _pad;
        char req_headers[1024];
    } HttpReq;
    if (n_args < 2 || n_args > 5)
        mp_raise_TypeError(MP_ERROR_TEXT("http_request needs 2 to 5 arguments"));
    const char *method = mp_obj_str_get_str(args[0]);
    const char *url = mp_obj_str_get_str(args[1]);
    size_t mlen = strlen(method), ulen = strlen(url);
    if (mlen == 0 || mlen >= 16) mp_raise_ValueError(MP_ERROR_TEXT("bad method"));
    if (ulen == 0 || ulen >= 768) mp_raise_ValueError(MP_ERROR_TEXT("bad url"));
    HttpReq req;
    memset(&req, 0, sizeof(req));
    memcpy(req.method, method, mlen);
    memcpy(req.url, url, ulen);
    const char *ctype = NULL;
    if (n_args >= 3 && args[2] != mp_const_none) {
        size_t dlen = 0;
        const char *d = mp_obj_str_get_data(args[2], &dlen);
        if (dlen > sizeof(req.body))
            mp_raise_ValueError(MP_ERROR_TEXT("request body exceeds 1024 bytes"));
        memcpy(req.body, d, dlen);
        req.body_len = (int)dlen;
    }
    if (n_args >= 4 && args[3] != mp_const_none) {
        ctype = mp_obj_str_get_str(args[3]);
        if (ctype && strlen(ctype) >= sizeof(req.content_type))
            mp_raise_ValueError(MP_ERROR_TEXT("content type too long"));
        if (ctype) strcpy(req.content_type, ctype);
    }
    (void)ctype;
    if (n_args >= 5 && args[4] != mp_const_none) {
        size_t hlen = 0;
        const char *h = mp_obj_str_get_data(args[4], &hlen);
        if (hlen > sizeof(req.req_headers) - 1)
            mp_raise_ValueError(MP_ERROR_TEXT("request headers too large"));
        memcpy(req.req_headers, h, hlen);
        req.req_headers[hlen] = 0;
    }
    size_t cap = 256 * 1024;
    unsigned char *body = NULL;
    char *hdrs = NULL;
    long rc = -12;
    for (int attempt = 0; attempt < 4; attempt++) {
        if (body) nx_free(body);
        body = (unsigned char *)nx_malloc(cap);
        if (!body) mp_raise_OSError(12);
        if (!hdrs) {
            hdrs = (char *)nx_malloc(4096);
            if (!hdrs) { nx_free(body); mp_raise_OSError(12); }
            hdrs[0] = 0;
        }
        req.status = 0;
        req.hdr_out = (uint64_t)(uintptr_t)hdrs;
        req.hdr_max = 4096;
        hdrs[0] = 0;
        rc = mp_sys3(SYS_HTTP_REQUEST, (long)(uintptr_t)&req,
                     (long)(uintptr_t)body, (long)cap);
        if (rc != -22) break;
        cap *= 2;
    }
    if (rc < 0) {
        int err = (int)-rc;
        nx_free(body);
        nx_free(hdrs);
        mp_raise_OSError(err);
    }
    mp_obj_t items[3];
    items[0] = mp_obj_new_int((mp_int_t)req.status);
    items[1] = mp_obj_new_bytes((const byte *)body, (size_t)rc);
    items[2] = mp_obj_new_str(hdrs, strlen(hdrs));
    nx_free(body);
    nx_free(hdrs);
    return mp_obj_new_tuple(3, items);
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(mod_smolix_http_request_obj, 2, 5, mod_smolix_http_request);

/* ── PCI / GPU / process discovery ──────────────────────────────── */
static mp_obj_t mod_smolix_pci(void) {
    NxPciInfo pci[64];
    memset(pci, 0, sizeof(pci));
    long n = mp_sys3(SYS_PCI_LIST, (long)(uintptr_t)pci, 64, 0);
    if (n < 0) n = 0;
    if (n > 64) n = 64;
    mp_obj_t list = mp_obj_new_list(0, NULL);
    for (long i = 0; i < n; i++) {
        mp_obj_t d = mp_obj_new_dict(0);
        put_uint(d, "bus", pci[i].bus);
        put_uint(d, "dev", pci[i].dev);
        put_uint(d, "func", pci[i].func);
        put_uint(d, "cls", pci[i].cls);
        put_uint(d, "subclass", pci[i].subclass);
        put_uint(d, "progif", pci[i].progif);
        put_uint(d, "vendor", pci[i].vendor);
        put_uint(d, "device", pci[i].device);
        mp_obj_list_append(list, d);
    }
    return list;
}
static MP_DEFINE_CONST_FUN_OBJ_0(mod_smolix_pci_obj, mod_smolix_pci);

static mp_obj_t gpu_info_obj(const NxGpuInfo *g) {
    mp_obj_t d = mp_obj_new_dict(0);
    put_uint(d, "index", g->index);
    put_str_buf(d, "name", g->name);
    put_str_buf(d, "vendor_name", g->vendor_name);
    put_str_buf(d, "driver", g->driver);
    put_str_buf(d, "vram_type", g->vram_type);
    put_uint(d, "vendor", g->vendor);
    put_uint(d, "device", g->device);
    put_uint(d, "bus", g->bus);
    put_uint(d, "dev", g->dev);
    put_uint(d, "func", g->func);
    put_uint(d, "cls", g->cls);
    put_uint(d, "subclass", g->subclass);
    put_uint(d, "progif", g->progif);
    put_bool(d, "integrated", g->integrated);
    put_bool(d, "active", g->active);
    put_uint(d, "vram_bytes", (unsigned long long)g->vram_bytes);
    put_uint(d, "shared_bytes", (unsigned long long)g->shared_bytes);
    put_uint(d, "aperture_bytes", (unsigned long long)g->aperture_bytes);
    put_uint(d, "vram_kb", (unsigned long long)(g->vram_bytes >> 10));
    put_uint(d, "fb_phys", (unsigned long long)g->fb_phys);
    put_uint(d, "fb_size", (unsigned long long)g->fb_size);
    put_uint(d, "fb_width", g->fb_width);
    put_uint(d, "fb_height", g->fb_height);
    put_uint(d, "fb_pitch", g->fb_pitch);
    put_uint(d, "fb_format", g->fb_format);
    mp_obj_t bars = mp_obj_new_list(0, NULL);
    mp_obj_t sizes = mp_obj_new_list(0, NULL);
    for (int i = 0; i < 6; i++) {
        mp_obj_list_append(bars, mp_obj_new_int_from_uint((mp_uint_t)g->bar_base[i]));
        mp_obj_list_append(sizes, mp_obj_new_int_from_uint((mp_uint_t)g->bar_size[i]));
    }
    put_obj(d, "bar_base", bars);
    put_obj(d, "bar_size", sizes);
    return d;
}

static mp_obj_t mod_smolix_gpuinfo(void) {
    NxGpuInfo g[NX_GPU_MAX];
    memset(g, 0, sizeof(g));
    long n = mp_sys3(SYS_GPU_INFO, (long)(uintptr_t)g, NX_GPU_MAX, 0);
    if (n < 0) mp_raise_OSError((int)-n);
    if (n > NX_GPU_MAX) n = NX_GPU_MAX;
    mp_obj_t list = mp_obj_new_list(0, NULL);
    for (long i = 0; i < n; i++) mp_obj_list_append(list, gpu_info_obj(&g[i]));
    return list;
}
static MP_DEFINE_CONST_FUN_OBJ_0(mod_smolix_gpuinfo_obj, mod_smolix_gpuinfo);

static mp_obj_t mod_smolix_proclist(void) {
    NxProcInfo ps[32];
    memset(ps, 0, sizeof(ps));
    long n = mp_sys3(SYS_PROC_LIST, (long)(uintptr_t)ps, 32, 0);
    if (n < 0) n = 0;
    if (n > 32) n = 32;
    mp_obj_t list = mp_obj_new_list(0, NULL);
    for (long i = 0; i < n; i++) {
        mp_obj_t d = mp_obj_new_dict(0);
        put_uint(d, "pid", ps[i].pid);
        put_uint(d, "ppid", ps[i].ppid);
        put_uint(d, "state", ps[i].state);
        put_uint(d, "uid", ps[i].uid);
        put_uint(d, "cpu_ticks", (unsigned long long)ps[i].cpu_ticks);
        put_uint(d, "start_ms", (unsigned long long)ps[i].start_ms);
        ps[i].name[23] = 0; ps[i].username[31] = 0;
        put_str(d, "name", ps[i].name);
        put_str(d, "username", ps[i].username);
        put_uint(d, "rss_bytes", (unsigned long long)ps[i].rss_bytes);
        put_int(d, "level", ps[i].level);
        mp_obj_list_append(list, d);
    }
    return list;
}
static MP_DEFINE_CONST_FUN_OBJ_0(mod_smolix_proclist_obj, mod_smolix_proclist);

/* ── framebuffer helpers ────────────────────────────────────────── */
static int fb_query(uint32_t *w, uint32_t *h, uint32_t *pitch, int *fmt) {
    uint32_t buf[4] = { 0, 0, 0, 0 };
    long r = mp_sys3(SYS_FB_INFO, (long)(uintptr_t)buf, 0, 0);
    if (r != 0) return (int)r;
    if (w) *w = buf[0];
    if (h) *h = buf[1];
    if (pitch) *pitch = buf[2];
    if (fmt) *fmt = (int)buf[3];
    return 0;
}

static mp_obj_t fb_info_dict(void) {
    uint32_t w = 0, h = 0, pitch = 0;
    int fmt = 0;
    long r = fb_query(&w, &h, &pitch, &fmt);
    if (r != 0) mp_raise_OSError((int)-r);
    mp_obj_t d = mp_obj_new_dict(0);
    put_uint(d, "width", w);
    put_uint(d, "height", h);
    put_uint(d, "pitch", pitch);
    put_int(d, "format", fmt);
    put_uint(d, "bpp", 32);
    put_uint(d, "bytes", (unsigned long long)w * h * 4);
    return d;
}

static mp_obj_t fb_setpx_raw(int x, int y, uint32_t rgb) {
    struct { int x, y; uint32_t rgb; } q = { x, y, rgb & 0xFFFFFFu };
    long r = mp_sys3(SYS_FB_SETPX, (long)(uintptr_t)&q, 0, 0);
    if (r != 0) mp_raise_OSError((int)-r);
    return mp_const_none;
}

static mp_obj_t fb_getpx_raw(int x, int y) {
    struct { int x, y; uint32_t rgb; } q = { x, y, 0 };
    long r = mp_sys3(SYS_FB_GETPX, (long)(uintptr_t)&q, 0, 0);
    if (r != 0) mp_raise_OSError((int)-r);
    return mp_obj_new_int_from_uint(q.rgb);
}

static mp_obj_t fb_fill_rect_raw(int x, int y, int w, int h, uint32_t rgb) {
    struct { int x, y, w, h; uint32_t rgb; } q = { x, y, w, h, rgb & 0xFFFFFFu };
    long r = mp_sys3(SYS_FB_FILL_RECT, (long)(uintptr_t)&q, 0, 0);
    if (r != 0) mp_raise_OSError((int)-r);
    return mp_const_none;
}

static mp_obj_t fb_blit_raw(mp_obj_t buf_obj, uint32_t w, uint32_t h) {
    mp_buffer_info_t bi;
    mp_get_buffer_raise(buf_obj, &bi, MP_BUFFER_READ);
    if (w == 0 || h == 0) mp_raise_ValueError(MP_ERROR_TEXT("invalid size"));
    if ((uint64_t)bi.len < (uint64_t)w * h * 4)
        mp_raise_ValueError(MP_ERROR_TEXT("buffer too small"));
    long r = mp_sys3(SYS_FB_BLIT, (long)(uintptr_t)bi.buf, (long)w, (long)h);
    if (r != 0) mp_raise_OSError((int)-r);
    return mp_const_none;
}

static mp_obj_t fb_blit_rect_raw(int x, int y, mp_obj_t buf_obj, uint32_t w, uint32_t h) {
    mp_buffer_info_t bi;
    mp_get_buffer_raise(buf_obj, &bi, MP_BUFFER_READ);
    if (w == 0 || h == 0) mp_raise_ValueError(MP_ERROR_TEXT("invalid size"));
    if ((uint64_t)bi.len < (uint64_t)w * h * 4)
        mp_raise_ValueError(MP_ERROR_TEXT("buffer too small"));
    struct { int x, y; uint32_t w, h; uint64_t src; } q =
        { x, y, w, h, (uint64_t)(uintptr_t)bi.buf };
    long r = mp_sys3(SYS_FB_BLIT_RECT, (long)(uintptr_t)&q, 0, 0);
    if (r != 0) mp_raise_OSError((int)-r);
    return mp_const_none;
}

/* module-level framebuffer functions */
static mp_obj_t mod_fb_info(void) { return fb_info_dict(); }
static MP_DEFINE_CONST_FUN_OBJ_0(mod_fb_info_obj, mod_fb_info);

static mp_obj_t mod_fb_setpx(mp_obj_t x_in, mp_obj_t y_in, mp_obj_t rgb_in) {
    return fb_setpx_raw((int)mp_obj_get_int(x_in), (int)mp_obj_get_int(y_in),
                        (uint32_t)mp_obj_get_int(rgb_in));
}
static MP_DEFINE_CONST_FUN_OBJ_3(mod_fb_setpx_obj, mod_fb_setpx);

static mp_obj_t mod_fb_getpx(mp_obj_t x_in, mp_obj_t y_in) {
    return fb_getpx_raw((int)mp_obj_get_int(x_in), (int)mp_obj_get_int(y_in));
}
static MP_DEFINE_CONST_FUN_OBJ_2(mod_fb_getpx_obj, mod_fb_getpx);

static mp_obj_t mod_fb_fill(mp_obj_t rgb_in) {
    uint32_t w = 0, h = 0;
    if (fb_query(&w, &h, NULL, NULL) != 0) mp_raise_OSError(1);
    return fb_fill_rect_raw(0, 0, (int)w, (int)h, (uint32_t)mp_obj_get_int(rgb_in));
}
static MP_DEFINE_CONST_FUN_OBJ_1(mod_fb_fill_obj, mod_fb_fill);

static mp_obj_t mod_fb_fill_rect(size_t n_args, const mp_obj_t *args) {
    return fb_fill_rect_raw((int)mp_obj_get_int(args[0]), (int)mp_obj_get_int(args[1]),
                            (int)mp_obj_get_int(args[2]), (int)mp_obj_get_int(args[3]),
                            (uint32_t)mp_obj_get_int(args[4]));
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(mod_fb_fill_rect_obj, 5, 5, mod_fb_fill_rect);

static mp_obj_t mod_fb_blit(mp_obj_t buf, mp_obj_t w_in, mp_obj_t h_in) {
    return fb_blit_raw(buf, (uint32_t)mp_obj_get_int(w_in), (uint32_t)mp_obj_get_int(h_in));
}
static MP_DEFINE_CONST_FUN_OBJ_3(mod_fb_blit_obj, mod_fb_blit);

static mp_obj_t mod_fb_blit_rect(size_t n_args, const mp_obj_t *args) {
    return fb_blit_rect_raw((int)mp_obj_get_int(args[0]), (int)mp_obj_get_int(args[1]),
                            args[2], (uint32_t)mp_obj_get_int(args[3]),
                            (uint32_t)mp_obj_get_int(args[4]));
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(mod_fb_blit_rect_obj, 5, 5, mod_fb_blit_rect);

/* Framebuffer object (`smolix.fb`) */
typedef struct { mp_obj_base_t base; } mp_obj_smolix_fb_t;
static mp_obj_t fb_obj_info(mp_obj_t self_in) {
    (void)self_in;
    return fb_info_dict();
}
static MP_DEFINE_CONST_FUN_OBJ_1(fb_obj_info_obj, fb_obj_info);

static mp_obj_t fb_obj_setpixel(size_t n_args, const mp_obj_t *args) {
    (void)n_args;
    return fb_setpx_raw((int)mp_obj_get_int(args[1]), (int)mp_obj_get_int(args[2]),
                        (uint32_t)mp_obj_get_int(args[3]));
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(fb_obj_setpixel_obj, 4, 4, fb_obj_setpixel);

static mp_obj_t fb_obj_getpixel(mp_obj_t self_in, mp_obj_t x, mp_obj_t y) {
    (void)self_in;
    return fb_getpx_raw((int)mp_obj_get_int(x), (int)mp_obj_get_int(y));
}
static MP_DEFINE_CONST_FUN_OBJ_3(fb_obj_getpixel_obj, fb_obj_getpixel);

static mp_obj_t fb_obj_fill(mp_obj_t self_in, mp_obj_t rgb) {
    (void)self_in;
    return mod_fb_fill(rgb);
}
static MP_DEFINE_CONST_FUN_OBJ_2(fb_obj_fill_obj, fb_obj_fill);

static mp_obj_t fb_obj_fillrect(size_t n_args, const mp_obj_t *args) {
    (void)args[0];
    return fb_fill_rect_raw((int)mp_obj_get_int(args[1]), (int)mp_obj_get_int(args[2]),
                            (int)mp_obj_get_int(args[3]), (int)mp_obj_get_int(args[4]),
                            (uint32_t)mp_obj_get_int(args[5]));
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(fb_obj_fillrect_obj, 6, 6, fb_obj_fillrect);

static mp_obj_t fb_obj_blit(size_t n_args, const mp_obj_t *args) {
    (void)n_args;
    return fb_blit_raw(args[1], (uint32_t)mp_obj_get_int(args[2]),
                       (uint32_t)mp_obj_get_int(args[3]));
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(fb_obj_blit_obj, 4, 4, fb_obj_blit);

static mp_obj_t fb_obj_blitrect(size_t n_args, const mp_obj_t *args) {
    (void)args[0];
    return fb_blit_rect_raw((int)mp_obj_get_int(args[1]), (int)mp_obj_get_int(args[2]),
                            args[3], (uint32_t)mp_obj_get_int(args[4]),
                            (uint32_t)mp_obj_get_int(args[5]));
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(fb_obj_blitrect_obj, 6, 6, fb_obj_blitrect);

static const mp_rom_map_elem_t fb_locals_table[] = {
    { MP_ROM_QSTR(MP_QSTR_info), MP_ROM_PTR(&fb_obj_info_obj) },
    { MP_ROM_QSTR(MP_QSTR_set_pixel), MP_ROM_PTR(&fb_obj_setpixel_obj) },
    { MP_ROM_QSTR(MP_QSTR_get_pixel), MP_ROM_PTR(&fb_obj_getpixel_obj) },
    { MP_ROM_QSTR(MP_QSTR_fill), MP_ROM_PTR(&fb_obj_fill_obj) },
    { MP_ROM_QSTR(MP_QSTR_fill_rect), MP_ROM_PTR(&fb_obj_fillrect_obj) },
    { MP_ROM_QSTR(MP_QSTR_blit), MP_ROM_PTR(&fb_obj_blit_obj) },
    { MP_ROM_QSTR(MP_QSTR_blit_rect), MP_ROM_PTR(&fb_obj_blitrect_obj) },
};
static MP_DEFINE_CONST_DICT(fb_locals_dict, fb_locals_table);

MP_DEFINE_CONST_OBJ_TYPE(
    mp_type_smolix_fb,
    MP_QSTR_Framebuffer,
    MP_TYPE_FLAG_NONE,
    locals_dict, &fb_locals_dict
    );

static mp_obj_smolix_fb_t smolix_fb_obj = {
    .base = { &mp_type_smolix_fb },
};

/* ── terminal, mouse, misc ──────────────────────────────────────── */
static mp_obj_t mod_smolix_term_rows(void) {
    return mp_obj_new_int((mp_int_t)mp_sys3(SYS_TERM_ROWS, 0, 0, 0));
}
static MP_DEFINE_CONST_FUN_OBJ_0(mod_smolix_term_rows_obj, mod_smolix_term_rows);

static mp_obj_t mod_smolix_term_cols(void) {
    return mp_obj_new_int((mp_int_t)mp_sys3(SYS_TERM_COLS, 0, 0, 0));
}
static MP_DEFINE_CONST_FUN_OBJ_0(mod_smolix_term_cols_obj, mod_smolix_term_cols);

static mp_obj_t mod_smolix_term_clear(void) {
    mp_sys3(SYS_TERM_CLEAR, 0, 0, 0);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_0(mod_smolix_term_clear_obj, mod_smolix_term_clear);

static mp_obj_t mod_smolix_term_setfg(mp_obj_t c) {
    mp_sys3(SYS_TERM_SETFG, mp_obj_get_int(c) & 0xFFFFFF, 0, 0);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(mod_smolix_term_setfg_obj, mod_smolix_term_setfg);

static mp_obj_t mod_smolix_term_setbg(mp_obj_t c) {
    mp_sys3(SYS_TERM_SETBG, mp_obj_get_int(c) & 0xFFFFFF, 0, 0);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(mod_smolix_term_setbg_obj, mod_smolix_term_setbg);

static mp_obj_t mod_smolix_mouse_get(void) {
    struct { int x, y, buttons; } q = { 0, 0, 0 };
    long r = mp_sys3(SYS_MOUSE_GET, (long)(uintptr_t)&q, 0, 0);
    if (r != 0) mp_raise_OSError(19);
    mp_obj_t d = mp_obj_new_dict(0);
    put_int(d, "x", q.x);
    put_int(d, "y", q.y);
    put_int(d, "buttons", q.buttons);
    return d;
}
static MP_DEFINE_CONST_FUN_OBJ_0(mod_smolix_mouse_get_obj, mod_smolix_mouse_get);

static mp_obj_t mod_smolix_mouse_show(void) {
    mp_sys3(SYS_MOUSE_CTL, 0, 0, 0);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_0(mod_smolix_mouse_show_obj, mod_smolix_mouse_show);

static mp_obj_t mod_smolix_mouse_hide(void) {
    mp_sys3(SYS_MOUSE_CTL, 1, 0, 0);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_0(mod_smolix_mouse_hide_obj, mod_smolix_mouse_hide);

static mp_obj_t mod_smolix_mouse_warp(mp_obj_t x, mp_obj_t y) {
    mp_sys3(SYS_MOUSE_CTL, 3, mp_obj_get_int(x), mp_obj_get_int(y));
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_2(mod_smolix_mouse_warp_obj, mod_smolix_mouse_warp);

/* ── nx_vk helpers ──────────────────────────────────────────────── */
static mp_obj_t mod_smolix_vk_devices(void) { return mod_smolix_gpuinfo(); }
static MP_DEFINE_CONST_FUN_OBJ_0(mod_smolix_vk_devices_obj, mod_smolix_vk_devices);

static mp_obj_t mod_smolix_vk_selftest(void) {
    if (nx_vk_init() != 0) return mp_const_false;
    NxVkDevice *dev = nx_vk_device_create(0);
    if (!dev) return mp_const_false;
    NxVkQueue *q = nx_vk_device_queue(dev);
    NxVkImage *img = nx_vk_image_create(dev, 32, 32, NX_VK_FORMAT_R8G8B8A8_UNORM);
    NxVkBuffer *buf = nx_vk_buffer_create(dev, 32 * 32 * 4, NX_VK_BUFFER_USAGE_HOST);
    NxVkCommandBuffer *cmd = nx_vk_cmd_create(dev);
    int ok = 0;
    if (q && img && buf && cmd) {
        NxVkVertex tri[3] = {
            { -0.5f, -0.5f, 0.0f, 0xFFFF0000u },
            {  0.5f, -0.5f, 0.0f, 0xFFFF0000u },
            {  0.0f,  0.5f, 0.0f, 0xFFFF0000u },
        };
        int rc = nx_vk_cmd_begin(cmd);
        if (!rc) rc = nx_vk_cmd_clear_image(cmd, img, 0xFF0000FFu);
        if (!rc) rc = nx_vk_cmd_draw_triangles(cmd, img, tri, 3);
        if (!rc) rc = nx_vk_cmd_copy_image_to_buffer(cmd, img, buf);
        if (!rc) rc = nx_vk_cmd_end(cmd);
        if (!rc) rc = nx_vk_queue_submit(q, cmd);
        if (!rc) {
            uint32_t px[32 * 32];
            if (nx_vk_buffer_read(buf, px, sizeof(px), 0) == 0)
                ok = (px[16 * 32 + 16] == 0xFF0000u) && (px[0] == 0x0000FFu);
        }
    }
    if (cmd) nx_vk_cmd_destroy(cmd);
    if (buf) nx_vk_buffer_destroy(buf);
    if (img) nx_vk_image_destroy(img);
    nx_vk_device_destroy(dev);
    nx_vk_shutdown();
    return mp_obj_new_bool(ok);
}
static MP_DEFINE_CONST_FUN_OBJ_0(mod_smolix_vk_selftest_obj, mod_smolix_vk_selftest);

/* ── module table ───────────────────────────────────────────────── */
static const mp_rom_map_elem_t mp_module_smolix_globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR_smolix) },
    { MP_ROM_QSTR(MP_QSTR_info), MP_ROM_PTR(&mod_smolix_info_obj) },
    { MP_ROM_QSTR(MP_QSTR_sysinfo), MP_ROM_PTR(&mod_smolix_sysinfo_obj) },
    { MP_ROM_QSTR(MP_QSTR_cpuinfo), MP_ROM_PTR(&mod_smolix_cpuinfo_obj) },
    { MP_ROM_QSTR(MP_QSTR_gpuinfo), MP_ROM_PTR(&mod_smolix_gpuinfo_obj) },
    { MP_ROM_QSTR(MP_QSTR_pci), MP_ROM_PTR(&mod_smolix_pci_obj) },
    { MP_ROM_QSTR(MP_QSTR_proclist), MP_ROM_PTR(&mod_smolix_proclist_obj) },
    { MP_ROM_QSTR(MP_QSTR_time), MP_ROM_PTR(&mod_smolix_time_obj) },
    { MP_ROM_QSTR(MP_QSTR_getenv), MP_ROM_PTR(&mod_smolix_getenv_obj) },
    { MP_ROM_QSTR(MP_QSTR_getcwd), MP_ROM_PTR(&mod_smolix_getcwd_obj) },
    { MP_ROM_QSTR(MP_QSTR_sleep), MP_ROM_PTR(&mod_smolix_sleep_obj) },
    { MP_ROM_QSTR(MP_QSTR_http_request), MP_ROM_PTR(&mod_smolix_http_request_obj) },
    { MP_ROM_QSTR(MP_QSTR_pollkey), MP_ROM_PTR(&mod_smolix_pollkey_obj) },

    { MP_ROM_QSTR(MP_QSTR_fb), MP_ROM_PTR(&smolix_fb_obj) },
    { MP_ROM_QSTR(MP_QSTR_Framebuffer), MP_ROM_PTR(&mp_type_smolix_fb) },
    { MP_ROM_QSTR(MP_QSTR_fb_info), MP_ROM_PTR(&mod_fb_info_obj) },
    { MP_ROM_QSTR(MP_QSTR_fb_set_pixel), MP_ROM_PTR(&mod_fb_setpx_obj) },
    { MP_ROM_QSTR(MP_QSTR_fb_get_pixel), MP_ROM_PTR(&mod_fb_getpx_obj) },
    { MP_ROM_QSTR(MP_QSTR_fb_fill), MP_ROM_PTR(&mod_fb_fill_obj) },
    { MP_ROM_QSTR(MP_QSTR_fb_fill_rect), MP_ROM_PTR(&mod_fb_fill_rect_obj) },
    { MP_ROM_QSTR(MP_QSTR_fb_blit), MP_ROM_PTR(&mod_fb_blit_obj) },
    { MP_ROM_QSTR(MP_QSTR_fb_blit_rect), MP_ROM_PTR(&mod_fb_blit_rect_obj) },

    { MP_ROM_QSTR(MP_QSTR_term_rows), MP_ROM_PTR(&mod_smolix_term_rows_obj) },
    { MP_ROM_QSTR(MP_QSTR_term_cols), MP_ROM_PTR(&mod_smolix_term_cols_obj) },
    { MP_ROM_QSTR(MP_QSTR_term_clear), MP_ROM_PTR(&mod_smolix_term_clear_obj) },
    { MP_ROM_QSTR(MP_QSTR_term_set_fg), MP_ROM_PTR(&mod_smolix_term_setfg_obj) },
    { MP_ROM_QSTR(MP_QSTR_term_set_bg), MP_ROM_PTR(&mod_smolix_term_setbg_obj) },
    { MP_ROM_QSTR(MP_QSTR_mouse_get), MP_ROM_PTR(&mod_smolix_mouse_get_obj) },
    { MP_ROM_QSTR(MP_QSTR_mouse_show), MP_ROM_PTR(&mod_smolix_mouse_show_obj) },
    { MP_ROM_QSTR(MP_QSTR_mouse_hide), MP_ROM_PTR(&mod_smolix_mouse_hide_obj) },
    { MP_ROM_QSTR(MP_QSTR_mouse_warp), MP_ROM_PTR(&mod_smolix_mouse_warp_obj) },

    { MP_ROM_QSTR(MP_QSTR_vk_devices), MP_ROM_PTR(&mod_smolix_vk_devices_obj) },
    { MP_ROM_QSTR(MP_QSTR_vk_selftest), MP_ROM_PTR(&mod_smolix_vk_selftest_obj) },
};
static MP_DEFINE_CONST_DICT(mp_module_smolix_globals, mp_module_smolix_globals_table);

const mp_obj_module_t mp_module_smolix = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&mp_module_smolix_globals,
};

MP_REGISTER_MODULE(MP_QSTR_smolix, mp_module_smolix);
