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

int64_t  abs(int64_t x);
double   sqrt(double x);
double   pow(double base, double exp);
double   sin(double x);
double   cos(double x);
double   log(double x);
double   log2(double x);
double   floor(double x);
double   ceil(double x);
int64_t  min(int64_t a, int64_t b);
int64_t  max(int64_t a, int64_t b);
uint64_t rand(void);
void     srand(uint64_t seed);

/* ─────────────────────────────────────────────────────────────
   MEMORY
   ───────────────────────────────────────────────────────────── */

void  *malloc(size_t size);
void  *calloc(size_t n, size_t size);
void  *realloc(void *ptr, size_t new_size);
void   free(void *ptr);
void  *memcpy(void *dst, const void *src, size_t n);
void  *memset(void *dst, int val, size_t n);
int    memcmp(const void *a, const void *b, size_t n);

/* ─────────────────────────────────────────────────────────────
   STRING
   ───────────────────────────────────────────────────────────── */

size_t  strlen(const char *s);
char   *strcpy(char *dst, const char *src);
char   *strncpy(char *dst, const char *src, size_t n);
char   *strcat(char *dst, const char *src);
int     strcmp(const char *a, const char *b);
int     strncmp(const char *a, const char *b, size_t n);
char   *strchr(const char *s, int c);
char   *strstr(const char *hay, const char *needle);
char   *strtok(char *s, const char *delim);
long    strtol(const char *s, char **end, int base);
double  strtod(const char *s, char **end);
double  atof(const char *s);

int     sprintf(char *buf, const char *fmt, ...);
int     snprintf(char *buf, size_t n, const char *fmt, ...);
int     vsprintf(char *buf, const char *fmt, va_list ap);

/* ─────────────────────────────────────────────────────────────
   I/O  (writes to stdout / current terminal)
   ───────────────────────────────────────────────────────────── */

int   putchar(int c);
int   puts(const char *s);
int   printf(const char *fmt, ...);
int   getchar(void);
int   pollkey(void);   /* non-blocking: key byte (0-255) or -1 if no key */
char *read_line(char *buf, int n);       /* reads one line */

/*
 * Output with color:
 *   cprintf(fg, bg, fmt, ...)
 *   Colors are 0xRRGGBB (0 = no change / transparent).
 */
int   cprintf(uint32_t fg, uint32_t bg, const char *fmt, ...);

/* Convenience: make a packed color */
static inline uint32_t color(uint8_t r, uint8_t g, uint8_t b) {
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
}

/* ─────────────────────────────────────────────────────────────
   FILE SYSTEM
   ───────────────────────────────────────────────────────────── */

#define O_RDONLY  0
#define O_WRONLY  1
#define O_RDWR    2
#define O_CREAT   0100
#define O_APPEND  02000
#define O_TRUNC   01000

typedef struct {
    uint64_t size;
    uint32_t flags;       /* FS_DIR, FS_EXEC, etc. */
    uint64_t ctime;
    uint64_t mtime;
} FileInfo;

#define FS_DIR   0x01
#define FS_EXEC  0x02

int      open(const char *path, int flags);
int      close(int fd);
int64_t  read(int fd, void *buf, size_t n);
int64_t  write(int fd, const void *buf, size_t n);
int64_t  seek(int fd, int64_t offset, int whence);
int      file_stat(const char *path, FileInfo *info);
int      mkdir(const char *path, ...);
int      unlink(const char *path);
int      rename(const char *src, const char *dst);

typedef void *Dir;
Dir    opendir(const char *path);
int      dir_read(Dir dir, char *name_out, FileInfo *info_out);
void     closedir(Dir dir);

/* ─────────────────────────────────────────────────────────────
   PROCESS
   ───────────────────────────────────────────────────────────── */

typedef int32_t pid_t;

pid_t getpid(void);
pid_t getppid(void);
uint32_t getuid(void);
pid_t fork(void);
int      exec(const char *path, const char **argv, const char **envp);
void     exit(int code) __attribute__((noreturn));
pid_t wait(int *status_out);
int      kill(pid_t pid, int signal);
void     sleep_ms(uint32_t ms);
char    *getenv(const char *name);
int      setenv(const char *name, const char *value);
char    *getcwd(char *buf, size_t n);
int      chdir(const char *path);

