/*
 * libsmolix — Smolix Standard Library
 * libsmolix/include/smolix/libc.h
 *
 * This is the primary header for user-space programs compiled
 * for Smolix.  It wraps the kernel syscall ABI into a clean C API.
 *
 * Programs link against libsmolix.a (static) or libsmolix.so (shared).
 *
 * Compile with:
 *   gcc -Ilibsmolix/include -lsmolix myprog.c -o myprog
 */

#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ─────────────────────────────────────────────────────────────
   MATH
   ───────────────────────────────────────────────────────────── */

int64_t  nx_abs(int64_t x);
double   nx_sqrt(double x);
double   nx_pow(double base, double exp);
double   nx_sin(double x);
double   nx_cos(double x);
double   nx_log(double x);
double   nx_log2(double x);
double   nx_floor(double x);
double   nx_ceil(double x);
int64_t  nx_min(int64_t a, int64_t b);
int64_t  nx_max(int64_t a, int64_t b);
uint64_t nx_rand(void);
void     nx_srand(uint64_t seed);

/* ─────────────────────────────────────────────────────────────
   MEMORY
   ───────────────────────────────────────────────────────────── */

void  *nx_malloc(size_t size);
void  *nx_calloc(size_t n, size_t size);
void  *nx_realloc(void *ptr, size_t new_size);
void   nx_free(void *ptr);
void  *nx_memcpy(void *dst, const void *src, size_t n);
void  *nx_memset(void *dst, int val, size_t n);
int    nx_memcmp(const void *a, const void *b, size_t n);

/* ─────────────────────────────────────────────────────────────
   STRING
   ───────────────────────────────────────────────────────────── */

size_t  nx_strlen(const char *s);
char   *nx_strcpy(char *dst, const char *src);
char   *nx_strncpy(char *dst, const char *src, size_t n);
char   *nx_strcat(char *dst, const char *src);
int     nx_strcmp(const char *a, const char *b);
int     nx_strncmp(const char *a, const char *b, size_t n);
char   *nx_strchr(const char *s, int c);
char   *nx_strstr(const char *hay, const char *needle);
char   *nx_strtok(char *s, const char *delim);
long    nx_strtol(const char *s, char **end, int base);
double  nx_strtod(const char *s, char **end);
double  nx_atof(const char *s);

int     nx_sprintf(char *buf, const char *fmt, ...);
int     nx_snprintf(char *buf, size_t n, const char *fmt, ...);
int     nx_vsprintf(char *buf, const char *fmt, va_list ap);

/* ─────────────────────────────────────────────────────────────
   I/O  (writes to stdout / current terminal)
   ───────────────────────────────────────────────────────────── */

int   nx_putchar(int c);
int   nx_puts(const char *s);
int   nx_printf(const char *fmt, ...);
int   nx_getchar(void);
int   nx_pollkey(void);   /* non-blocking: key byte (0-255) or -1 if no key */
char *nx_gets(char *buf, int n);       /* reads one line */

/*
 * Output with color:
 *   nx_cprintf(fg, bg, fmt, ...)
 *   Colors are 0xRRGGBB (0 = no change / transparent).
 */
int   nx_cprintf(uint32_t fg, uint32_t bg, const char *fmt, ...);

/* Convenience: make a packed color */
static inline uint32_t nx_color(uint8_t r, uint8_t g, uint8_t b) {
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
}

/* ─────────────────────────────────────────────────────────────
   FILE SYSTEM
   ───────────────────────────────────────────────────────────── */

#define NX_O_RDONLY  0x01
#define NX_O_WRONLY  0x02
#define NX_O_RDWR    0x03
#define NX_O_CREATE  0x04
#define NX_O_APPEND  0x08
#define NX_O_TRUNC   0x10

typedef struct {
    uint64_t size;
    uint32_t flags;       /* NX_FS_DIR, NX_FS_EXEC, etc. */
    uint64_t ctime;
    uint64_t mtime;
} NxFileInfo;

#define NX_FS_DIR   0x01
#define NX_FS_EXEC  0x02

int      nx_open(const char *path, int flags);
int      nx_close(int fd);
int64_t  nx_read(int fd, void *buf, size_t n);
int64_t  nx_write(int fd, const void *buf, size_t n);
int64_t  nx_seek(int fd, int64_t offset, int whence);
int      nx_stat(const char *path, NxFileInfo *info);
int      nx_mkdir(const char *path);
int      nx_unlink(const char *path);
int      nx_rename(const char *src, const char *dst);

