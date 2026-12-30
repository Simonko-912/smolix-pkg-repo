#include <smolix/libc.h>

int main(int argc, char **argv, char **envp) {
    (void)envp;
    if (argc < 2) {
        puts("usage: basename <path> [suffix]\n");
        return 1;
    }
    const char *path = argv[1];
    size_t len = strlen(path);
    while (len > 0 && path[len - 1] == '/') len--;
    if (len == 0) {
        puts("/\n");
        return 0;
    }
    size_t start = 0;
    for (size_t i = 0; i < len; i++) if (path[i] == '/') start = i + 1;
    size_t nlen = len - start;
    if (argc >= 3) {
        const char *suf = argv[2];
        size_t slen = strlen(suf);
        if (slen > 0 && nlen > slen && memcmp(path + start + nlen - slen, suf, slen) == 0) {
            nlen -= slen;
        }
    }
    if (nlen == 0) {
        putchar('\n');
        return 0;
    }
    for (size_t i = 0; i < nlen; i++) putchar(path[start + i]);
    putchar('\n');
    return 0;
}
