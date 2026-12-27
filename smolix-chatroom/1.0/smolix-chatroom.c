#include <smolix/libc.h>
#include <smolix/color.h>

#define BASE "https://mc.nico.re:9000"
static char resp[16384];

static int fetch(const char *url) {
    int n = nx_fetch_url(url, resp, sizeof(resp) - 1);
    if (n < 0) return -1;
    resp[n] = 0;
    return 0;
}
static void enc(const char *in, char *out, size_t outsz) {
    size_t o = 0;
    for (size_t i = 0; in[i] && o + 3 < outsz; i++) {
        unsigned char c = (unsigned char)in[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.') {
            out[o++] = (char)c;
        } else {
            const char *hex = "0123456789ABCDEF";
            out[o++] = '%'; out[o++] = hex[c >> 4]; out[o++] = hex[c & 15];
        }
    }
    out[o] = 0;
}
static int is_ok(void) { return nx_strcmp(resp, "ok") == 0; }

static int do_channel(const char *user, const char *pass, const char *channel) {
    char eu[128], ep[128], url[768];
    enc(user, eu, sizeof(eu)); enc(pass, ep, sizeof(ep));
    nx_snprintf(url, sizeof(url), "%s/api/history?channel=%s&user=%s&pass=%s", BASE, channel, eu, ep);
    if (fetch(url) < 0) { nx_printf("chat: network error\n"); return 0; }
    nx_printf("\n--- #%s ---\n%s\n", channel, resp);
    nx_printf("Message (empty to cancel): ");
    char text[501];
    if (!nx_gets(text, sizeof(text)) || !text[0]) return 0;
    char et[512]; enc(text, et, sizeof(et));
    nx_snprintf(url, sizeof(url), "%s/api/send?channel=%s&user=%s&pass=%s&text=%s", BASE, channel, eu, ep, et);
    if (fetch(url) < 0) { nx_printf("chat: network error\n"); return 0; }
    nx_printf(is_ok() ? "sent.\n" : "send failed: %s\n", resp);
    return 0;
}
static int do_dm(const char *user, const char *pass) {
    char other[64];
    nx_printf("DM username: ");
    if (!nx_gets(other, sizeof(other)) || !other[0]) return 0;
    char eu[128], ep[128], eo[128], url[768];
    enc(user, eu, sizeof(eu)); enc(pass, ep, sizeof(ep)); enc(other, eo, sizeof(eo));
    nx_snprintf(url, sizeof(url), "%s/api/dm/history?with=%s&user=%s&pass=%s", BASE, eo, eu, ep);
    if (fetch(url) < 0) { nx_printf("chat: network error\n"); return 0; }
    nx_printf("\n--- DM with %s ---\n%s\n", other, resp);
    nx_printf("Message (empty to cancel): ");
    char text[501];
    if (!nx_gets(text, sizeof(text)) || !text[0]) return 0;
    char et[512]; enc(text, et, sizeof(et));
    nx_snprintf(url, sizeof(url), "%s/api/dm/send?to=%s&user=%s&pass=%s&text=%s", BASE, eo, eu, ep, et);
    if (fetch(url) < 0) { nx_printf("chat: network error\n"); return 0; }
    nx_printf(is_ok() ? "sent.\n" : "send failed: %s\n", resp);
    return 0;
}

int main(int argc, char **argv, char **envp) {
    (void)argc; (void)argv; (void)envp;
    nx_printf("smolix-chatroom\n");
    char user[64], pass[64];
    for (;;) {
        nx_printf("Login or register? [l/r/q] ");
        char c[16];
        if (!nx_gets(c, sizeof(c)) || !c[0]) continue;
        if (c[0] == 'q' || c[0] == 'Q') return 0;
        if (c[0] != 'l' && c[0] != 'L' && c[0] != 'r' && c[0] != 'R') { nx_printf("please type l, r or q\n"); continue; }
        nx_printf("Username: ");
        if (!nx_gets(user, sizeof(user)) || !user[0]) continue;
        nx_printf("Password: ");
        if (!nx_gets(pass, sizeof(pass)) || !pass[0]) continue;
        char eu[128], ep[128], url[768];
        enc(user, eu, sizeof(eu)); enc(pass, ep, sizeof(ep));
        if (c[0] == 'r' || c[0] == 'R') {
            nx_snprintf(url, sizeof(url), "%s/api/register?user=%s&pass=%s", BASE, eu, ep);
            if (fetch(url) < 0) { nx_printf("chat: network error\n"); continue; }
            if (!is_ok()) { nx_printf("register failed: %s\n", resp); continue; }
            nx_printf("registered, now logging in...\n");
        }
        nx_snprintf(url, sizeof(url), "%s/api/login?user=%s&pass=%s", BASE, eu, ep);
        if (fetch(url) < 0) { nx_printf("chat: network error\n"); continue; }
        if (!is_ok()) { nx_printf("login failed: %s\n", resp); continue; }
        break;
    }
    nx_printf("Welcome, %s!\n", user);
    for (;;) {
        nx_printf("1) #general\n2) #offtopic\n3) DM\n4) Quit\n> ");
        char c[16];
        if (!nx_gets(c, sizeof(c))) continue;
        if (!c[0] || c[0] == '4') return 0;
        if (c[0] == '1') do_channel(user, pass, "general");
        else if (c[0] == '2') do_channel(user, pass, "offtopic");
        else if (c[0] == '3') do_dm(user, pass);
        else nx_printf("unknown option\n");
    }
}