typedef void *NxDir;
NxDir    nx_opendir(const char *path);
int      nx_readdir(NxDir dir, char *name_out, NxFileInfo *info_out);
void     nx_closedir(NxDir dir);

/* ─────────────────────────────────────────────────────────────
   PROCESS
   ───────────────────────────────────────────────────────────── */

typedef int32_t nx_pid_t;

nx_pid_t nx_getpid(void);
nx_pid_t nx_getppid(void);
uint32_t nx_getuid(void);
nx_pid_t nx_fork(void);
int      nx_exec(const char *path, const char **argv, const char **envp);
void     nx_exit(int code) __attribute__((noreturn));
nx_pid_t nx_wait(int *status_out);
int      nx_kill(nx_pid_t pid, int signal);
void     nx_sleep(uint32_t ms);
char    *nx_getenv(const char *name);
int      nx_setenv(const char *name, const char *value);
char    *nx_getcwd(char *buf, size_t n);
int      nx_chdir(const char *path);

/* Process / system introspection */
#define NX_TASK_FREE    0
#define NX_TASK_READY   1
#define NX_TASK_RUNNING 2
#define NX_TASK_BLOCKED 3
#define NX_TASK_DEAD    4

typedef struct {
    uint32_t pid;
    uint32_t ppid;
    uint32_t state;      /* NX_TASK_* */
    uint32_t uid;
    uint64_t cpu_ticks;  /* 100 Hz scheduler ticks consumed */
    uint64_t start_ms;   /* uptime at task creation */
    char     name[24];
    uint64_t rss_bytes;  /* resident user pages (bytes) */
    char     username[32];
    int32_t  level;      /* 0-4, lower = more privileged; -1 for kernel tasks */
    int32_t  _pad;
} NxProcInfo;

typedef struct {
    uint64_t total_mem;
    uint64_t free_mem;
    uint64_t heap_total;
    uint64_t uptime_ms;
    uint32_t task_count;
    uint32_t max_tasks;
} NxSysInfo;

int nx_proc_list(NxProcInfo *out, int max_count);  /* returns count */
int nx_sysinfo(NxSysInfo *out);                    /* 0 on success */
typedef struct {
    char vendor[13];
    char brand[49];
    uint32_t family, model, stepping, cpu_count;
} NxCpuInfo;
int nx_cpu_info(NxCpuInfo *out);
typedef struct {
    uint8_t bus, dev, func, cls, subclass, progif;
    uint16_t vendor, device;
} NxPciInfo;
int nx_pci_list(NxPciInfo *out, int max_count);

/* GPU / display adapters (PCI class 0x03 + UEFI framebuffer) */
#define NX_GPU_MAX 8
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
} NxGpuInfo;
int nx_gpu_info(NxGpuInfo *out, int max_count);
typedef struct {
    int present, controller, slave;
    uint64_t sector_count;
    char model[41];
    uint64_t total_bytes, used_bytes, avail_bytes;
    int is_root;
} NxDiskInfo;
int nx_disk_list(NxDiskInfo *out, int max_count);
int nx_term_set_persistent(uint32_t fg, uint32_t bg);
int nx_term_restore(void);

/* systemd-style service manager */
#define NX_SVC_INACTIVE 0
#define NX_SVC_ACTIVE   1
#define NX_SVC_FAILED   2

typedef struct {
    char     name[32];
    char     exec[96];
    int32_t  pid;
    uint32_t state;      /* NX_SVC_* */
    uint32_t enabled;
    uint32_t restart;    /* 1 = Restart=always */
    uint32_t restarts;
    uint64_t since_ms;   /* uptime when last started */
} NxSvcInfo;

int nx_svc_list(NxSvcInfo *out, int max_count);    /* returns count */
int nx_svc_status(const char *name, NxSvcInfo *out);
int nx_svc_start(const char *name);
int nx_svc_stop(const char *name);
int nx_svc_enable(const char *name, int enabled);
int nx_svc_reload(void);
int nx_svc_add(const char *name, const char *exec, int flags); /* flags: 1=restart, 2=enabled */
int nx_svc_remove(const char *name);
int nx_svc_restart(const char *name);

