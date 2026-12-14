#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "limine.h"
#include "../drivers/fb_term.h"
#include "../drivers/ps2_kbd.h"
#include "../drivers/net_drv.h"
#include "../nap/fetch.h"
#include "../modules/users.h"
#include "../modules/napi/nap.h"
#include "vfs.h"
#include "sys_provider.h"
#include "klib.h"

#define TERM_BG 0x000D1117

__attribute__((used, section(".limine_requests_start")))
static volatile uint64_t limine_requests_start_marker[] = LIMINE_REQUESTS_START_MARKER;

__attribute__((used, section(".limine_requests")))
static volatile uint64_t limine_base_revision[] = LIMINE_BASE_REVISION(6);

__attribute__((used, section(".limine_requests")))
static volatile struct limine_framebuffer_request fb_request = {
    .id = LIMINE_FRAMEBUFFER_REQUEST_ID,
    .revision = 0
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_memmap_request memmap_request = {
    .id = LIMINE_MEMMAP_REQUEST_ID,
    .revision = 0
};

__attribute__((used, section(".limine_requests_end")))
static volatile uint64_t limine_requests_end_marker[] = LIMINE_REQUESTS_END_MARKER;

static int g_cwd = 0;
static char g_line[256];
static size_t g_line_len = 0;

static int dummy_send_frame(const uint8_t *frame, uint16_t len) {
    (void)frame;
    (void)len;
    return 0;
}

static int dummy_recv_frame(uint8_t *buf, uint16_t max_len) {
    (void)buf;
    (void)max_len;
    return 0;
}

static net_dev_t g_eth0 = {
    .name = "eth0",
    .mac = {0x52, 0x54, 0x00, 0x12, 0x34, 0x56},
    .ip = {10, 0, 2, 15},
    .gw = {10, 0, 2, 2},
    .link_up = 1,
    .send_frame = dummy_send_frame,
    .recv_frame = dummy_recv_frame
};

static void hcf(void) {
    for (;;) {
        __asm__ volatile("cli; hlt");
    }
}

static int str_eq(const char *a, const char *b) {
    return strcmp(a, b) == 0;
}

static int str_starts_with(const char *s, const char *prefix) {
    while (*prefix) {
        if (*s != *prefix) return 0;
        s++;
        prefix++;
    }
    return 1;
}

static uint32_t parse_u32(const char *s) {
    uint32_t v = 0;
    while (*s >= '0' && *s <= '9') {
        v = v * 10u + (uint32_t)(*s - '0');
        s++;
    }
    return v;
}

static void term_put_u64(uint64_t val) {
    char buf[21];
    int i = 0;
    if (val == 0) {
        term_putc('0');
        return;
    }
    while (val > 0 && i < 20) {
        buf[i++] = (char)('0' + (val % 10));
        val /= 10;
    }
    while (i > 0) {
        term_putc(buf[--i]);
    }
}

static void print_prompt(void) {
    user_t *u = user_get_by_uid(user_current_uid());
    const char *uname = (u && u->name[0]) ? u->name : "root";

    term_set_colors(user_is_root() ? 0x00F85149 : 0x003FB950, TERM_BG);
    term_puts(uname);
    term_set_colors(0x008B949E, TERM_BG);
    term_puts("@nxos:");
    term_set_colors(0x0058A6FF, TERM_BG);
    if (g_cwd == 0) {
        term_puts("/");
    } else {
        term_puts("dir#");
        term_put_u64((uint64_t)g_cwd);
    }
    term_set_colors(0x00E6EDF3, TERM_BG);
    term_puts(user_is_root() ? "# " : "> ");
}

static void exec_cmd(char *cmd) {
    while (*cmd == ' ') cmd++;
    if (*cmd == '\0') return;

    if (str_eq(cmd, "help")) {
        term_puts("Commands: help, fetch, clear, fbinfo, lockram, unlockram, whoami, su <uid|name>, exit, useradd <name> <uid>, netinfo, napi <pkg>, ls, cd <dir>, mkdir <dir>, cat <file>, write <file> <text>, rm <name>\n");
    } else if (str_eq(cmd, "fetch")) {
        nap_fetch_print();
    } else if (str_eq(cmd, "lockram")) {
        ksys_set_policies(0, 1);
        term_puts("kernel policy: RAM locked -> kna (kernel_not_allow)\n");
    } else if (str_eq(cmd, "unlockram")) {
        ksys_set_policies(1, 1);
        term_puts("kernel policy: RAM unlocked\n");
    } else if (str_eq(cmd, "clear")) {
        term_clear(TERM_BG);
    } else if (str_eq(cmd, "whoami")) {
        user_t *u = user_get_by_uid(user_current_uid());
        if (u) {
            term_puts(u->name);
            term_puts(" (uid=");
            term_put_u64(u->uid);
            term_puts(")\n");
        }
    } else if (str_eq(cmd, "exit")) {
        if (user_exit() == 0) {
            term_puts("exited to uid ");
            term_put_u64(user_current_uid());
            term_putc('\n');
        } else {
            term_puts("exit: already at root\n");
        }
    } else if (str_eq(cmd, "su") || str_starts_with(cmd, "su ")) {
        const char *arg = (cmd[2] == ' ') ? (cmd + 3) : "";
        while (*arg == ' ') arg++;
        if (*arg == '\0') {
            term_puts("usage: su <uid|name> (or 'exit' to return)\n");
        } else {
            uint32_t target_uid;
            if (*arg >= '0' && *arg <= '9') {
                target_uid = parse_u32(arg);
            } else {
                user_t *u = user_get_by_name(arg);
                if (!u) {
                    term_puts("su: unknown user\n");
                    return;
                }
                target_uid = u->uid;
            }
            if (user_switch(target_uid) == 0) {
                term_puts("switched uid to ");
                term_put_u64(target_uid);
                term_putc('\n');
            } else {
                term_puts("su: permission denied or unknown uid\n");
            }
        }
    } else if (str_starts_with(cmd, "useradd ")) {
        char *p = cmd + 8;
        while (*p == ' ') p++;
        char *name = p;
        while (*p && *p != ' ') p++;
        if (*p == '\0') {
            term_puts("usage: useradd <name> <uid>\n");
        } else {
            *p++ = '\0';
            while (*p == ' ') p++;
            uint32_t uid = parse_u32(p);
            if (!user_is_root()) {
                term_puts("useradd: root required\n");
            } else if (user_add(name, uid, uid, "/home/user") == 0) {
                term_puts("user added: ");
                term_puts(name);
                term_puts("\n");
            } else {
                term_puts("useradd: failed\n");
            }
        }
    } else if (str_eq(cmd, "netinfo")) {
        net_dev_t *dev = net_drv_get("eth0");
        if (!dev) {
            term_puts("netinfo: no interface\n");
        } else {
            term_puts(dev->name);
            term_puts(": ip ");
            for (int i = 0; i < 4; i++) {
                term_put_u64(dev->ip[i]);
                if (i < 3) term_putc('.');
            }
            term_puts(" | link=");
            term_puts(dev->link_up ? "up\n" : "down\n");
        }
    } else if (str_starts_with(cmd, "napi ")) {
        const char *pkg = cmd + 5;
        while (*pkg == ' ') pkg++;
        if (*pkg == '\0') {
            term_puts("usage: napi <pkg_name>\n");
        } else {
            int rc = napi_install_remote("https://raw.githubusercontent.com/nxos/nap-repo/main/packages", pkg);
            if (rc == 0) {
                term_puts("napi: installed ");
                term_puts(pkg);
                term_puts("\n");
            } else {
                term_puts("napi: failed (code=");
                term_put_u64((uint64_t)(rc < 0 ? -rc : rc));
                term_puts(")\n");
            }
        }
    } else if (str_eq(cmd, "fbinfo")) {
        ksys_fb_info_t info;
        if (ksys_get_fb_info(&info) == KSYS_OK) {
            term_puts("fb addr: ");
            term_put_hex64(info.addr);
            term_puts(" | ");
            term_put_u64(info.width);
            term_putc('x');
            term_put_u64(info.height);
            term_puts(" | pitch: ");
            term_put_u64(info.pitch);
            term_puts("\n");
        } else {
            term_puts("fbinfo: kna (kernel_not_allow)\n");
        }
    } else if (str_eq(cmd, "ls")) {
        vfs_print_dir(g_cwd, term_puts);
    } else if (str_starts_with(cmd, "cd ")) {
        const char *arg = cmd + 3;
        while (*arg == ' ') arg++;
        int target = vfs_find(g_cwd, arg);
        if (target >= 0) {
            g_cwd = target;
        } else {
            term_puts("cd: not found\n");
        }
    } else if (str_starts_with(cmd, "mkdir ")) {
        const char *arg = cmd + 6;
        while (*arg == ' ') arg++;
        if (vfs_mkdir(g_cwd, arg) < 0) {
            term_puts("mkdir: failed\n");
        }
    } else if (str_starts_with(cmd, "cat ")) {
        const char *arg = cmd + 4;
        while (*arg == ' ') arg++;
        int idx = vfs_find(g_cwd, arg);
        if (idx < 0) {
            term_puts("cat: file not found\n");
        } else {
            char buf[512];
            int n = vfs_read(idx, 0, buf, sizeof(buf) - 1);
            if (n < 0) {
                term_puts("cat: not a file\n");
            } else {
                buf[n] = '\0';
                term_puts(buf);
                if (n == 0 || buf[n - 1] != '\n') term_putc('\n');
            }
        }
    } else if (str_starts_with(cmd, "write ")) {
        char *p = cmd + 6;
        while (*p == ' ') p++;
        char *fname = p;
        while (*p && *p != ' ') p++;
        if (*p == '\0') {
            term_puts("usage: write <file> <text>\n");
        } else {
            *p++ = '\0';
            while (*p == ' ') p++;
            int idx = vfs_create_file(g_cwd, fname);
            size_t len = 0;
            while (p[len]) len++;
            if (idx < 0 || vfs_write(idx, 0, p, len, 1) < 0) {
                term_puts("write: failed\n");
            }
        }
    } else if (str_starts_with(cmd, "rm ")) {
        const char *arg = cmd + 3;
        while (*arg == ' ') arg++;
        int idx = vfs_find(g_cwd, arg);
        int r = vfs_remove(idx);
        if (r == -2) {
            term_puts("rm: directory not empty\n");
        } else if (r < 0) {
            term_puts("rm: failed\n");
        }
    } else {
        term_puts("unknown command (type 'help')\n");
    }
}

void kmain(void) {
    if (LIMINE_BASE_REVISION_SUPPORTED(limine_base_revision) == false) {
        hcf();
    }

    if (fb_request.response == NULL || fb_request.response->framebuffer_count == 0) {
        hcf();
    }

    struct limine_framebuffer *fb = fb_request.response->framebuffers[0];
    ksys_init(memmap_request.response, fb);
    term_init(fb);
    vfs_init();

    users_init();
    user_add("user", 1000, 1000, "/home/user");

    net_drv_register(&g_eth0);
    net_drv_set_ipv4("eth0", g_eth0.ip, g_eth0.gw);

    nap_fetch_print();
    term_puts("\n");
    print_prompt();

    for (;;) {
        char c = kbd_getchar_poll();
        if (c == 0) {
            __asm__ volatile("pause");
            continue;
        }

        if (c == '\n') {
            term_putc('\n');
            g_line[g_line_len] = '\0';
            exec_cmd(g_line);
            g_line_len = 0;
            print_prompt();
        } else if (c == '\b') {
            if (g_line_len > 0) {
                g_line_len--;
                term_putc('\b');
            }
        } else if (g_line_len + 1 < sizeof(g_line)) {
            g_line[g_line_len++] = c;
            term_putc(c);
        }
    }
}
