#include <smolix/libc.h>

int main(int argc, char **argv, char **envp) {
    (void)argc; (void)argv; (void)envp;
    nx_puts("repotestapp 1.0 - PKG repository test application.\n");
    nx_puts("This ELF was built from repotestapp.c in this directory.\n");
    return 0;
}