typedef struct {
    int present;
    uint32_t my_ip;
    uint32_t dns_ip;
    uint8_t mac[6];
} NxNetInfo;
int nx_net_info(NxNetInfo *out);
int nx_fetch_url(const char *url, char *buf, size_t max); /* returns body len or -errno */
typedef struct {
    char url[768];
    char method[16];
    char body[1024];
    char content_type[64];
    int  body_len;
    int  status;         /* filled in by kernel */
    char *headers;       /* optional raw response header buffer */
    int  headers_max;
    int  _reserved;
    char req_headers[1024]; /* optional extra request header lines (CRLF) */
} NxHttpRequest;
int nx_http_request(NxHttpRequest *req, char *out, size_t max); /* returns body len or -errno */
int nx_pkg_cmd(const char *args);
int nx_recv_file(const char *name, uint32_t size);

/* ─────────────────────────────────────────────────────────────
   NETWORK
   ───────────────────────────────────────────────────────────── */

typedef int nx_sock_t;

#define NX_AF_INET  1
#define NX_SOCK_TCP 1
#define NX_SOCK_UDP 2

nx_sock_t nx_socket(int family, int type);
int       nx_connect(nx_sock_t s, uint32_t ip, uint16_t port);
int       nx_bind(nx_sock_t s, uint32_t ip, uint16_t port);
int       nx_listen(nx_sock_t s, int backlog);
nx_sock_t nx_accept(nx_sock_t s, uint32_t *client_ip, uint16_t *client_port);
int64_t   nx_send(nx_sock_t s, const void *buf, size_t n);
int64_t   nx_recv(nx_sock_t s, void *buf, size_t n);
int64_t   nx_recv_timeout(nx_sock_t s, void *buf, size_t n);
void      nx_closesock(nx_sock_t s);
int nx_tty_alloc(void);
int nx_tty_inject(int tty_id, const void *buf, size_t n);
int nx_tty_drain(int tty_id, void *buf, size_t max);
int nx_spawn_pty(const char *path, int tty_id);
int nx_spawn_pty_user(const char *path, int tty_id, const char *username);
int nx_wait_poll(void);
uint32_t  nx_resolve(const char *hostname);  /* DNS lookup */
int       nx_ping(uint32_t ip);              /* returns ms or -1 */

/* ─────────────────────────────────────────────────────────────
   TERMINAL / COLOR
   ───────────────────────────────────────────────────────────── */

void  nx_term_set_fg(uint32_t color);   /* 0xRRGGBB           */
void  nx_term_set_bg(uint32_t color);
void  nx_term_reset_color(void);
void  nx_term_clear(void);
void  nx_term_move(int row, int col);
int   nx_term_rows(void);
int   nx_term_cols(void);
/* Framebuffer: returns 0 on success and fills w/h/pitch/fmt (fmt: 0=RGB, 1=BGR). */
int   nx_fb_info(uint32_t *w, uint32_t *h, uint32_t *pitch, int *fmt);
/* Blit a 0xRRGGBB buffer (width x height) scaled to the whole screen. */
int   nx_fb_blit(const uint32_t *pixels, uint32_t width, uint32_t height);
/* Fill an axis-aligned rectangle with 0x00RRGGBB (clipped to screen). */
int   nx_fb_fill_rect(int x, int y, int w, int h, uint32_t rgb);
int   nx_fb_blit_rect(int x, int y, const uint32_t *pixels, uint32_t width, uint32_t height);
int   nx_fb_set_pixel(int x, int y, uint32_t rgb);
int   nx_fb_get_pixel(int x, int y, uint32_t *rgb);
/* Mouse control */
void  nx_mouse_show(void);
void  nx_mouse_hide(void);
int   nx_mouse_toggle(void); /* returns new state: 1=visible, 0=hidden */
void  nx_mouse_warp(int x, int y);
void  nx_mouse_lock(void);
void  nx_mouse_unlock(void);
int   nx_mouse_get(int *x, int *y, int *buttons); /* 0 ok, -1 if unavailable */
void  nx_mouse_clear_selection(void);

/* Password input (disables echo) */
int   nx_term_read_password(char *buf, int max);

/* ─────────────────────────────────────────────────────────────
   TIME
   ───────────────────────────────────────────────────────────── */

typedef struct {
    uint16_t year;
    uint8_t  month, day;
    uint8_t  hour, minute, second;
} NxTime;

uint64_t nx_uptime_ms(void);
void     nx_gettime(NxTime *t);

void     nx_reboot(void);
void     nx_poweroff(void);

/* ─────────────────────────────────────────────────────────────
   PACKAGE / LIBRARY LOADING
   ───────────────────────────────────────────────────────────── */

void *nx_dlopen(const char *path);
void *nx_dlsym(void *handle, const char *symbol);
void  nx_dlclose(void *handle);

#ifdef __cplusplus
}
#endif
