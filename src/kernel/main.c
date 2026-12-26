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
#include "pci.h"
#include "dma.h"
#include "driver.h"
#include "hwdb.h"
#include "interrupts.h"
#include "fault.h"
#include "../drivers/rtl8168.h"
#include "../net/dhcp.h"
#include "../compat/elf32.h"
#include "../fs/blockdev.h"
#include "../fs/partition.h"
#include "../fs/probe.h"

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
static volatile struct limine_hhdm_request hhdm_request = {
    .id = LIMINE_HHDM_REQUEST_ID,
    .revision = 0
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_memmap_request memmap_request = {
    .id = LIMINE_MEMMAP_REQUEST_ID,
    .revision = 0
};

/* Limine loads optional 32-bit ELF applications as modules for the compatibility layer. */
__attribute__((used, section(".limine_requests")))
static volatile struct limine_module_request module_request = {
    .id = LIMINE_MODULE_REQUEST_ID,
    .revision = 0
};

__attribute__((used, section(".limine_requests_end")))
static volatile uint64_t limine_requests_end_marker[] = LIMINE_REQUESTS_END_MARKER;

static int g_cwd = 0;
static char g_line[256];
static size_t g_line_len = 0;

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

static void term_put_hex32(uint32_t val) {
    static const char digits[] = "0123456789ABCDEF";
    term_puts("0x");
    for (int shift = 28; shift >= 0; shift -= 4)
        term_putc(digits[(val >> shift) & 0xF]);
}

static void term_put_hex16(uint16_t val) {
    static const char digits[] = "0123456789ABCDEF";
    term_puts("0x");
    term_putc(digits[(val >> 12) & 0xF]);
    term_putc(digits[(val >> 8) & 0xF]);
    term_putc(digits[(val >> 4) & 0xF]);
    term_putc(digits[val & 0xF]);
}

static void term_put_hex8(uint8_t val) {
    static const char digits[] = "0123456789ABCDEF";
    term_puts("0x");
    term_putc(digits[(val >> 4) & 0xF]);
    term_putc(digits[val & 0xF]);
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


static const char *pci_class_name(uint8_t class_code, uint8_t subclass) {
    switch (class_code) {
        case 0x00: return "Unclassified";
        case 0x01:
            switch (subclass) {
                case 0x00: return "SCSI storage";
                case 0x01: return "IDE controller";
                case 0x06: return "SATA controller";
                case 0x08: return "Non-Volatile Memory";
                default: return "Mass storage";
            }
        case 0x02: return "Network controller";
        case 0x03: return "Display controller";
        case 0x04: return "Multimedia controller";
        case 0x05: return "Memory controller";
        case 0x06:
            switch (subclass) {
                case 0x00: return "Host bridge";
                case 0x01: return "ISA bridge";
                case 0x04: return "PCI-to-PCI bridge";
                case 0x05: return "PCMCIA bridge";
                case 0x06: return "NuBus bridge";
                case 0x07: return "CardBus bridge";
                case 0x08: return "RACEway bridge";
                case 0x09: return "Semi-transparent bridge";
                case 0x0A: return "InfiniBand-to-PCI host";
                default: return "Bridge device";
            }
        case 0x07: return "Communication controller";
        case 0x08: return "System peripheral";
        case 0x09: return "Input controller";
        case 0x0A: return "Docking station";
        case 0x0B: return "Processor";
        case 0x0C:
            switch (subclass) {
                case 0x03: return "USB controller";
                case 0x05: return "SMBus controller";
                case 0x06: return "InfiniBand controller";
                default: return "Serial bus controller";
            }
        case 0x0D: return "Wireless controller";
        case 0x0E: return "Intelligent controller";
        case 0x0F: return "Satellite controller";
        case 0x10: return "Encryption controller";
        case 0x11: return "Signal processing controller";
        case 0x12: return "Processing accelerator";
        case 0x13: return "Non-essential instrumentation";
        default: return "Unknown class";
    }
}

static void pci_print_device_info(const pci_device_t *dev, size_t index) {
    if (!dev) return;
    term_puts("PCI device #"); term_put_u64(index); term_putc('\n');
    term_puts("  BDF: "); term_put_u64(dev->bus); term_putc(':');
    term_put_u64(dev->slot); term_putc(':'); term_put_u64(dev->function); term_putc('\n');
    term_puts("  Vendor:Device: "); term_put_hex16(dev->vendor_id);
    term_putc(':'); term_put_hex16(dev->device_id); term_putc('\n');
    term_puts("  Class: "); term_put_hex8(dev->class_code); term_putc('/');
    term_put_hex8(dev->subclass); term_puts(" ( ");
    term_puts(pci_class_name(dev->class_code, dev->subclass)); term_puts(" )\n");
    term_puts("  Prog IF: "); term_put_hex8(dev->prog_if);
    term_puts("  Revision: "); term_put_hex8(dev->revision); term_putc('\n');
    term_puts("  Header type: "); term_put_hex8(dev->header_type); term_putc('\n');
    term_puts("  Command: "); term_put_hex16(dev->command); term_putc('\n');
    term_puts("  Interrupt: line=");
    if (dev->interrupt_line == 0xFFu) term_puts("unused");
    else term_put_u64(dev->interrupt_line);
    term_puts(" pin=");
    if (dev->interrupt_pin == 0) term_puts("none");
    else term_put_u64(dev->interrupt_pin);
    term_putc('\n');
    term_puts("  BARs:\n");
    for (uint8_t bar = 0; bar < 6; ++bar) {
        uint32_t raw = dev->bar[bar];
        if (raw == 0 || raw == 0xFFFFFFFFu) continue;
        int is_io = 0;
        uint64_t address = pci_bar_address(dev, bar, &is_io);
        term_puts("    BAR"); term_put_u64(bar); term_puts(": raw=");
        term_put_hex32(raw); term_puts(" ");
        term_puts(is_io ? "I/O " : "MMIO ");
        term_puts("addr=");
        term_put_hex32((uint32_t)(address >> 32));
        term_put_hex32((uint32_t)address);
        term_putc('\n');
        if (!is_io && ((raw >> 1) & 3u) == 2u && bar < 5) bar++;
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


static int read_secret(const char *prompt, char *out, size_t cap) {
    size_t n = 0;
    term_puts(prompt);
    for (;;) {
        char c = kbd_getchar_poll();
        if (c == 0) { __asm__ volatile("pause"); continue; }
        if (c == '\n') break;
        if (c == '\b') {
            if (n) { n--; out[n] = '\0'; term_putc('\b'); }
            continue;
        }
        if (c >= 32 && c <= 126 && n + 1 < cap) {
            out[n++] = c; out[n] = '\0'; term_putc('*');
        }
    }
    term_putc('\n');
    return (int)n;
}


static int read_line_input(const char *prompt, char *out, size_t cap) {
    size_t n=0;
    term_puts(prompt);
    for (;;) {
        char c=kbd_getchar_poll();
        if(!c){__asm__ volatile("pause");continue;}
        if(c=='\n') { out[n]=0; term_putc('\n'); return (int)n; }
        if(c=='\b'){if(n){n--;out[n]=0;term_putc('\b');}continue;}
        if(c>=32&&c<=126&&n+1<cap){out[n++]=c;out[n]=0;term_putc(c);}
    }
}

static void login_wait(void) {
    char name[64], pass[96];
    while(!user_is_logged_in()) {
        term_puts("\nNextOS login\nAvailable users:\n");
        for(unsigned i=0;;i++){
            user_t *u=user_get_at(i); if(!u)break;
            term_puts("  ");term_puts(u->name);
            if(!u->password_set)term_puts(" (no password)");
            term_putc('\n');
        }
        read_line_input("login: ",name,sizeof(name));
        user_t *u=user_get_by_name(name);
        if(!u){term_puts("login: unknown user\n");continue;}
        pass[0]=0;
        if(u->password_set)read_secret("Password: ",pass,sizeof(pass));
        if(user_switch_authenticated(u->uid,pass)==0){
            term_puts("Welcome, ");term_puts(u->name);term_putc('\n');
        }else term_puts("Login incorrect\n");
        memset(pass,0,sizeof(pass));
    }
}

static uint32_t parse_capability(const char *name) {
    if (str_eq(name, "users")) return USER_CAP_USER_ADMIN;
    if (str_eq(name, "packages")) return USER_CAP_PACKAGE_INSTALL;
    if (str_eq(name, "files")) return USER_CAP_FILE_WRITE;
    if (str_eq(name, "network")) return USER_CAP_NETWORK;
    if (str_eq(name, "sysinfo")) return USER_CAP_SYSTEM_INFO;
    if (str_eq(name, "power")) return USER_CAP_POWER;
    return 0;
}

static void print_capabilities(uint32_t caps) {
    term_puts((caps & USER_CAP_USER_ADMIN) ? " users" : "");
    term_puts((caps & USER_CAP_PACKAGE_INSTALL) ? " packages" : "");
    term_puts((caps & USER_CAP_FILE_WRITE) ? " files" : "");
    term_puts((caps & USER_CAP_NETWORK) ? " network" : "");
    term_puts((caps & USER_CAP_SYSTEM_INFO) ? " sysinfo" : "");
    term_puts((caps & USER_CAP_POWER) ? " power" : "");
    if (caps == USER_CAP_ALL) term_puts(" all");
}

static int require_cap(uint32_t cap, const char *operation) {
    if (user_has_cap(user_current_uid(), cap)) return 1;
    term_puts(operation);
    term_puts(": permission denied (use sudo or ask root to grant a capability)\n");
    return 0;
}

static void compat32_report(void) {
    term_puts("NextOS 32-bit compatibility: ");
    if (!compat32_cpu_supported()) {
        term_puts("CPU does not expose IA-32 compatibility mode\n");
        return;
    }
    term_puts("CPU support available (x86-64 long mode)\n");
    uint64_t count = (module_request.response != NULL) ? module_request.response->module_count : 0;
    term_puts("ELF32 modules loaded by Limine: ");
    term_put_u64(count);
    term_putc('\n');
    for (uint64_t i = 0; i < count; ++i) {
        struct limine_file *file = module_request.response->modules[i];
        if (!file || !file->address) continue;
        term_puts("  ");
        term_puts(file->path ? file->path : "(unnamed module)");
        elf32_info_t info;
        elf32_status_t status = elf32_validate(file->address, (size_t)file->size, &info);
        term_puts(": ");
        term_puts(elf32_status_string(status));
        if (status == ELF32_OK) {
            term_puts("; entry="); term_put_hex32(info.entry);
            term_puts("; load segments="); term_put_u64(info.load_segment_count);
        }
        term_putc('\n');
    }
    term_puts("Execution: pending ring-3, address-space and syscall implementation.\n");
}

static void exec_cmd(char *cmd) {
    while (*cmd == ' ') cmd++;
    if (*cmd == '\0') return;

    if (str_eq(cmd, "compat32")) {
        if (!require_cap(USER_CAP_SYSTEM_INFO, "compat32")) return;
        compat32_report();
    } else if (str_eq(cmd, "help") || str_eq(cmd, "?")) {
        term_puts("Commands: help, compat32, whoami, su, sudo, exit, usrmng, fetch, napi, disks, partitions, pcilist, pciinfo [index], netinfo, fbinfo, ls [-la] [path], pwd, cd, mkdir, touch, cat, write, rm [-r] [-f] <path>, rmdir, echo, clear, reboot\nNXFS paths: /Core /System /Hardware /Users /Programs /Libraries /Devices /Runtime /Storage /Logs /Temporary /Boot\n");
    } else if (str_eq(cmd, "fetch")) {
        nap_fetch_print();
    } else if (str_eq(cmd, "clear")) {
        term_clear(TERM_BG);
    } else if (str_starts_with(cmd, "echo ")) {
        term_puts(cmd + 5);
        term_putc('\n');
    } else if (str_eq(cmd, "lockram")) {
        if (!require_cap(USER_CAP_USER_ADMIN, "lockram")) return;
        ksys_set_policies(0, 1);
        term_puts("kernel policy: RAM locked -> kna (kernel_not_allow)\n");
    } else if (str_eq(cmd, "unlockram")) {
        if (!require_cap(USER_CAP_USER_ADMIN, "unlockram")) return;
        ksys_set_policies(1, 1);
        term_puts("kernel policy: RAM unlocked\n");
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
            g_cwd = 0;
            g_line_len = 0;
            term_clear(TERM_BG);
            term_puts("[GarmonyKernel] SESSION TERMINATED\n");
            term_puts("Active account logged out.\n");
        } else {
            term_puts("exit: no active session\n");
        }
    } else if (str_eq(cmd, "su") || str_starts_with(cmd, "su ")) {
        const char *arg = (cmd[2] == ' ') ? (cmd + 3) : "";
        while (*arg == ' ') arg++;
        if (*arg == '\0') {
            term_puts("usage: su <uid|name>\n");
        } else {
            user_t *target = (*arg >= '0' && *arg <= '9') ? user_get_by_uid(parse_u32(arg)) : user_get_by_name(arg);
            if (!target) { term_puts("su: unknown user\n"); }
            else {
                char pass[96] = {0};
                read_secret("Password: ", pass, sizeof(pass));
                if (user_switch_authenticated(target->uid, pass) == 0) {
                    g_cwd = vfs_resolve_path(0, target->home);
                    if (g_cwd < 0) g_cwd = 0;
                    g_line_len = 0;
                    term_clear(TERM_BG);
                    term_puts("[GarmonyKernel] SESSION REPLACEMENT\n");
                    term_puts("Previous session: TERMINATED\nNew account: ");
                    term_puts(target->name);
                    term_puts("\n\n");
                } else term_puts("su: authentication failed\n");
                memset(pass, 0, sizeof(pass));
            }
        }
    } else if (str_starts_with(cmd, "sudo ")) {
        if (user_is_root()) {
            exec_cmd(cmd + 5);
        } else {
            char pass[96] = {0};
            user_t *self = user_get_by_uid(user_current_uid());
            if (self && self->password_set) read_secret("[sudo] password: ", pass, sizeof(pass));
            uint32_t old_uid = user_sudo_enter(pass);
            memset(pass, 0, sizeof(pass));
            if (old_uid == 0xFFFFFFFFu) term_puts("sudo: authentication failed\n");
            else { exec_cmd(cmd + 5); user_restore_uid(old_uid); }
        }
    } else if (str_eq(cmd, "usrmng") || str_starts_with(cmd, "usrmng ")) {
        char *arg = cmd + 6;
        while (*arg == ' ') arg++;
        if (str_eq(arg, "list")) {
            for (unsigned i = 0;; i++) {
                user_t *u = user_get_at(i); if (!u) break;
                term_puts(u->name); term_puts(" uid=");
                term_put_u64(u->uid); term_puts(" caps:");
                print_capabilities(u->capabilities); term_putc('\n');
            }
        } else if (str_starts_with(arg, "passwd")) {
            char *name = arg + 6; while (*name == ' ') name++;
            user_t *target = (*name == '\0') ? user_get_by_uid(user_current_uid()) : user_get_by_name(name);
            if (!target) term_puts("usrmng: unknown user\n");
            else if (!user_is_root() && target->uid != user_current_uid()) term_puts("usrmng: root required to change another user's password\n");
            else {
                char oldpass[96]={0}, pass1[96]={0}, pass2[96]={0};
                int ok=1;
                if (target->password_set && target->uid == user_current_uid() && !user_is_root()) {
                    read_secret("Current password: ",oldpass,sizeof(oldpass));
                    ok=user_authenticate(target->uid,oldpass)==0;
                }
                if (ok) {
                    read_secret("New password: ",pass1,sizeof(pass1));
                    read_secret("Repeat password: ",pass2,sizeof(pass2));
                    if (strcmp(pass1,pass2)!=0) term_puts("usrmng: passwords do not match\n");
                    else if (user_set_password(target->uid,pass1)==0) term_puts("usrmng: password updated (RAM only until persistent storage exists)\n");
                    else term_puts("usrmng: password must be at least 4 characters\n");
                } else term_puts("usrmng: authentication failed\n");
                memset(oldpass,0,sizeof(oldpass));memset(pass1,0,sizeof(pass1));memset(pass2,0,sizeof(pass2));
            }
        } else if (str_starts_with(arg, "add ")) {
            if (!require_cap(USER_CAP_USER_ADMIN,"usrmng add")) return;
            char *p=arg+4; char *name=p; while(*p && *p!=' ')p++;
            if(!*p) term_puts("usage: usrmng add <name> <uid>\n");
            else { *p++='\0'; while(*p==' ')p++; uint32_t uid=parse_u32(p);
                if(user_add(name,uid,uid,"/Users/user")==0) term_puts("usrmng: user created\n");
                else term_puts("usrmng: cannot create user (duplicate or full)\n");
            }
        } else if (str_starts_with(arg, "grant ") || str_starts_with(arg, "revoke ")) {
            if (!user_is_root()) { term_puts("usrmng: root required\n"); }
            else {
                int grant=str_starts_with(arg,"grant "); char *p=arg+(grant?6:7);
                char *name=p; while(*p && *p!=' ')p++;
                if(!*p) term_puts("usage: usrmng grant|revoke <user> <users|packages|files|network|sysinfo|power>\n");
                else { *p++='\0'; while(*p==' ')p++; user_t *u=user_get_by_name(name); uint32_t cap=parse_capability(p);
                    if(!u||!cap) term_puts("usrmng: unknown user or capability\n");
                    else { uint32_t caps=user_get_capabilities(u->uid); caps=grant?(caps|cap):(caps&~cap); user_set_capabilities(u->uid,caps); term_puts("usrmng: permissions updated\n"); }
                }
            }
        } else {
            term_puts("usrmng commands: list | passwd [user] | add <name> <uid> | grant <user> <cap> | revoke <user> <cap>\n");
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
            if (!user_has_cap(user_current_uid(), USER_CAP_USER_ADMIN)) {
                term_puts("useradd: permission denied\n");
            } else if (user_add(name, uid, uid, "/Users/user") == 0) {
                term_puts("user added: ");
                term_puts(name);
                term_puts("\n");
            } else {
                term_puts("useradd: failed\n");
            }
        }
    } else if (str_eq(cmd, "disks")) {
        if (!require_cap(USER_CAP_SYSTEM_INFO, "disks")) return;
        size_t n = blockdev_count();
        term_puts("Block devices: "); term_put_u64(n); term_putc('\n');
        if (!n) term_puts("No block-device backend has registered a disk. AHCI/NVMe/USB storage is not available yet.\n");
        for (size_t i = 0; i < n; ++i) {
            const blockdev_entry_t *e = blockdev_get(i);
            if (!e) continue;
            term_puts("  "); term_puts(e->name); term_puts(": ");
            term_put_u64(e->device.sector_count); term_puts(" sectors (");
            term_put_u64(e->device.sector_count / 2048); term_puts(" MiB), sector-size=");
            term_put_u64(e->device.sector_size); term_putc('\n');
        }
    } else if (str_eq(cmd, "partitions")) {
        if (!require_cap(USER_CAP_SYSTEM_INFO, "partitions")) return;
        size_t n = blockdev_count();
        if (!n) { term_puts("partitions: no block devices; storage backend unavailable\n"); }
        for (size_t i = 0; i < n; ++i) {
            const blockdev_entry_t *e = blockdev_get(i);
            partition_table_t table;
            if (!e) continue;
            term_puts(e->name); term_puts(": ");
            int rc = partition_scan(&e->device, &table);
            if (rc == -2) { term_puts("no MBR/GPT partition table\n"); continue; }
            if (rc < 0) { term_puts("partition table read/validation failed\n"); continue; }
            term_puts(table.scheme == PART_SCHEME_GPT ? "GPT" : "MBR");
            term_puts(", partitions="); term_put_u64(table.count); term_putc('\n');
            for (uint32_t j = 0; j < table.count; ++j) {
                const partition_t *p = &table.entries[j];
                term_puts("  #"); term_put_u64(j);
                term_puts(" start="); term_put_u64(p->first_lba);
                term_puts(" sectors="); term_put_u64(p->sector_count);
                term_puts(" fs="); term_puts(fs_type_name(fs_probe(&e->device, p->first_lba, p->sector_count)));
                if (p->name[0]) { term_puts(" name="); term_puts(p->name); }
                term_putc('\n');
            }
        }
    } else if (str_eq(cmd, "pcilist")) {
        if (!require_cap(USER_CAP_SYSTEM_INFO, "pcilist")) return;
        size_t count = pci_device_count();
        term_puts("PCI devices: "); term_put_u64(count); term_putc('\n');
        for (size_t i=0; i<count; ++i) {
            const pci_device_t *dev=pci_device_get(i); if (!dev) continue;
            term_puts("  "); term_put_hex16(dev->vendor_id); term_putc(':');
            term_put_hex16(dev->device_id); term_puts(" class="); term_put_hex8(dev->class_code);
            term_putc('/'); term_put_hex8(dev->subclass); term_puts(" rev="); term_put_hex8(dev->revision);
            const char *hwname = hwdb_device_name(dev->vendor_id, dev->device_id);
            const char *hwstatus = hwdb_device_status(dev->vendor_id, dev->device_id);
            if (hwname) { term_puts("  "); term_puts(hwname); }
            if (hwstatus) { term_puts(" | "); term_puts(hwstatus); }
            if (dev->vendor_id==0x10EC && dev->device_id==0x8168)
                term_puts(rtl8168_present()?" [RTL8168 detected, inactive]":" [RTL8168 not initialized]");
            term_putc('\n');
        }
    } else if (str_eq(cmd, "pciinfo") || str_starts_with(cmd, "pciinfo ")) {
        if (!require_cap(USER_CAP_SYSTEM_INFO, "pciinfo")) return;
        size_t count = pci_device_count();
        if (str_eq(cmd, "pciinfo")) {
            term_puts("PCI detailed inventory: "); term_put_u64(count); term_puts(" device(s)\n");
            for (size_t i = 0; i < count; ++i) {
                pci_print_device_info(pci_device_get(i), i);
            }
        } else {
            char *arg = cmd + 7;
            while (*arg == ' ') arg++;
            if (*arg == '\0') {
                term_puts("usage: pciinfo [index]\n");
            } else {
                uint32_t index = parse_u32(arg);
                if (index >= count || (*arg < '0' || *arg > '9')) {
                    fault_report(FAULT_USER, FAULT_WARNING, "pciinfo",
                                 "invalid device index; use pcilist", (int64_t)index);
                } else {
                    pci_print_device_info(pci_device_get(index), index);
                }
            }
        }
    } else if (str_eq(cmd, "netinfo")) {
        if (!require_cap(USER_CAP_NETWORK, "netinfo")) return;
        rtl8168_poll();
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
            term_puts(dev->link_up ? "up" : "down");
            term_puts(" | MAC=");
            for (int i = 0; i < 6; i++) {
                static const char hex[] = "0123456789ABCDEF";
                term_putc(hex[(dev->mac[i] >> 4) & 0xF]);
                term_putc(hex[dev->mac[i] & 0xF]);
                if (i != 5) term_putc(':');
            }
            term_puts(" | driver=Realtek RTL8168\n");
            term_puts("RX: polled into Ethernet/ARP/IPv4/ICMP/UDP stack\n");
            term_puts("DHCP state: ");
            switch (dhcp_state()) {
                case DHCP_SELECTING: term_puts("discovering"); break;
                case DHCP_REQUESTING: term_puts("requesting"); break;
                case DHCP_BOUND: term_puts("bound"); break;
                case DHCP_FAILED: term_puts("failed"); break;
                default: term_puts("off"); break;
            }
            term_putc('\n');
        }
    } else if (str_starts_with(cmd, "napi ")) {
        if (!require_cap(USER_CAP_PACKAGE_INSTALL, "napi")) return;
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
        if (!require_cap(USER_CAP_SYSTEM_INFO, "fbinfo")) return;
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
    } else if (str_eq(cmd, "pwd")) {
        char path[256]; if (vfs_get_path(g_cwd, path, sizeof(path)) >= 0) { term_puts(path); term_putc('\n'); } else term_puts("pwd: path unavailable\n");
    } else if (str_eq(cmd, "ls") || str_starts_with(cmd, "ls ")) {
        const char *arg = cmd + 2; while (*arg == ' ') arg++;
        int detailed = 0;
        if (str_eq(arg, "-la") || str_eq(arg, "-l") || str_eq(arg, "-a")) { detailed = 1; arg += 3; while (*arg == ' ') arg++; }
        int target = *arg ? vfs_resolve_path(g_cwd, arg) : g_cwd;
        if (target < 0) term_puts("ls: path not found\n");
        else if (detailed) vfs_print_dir_long(target, term_puts);
        else vfs_print_dir(target, term_puts);
    } else if (str_starts_with(cmd, "cd ")) {
        const char *arg = cmd + 3; while (*arg == ' ') arg++;
        int target = vfs_resolve_path(g_cwd, arg);
        if (target >= 0) g_cwd = target; else term_puts("cd: not found\n");
    } else if (str_starts_with(cmd, "mkdir ")) {
        if (!require_cap(USER_CAP_FILE_WRITE, "mkdir")) return;
        const char *arg = cmd + 6;
        while (*arg == ' ') arg++;
        int parent = g_cwd; const char *name = arg;
        for (const char *q = arg; *q; ++q) if (*q == '/') { char tmp[128]; size_t n=(size_t)(q-arg); if(n>=sizeof(tmp)) n=sizeof(tmp)-1; for(size_t j=0;j<n;j++)tmp[j]=arg[j]; tmp[n]=0; int pidx=vfs_resolve_path(g_cwd,tmp); if(pidx>=0) parent=pidx; name=q+1; }
        if (vfs_mkdir(parent, name) < 0) term_puts("mkdir: failed\n");
    } else if (str_starts_with(cmd, "cat ")) {
        const char *arg = cmd + 4;
        while (*arg == ' ') arg++;
        int idx = vfs_resolve_path(g_cwd, arg);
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
    } else if (str_starts_with(cmd, "touch ")) {
        if (!require_cap(USER_CAP_FILE_WRITE, "touch")) return;
        const char *name = cmd + 6;
        while (*name == ' ') name++;
        if (*name == '\0') term_puts("touch: missing file operand\n");
        else if (vfs_create_file(g_cwd, name) < 0) term_puts("touch: failed\n");
    } else if (str_starts_with(cmd, "write ")) {
        if (!require_cap(USER_CAP_FILE_WRITE, "write")) return;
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
        if (!require_cap(USER_CAP_FILE_WRITE, "rm")) return;
        char *arg = cmd + 3; while (*arg == ' ') arg++;
        int recursive = 0, force = 0;
        while (*arg == '-') { if (str_starts_with(arg,"-r") || str_starts_with(arg,"-rf") || str_starts_with(arg,"-fr")) recursive=1; if (str_starts_with(arg,"-f") || str_starts_with(arg,"-rf") || str_starts_with(arg,"-fr")) force=1; while (*arg && *arg!=' ') arg++; while (*arg==' ') arg++; }
        if (!*arg) { term_puts("usage: rm [-r] [-f] <path>\n"); }
        else {
            int idx = vfs_resolve_path(g_cwd, arg);
            if (idx < 0) { if (!force) term_puts("rm: path not found\n"); }
            else if (!user_is_root() && vfs_is_system_protected(idx)) {
                fault_report(FAULT_USER, FAULT_WARNING, "rm", "refused: protected system path", idx);
                term_puts("rm: operation denied: protected system path\n");
            } else if (idx == g_cwd && !user_is_root()) term_puts("rm: refusing to remove current directory\n");
            else {
                int r = recursive ? vfs_remove_recursive(idx) : vfs_remove(idx);
                if (r == -2) term_puts("rm: directory not empty (use -r)\n");
                else if (r < 0 && !force) term_puts("rm: failed\n");
            }
        }
    } else if (str_starts_with(cmd, "rmdir ")) {
        if (!require_cap(USER_CAP_FILE_WRITE, "rmdir")) return;
        const char *arg=cmd+6; while(*arg==' ')arg++; int idx=vfs_resolve_path(g_cwd,arg);
        if (idx<0) term_puts("rmdir: path not found\n");
        else if (!user_is_root() && vfs_is_system_protected(idx)) term_puts("rmdir: protected system path\n");
        else if (idx == g_cwd && !user_is_root()) term_puts("rmdir: refusing to remove current directory\n");
        else if (vfs_remove(idx)<0) term_puts("rmdir: directory not empty or invalid\n");
    } else if (str_eq(cmd, "reboot")) {
        if (!require_cap(USER_CAP_POWER, "reboot")) return;
        term_puts("Rebooting...\n");
        __asm__ volatile("outb %0, %1" : : "a"((uint8_t)0xFE), "Nd"((uint16_t)0x64));
        hcf();
    } else {
        fault_report(FAULT_USER, FAULT_WARNING, "shell",
                     "unknown command; type 'help'", 0);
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
    interrupts_init();
    term_puts("CPU exception handlers: IDT vectors 0-31 installed\n");

    users_init();
    compat32_report();

    pci_scan();
    term_puts("PCI devices detected: "); term_put_u64(pci_device_count()); term_putc('\n');
    term_puts("PCI network controllers: "); term_put_u64(pci_network_device_count()); term_putc('\n');
    uint64_t hhdm = hhdm_request.response ? hhdm_request.response->offset : 0;
    if (dma_init(memmap_request.response, hhdm) == 0)
        term_puts("DMA allocator: initialized (verified HHDM ranges only)\n");
    else
        term_puts("DMA allocator: unavailable; network hardware remains inactive\n");
    driver_init(hhdm);
    static const pci_driver_t rtl8168_driver = { "rtl8168", 0x10EC, 0x8168, rtl8168_probe };
    driver_register_pci(&rtl8168_driver);
    driver_probe_all();
    term_puts("Drivers: bound="); term_put_u64(driver_bound_count());
    term_puts(" detected/inactive="); term_put_u64(driver_detected_count());
    term_puts(" failed="); term_put_u64(driver_failed_count()); term_putc('\n');

    nap_fetch_print();
    term_puts("\n");
    print_prompt();

    for (;;) {
        rtl8168_poll();
        if (!user_is_logged_in()) { login_wait(); print_prompt(); }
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
            if (user_is_logged_in()) print_prompt();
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
