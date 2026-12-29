#include <smolix/libc.h>

int main(int argc, char **argv, char **envp) {
    (void)envp;
    if (argc < 2) {
        nx_puts("usage: dirname <path>\n");
        return 1;
    }
    const char *path = argv[1];
    size_t len = nx_strlen(path);
    while (len > 0 && path[len - 1] == '/') len--;
    if (len == 0) {
        nx_puts("/\n");
        return 0;
    }
    size_t last_slash = (size_t)-1;
    for (size_t i = 0; i < len; i++) if (path[i] == '/') last_slash = i;
    if (last_slash == (size_t)-1) {
        nx_puts(".\n");
        return 0;
    }
    if (last_slash == 0) {
        nx_puts("/\n");
        return 0;
    }
    size_t out_len = last_slash;
    while (out_len > 0 && path[out_len - 1] == '/') out_len--;
    if (out_len == 0) {
        nx_puts("/\n");
        return 0;
    }
    for (size_t i = 0; i < out_len; i++) nx_putchar(path[i]);
    nx_putchar('\n');
    return 0;
}