/* Process / system introspection */
#define TASK_FREE    0
#define TASK_READY   1
#define TASK_RUNNING 2
#define TASK_BLOCKED 3
#define TASK_DEAD    4

typedef struct {
    uint32_t pid;
    uint32_t ppid;
    uint32_t state;      /* TASK_* */
    uint32_t uid;
    uint64_t cpu_ticks;  /* 100 Hz scheduler ticks consumed */
    uint64_t start_ms;   /* uptime at task creation */
    char     name[24];
    uint64_t rss_bytes;  /* resident user pages (bytes) */
    char     username[32];
    int32_t  level;      /* 0-4, lower = more privileged; -1 for kernel tasks */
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

int proc_list(ProcInfo *out, int max_count);  /* returns count */
int sysinfo(SysInfo *out);                    /* 0 on success */
typedef struct {
    char vendor[13];
    char brand[49];
    uint32_t family, model, stepping, cpu_count;
} CpuInfo;
int cpu_info(CpuInfo *out);
typedef struct {
    uint8_t bus, dev, func, cls, subclass, progif;
    uint16_t vendor, device;
} PciInfo;
int pci_list(PciInfo *out, int max_count);

/* GPU / display adapters (PCI class 0x03 + UEFI framebuffer) */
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
int gpu_info(GpuInfo *out, int max_count);
typedef struct {
    uint32_t index;
    uint16_t vendor;
    uint16_t device;
    uint8_t  bus, dev, func;
    uint8_t  cls, subclass, progif;
    uint8_t  type; /* 0=unknown, 1=HDA, 2=AC97, 3=other PCI audio, 4=ISA SB16 */
    uint8_t  _pad[2];
    uint32_t reserved;
    char     name[64];
    char     driver[32];
} AudioInfo;
int audio_info(AudioInfo *out, int max_count);
/* Default audio device identifiers. */
#define AUDIO_DEFAULT_PC_SPEAKER 0
#define AUDIO_DEFAULT_HDA        1
#define AUDIO_DEFAULT_SB16       2
/* Returns the current default (AUDIO_DEFAULT_*), or -1 on error. */
int audio_default_get(void);
/* Sets the default. Returns 0 on success, -1 if unknown or absent. */
int audio_default_set(int dev);
int beep(uint32_t freq, uint32_t duration_ms);
/* Play raw 16-bit signed little-endian PCM. Returns 0 on success,
 * -1 if no HDA codec, -2 on unsupported rate/channels. */
int play_pcm(const void *data, uint32_t len, uint32_t rate, int channels);
typedef struct {
    int present, controller, slave;
    uint64_t sector_count;
    char model[41];
    uint64_t total_bytes, used_bytes, avail_bytes;
    int is_root;
    char name[24];
    int dev_type; /* 0=ATA, 1=NVMe, 2=USB */
} DiskInfo;
int disk_list(DiskInfo *out, int max_count);
int term_set_persistent(uint32_t fg, uint32_t bg);
int term_restore(void);

/* systemd-style service manager */
#define SVC_INACTIVE 0
#define SVC_ACTIVE   1
#define SVC_FAILED   2

typedef struct {
    char     name[32];
    char     exec[96];
    int32_t  pid;
    uint32_t state;      /* SVC_* */
    uint32_t enabled;
    uint32_t restart;    /* 1 = Restart=always */
    uint32_t restarts;
    uint64_t since_ms;   /* uptime when last started */
} SvcInfo;

int svc_list(SvcInfo *out, int max_count);    /* returns count */
int svc_status(const char *name, SvcInfo *out);
int svc_start(const char *name);
int svc_stop(const char *name);
int svc_enable(const char *name, int enabled);
int svc_reload(void);
int svc_add(const char *name, const char *exec, int flags); /* flags: 1=restart, 2=enabled */
int svc_remove(const char *name);
int svc_restart(const char *name);

typedef struct {
    int present;
    uint32_t my_ip;
    uint32_t dns_ip;
    uint8_t mac[6];
} NetInfo;
int net_info(NetInfo *out);
int fetch_url(const char *url, char *buf, size_t max); /* returns body len or -errno */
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
} HttpRequest;
int http_request(HttpRequest *req, char *out, size_t max); /* returns body len or -errno */
int pkg_cmd(const char *args);
int recv_file(const char *name, uint32_t size);

