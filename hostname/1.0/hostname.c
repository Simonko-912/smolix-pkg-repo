#include <smolix/libc.h>

int main(int argc, char **argv, char **envp) {
    (void)argc; (void)argv; (void)envp;
    char buf[256];
    int fd = open("#/etc/hostname", O_RDONLY);
    if (fd >= 0) {
        int64_t n = read(fd, buf, sizeof(buf) - 1);
        close(fd);
        if (n > 0) {
            buf[n] = 0;
            /* Strip leading and trailing whitespace. */
            char *p = buf;
            while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
            char *e = p + strlen(p);
            while (e > p && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) *--e = 0;
            if (*p) {
                puts(p);
                putchar('\n');
                return 0;
            }
        }
    }
    puts("smolix\n");
    return 0;
}
