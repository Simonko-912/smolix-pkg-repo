#include <smolix/libc.h>

int main(int argc, char **argv, char **envp) {
    (void)argc; (void)argv; (void)envp;
    char buf[2048];
    int fd = open("#/etc/users", O_RDONLY);
    if (fd < 0) {
        puts("whoami: cannot open #/etc/users\n");
        return 1;
    }
    size_t got = 0;
    while (got + 1 < sizeof(buf)) {
        int64_t r = read(fd, buf + got, sizeof(buf) - 1 - got);
        if (r <= 0) break;
        got += (size_t)r;
    }
    close(fd);
    buf[got] = 0;
    uint32_t uid = getuid();
    char *p = buf;
    while (*p) {
        char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        if (len > 0) {
            /* Find last ':'; uid is the field after it. */
            char *last_colon = 0;
            for (size_t i = 0; i < len; i++) if (p[i] == ':') last_colon = p + i;
            if (last_colon) {
                uint32_t v = 0; int ok = 1;
                for (char *q = last_colon + 1; q < p + len; q++) {
                    if (*q < '0' || *q > '9') { ok = 0; break; }
                    v = v * 10 + (uint32_t)(*q - '0');
                }
                if (ok && v == uid) {
                    /* Name is up to first ':'. */
                    size_t nlen = 0;
                    while (nlen < len && p[nlen] != ':') nlen++;
                    if (nlen > 0 && nlen < len) {
                        char name[64];
                        if (nlen >= sizeof(name)) nlen = sizeof(name) - 1;
                        memcpy(name, p, nlen);
                        name[nlen] = 0;
                        puts(name);
                        putchar('\n');
                        return 0;
                    }
                }
            }
        }
        if (!nl) break;
        p = nl + 1;
    }
    printf("whoami: unknown uid %u\n", (unsigned)uid);
    return 1;
}