/* ─────────────────────────────────────────────────────────────
   NETWORK
   ───────────────────────────────────────────────────────────── */

typedef int sock_t;

#define AF_INET  2
#define SOCK_TCP 1
#define SOCK_UDP 2

sock_t socket(int family, int type);
int       connect(sock_t s, uint32_t ip, uint16_t port);
int       bind(sock_t s, uint32_t ip, uint16_t port);
int       listen(sock_t s, int backlog);
sock_t accept(sock_t s, uint32_t *client_ip, uint16_t *client_port);
int64_t   send(sock_t s, const void *buf, size_t n);
int64_t   recv(sock_t s, void *buf, size_t n);
int64_t   recv_timeout(sock_t s, void *buf, size_t n);
void      closesock(sock_t s);
int tty_alloc(void);
int tty_inject(int tty_id, const void *buf, size_t n);
int tty_drain(int tty_id, void *buf, size_t max);
int spawn_pty(const char *path, int tty_id);
int spawn_pty_user(const char *path, int tty_id, const char *username);
int wait_poll(void);
uint32_t  resolve(const char *hostname);  /* DNS lookup */
int       ping(uint32_t ip);              /* returns ms or -1 */

/* ─────────────────────────────────────────────────────────────
   TERMINAL / COLOR
   ───────────────────────────────────────────────────────────── */

void  term_set_fg(uint32_t color);   /* 0xRRGGBB           */
void  term_set_bg(uint32_t color);
void  term_reset_color(void);
void  term_clear(void);
void  term_move(int row, int col);
int   term_rows(void);
int   term_cols(void);
/* Framebuffer: returns 0 on success and fills w/h/pitch/fmt (fmt: 0=RGB, 1=BGR). */
int   fb_info(uint32_t *w, uint32_t *h, uint32_t *pitch, int *fmt);
/* Blit a 0xRRGGBB buffer (width x height) scaled to the whole screen. */
int   fb_blit(const uint32_t *pixels, uint32_t width, uint32_t height);
/* Fill an axis-aligned rectangle with 0x00RRGGBB (clipped to screen). */
int   fb_fill_rect(int x, int y, int w, int h, uint32_t rgb);
int   fb_blit_rect(int x, int y, const uint32_t *pixels, uint32_t width, uint32_t height);
int   fb_set_pixel(int x, int y, uint32_t rgb);
int   fb_get_pixel(int x, int y, uint32_t *rgb);
/* Mouse control */
void  mouse_show(void);
void  mouse_hide(void);
int   mouse_toggle(void); /* returns new state: 1=visible, 0=hidden */
void  mouse_warp(int x, int y);
void  mouse_lock(void);
void  mouse_unlock(void);
int   mouse_get(int *x, int *y, int *buttons); /* 0 ok, -1 if unavailable */
void  mouse_clear_selection(void);

/* Password input (disables echo) */
int   term_read_password(char *buf, int max);

/* ─────────────────────────────────────────────────────────────
   TIME
   ───────────────────────────────────────────────────────────── */

typedef struct {
    uint16_t year;
    uint8_t  month, day;
    uint8_t  hour, minute, second;
} Time;

uint64_t uptime_ms(void);
void     gettime(Time *t);

void     reboot(void);
void     poweroff(void);

/* ─────────────────────────────────────────────────────────────
   PACKAGE / LIBRARY LOADING
   ───────────────────────────────────────────────────────────── */

void *dlopen(const char *path);
void *dlsym(void *handle, const char *symbol);
void  dlclose(void *handle);

#ifdef __cplusplus
}
#endif
