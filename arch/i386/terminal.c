#include "terminal.h"
#include "../../src/modules/users.h"

extern void kputchar(char c);
extern void kputs(const char* data);
extern void kclear(void);
extern uint8_t inb(uint16_t port);

static const char kbd_layout[128] = {
    0,  27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b',
  '\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n',
     0, 'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`',
     0, '\\', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', 0,
   '*',   0, ' '
};

static char cmd_buffer[80];
static int cmd_index = 0;


static char current_dir[64] = "/";

#define MAX_FILES 32
typedef struct {
    char name[32];
    int is_dir;
    char data[128];
    int active;
} fs_node_t;

static fs_node_t ramfs[MAX_FILES];

void init_ramfs(void) {
    for(int i = 0; i < MAX_FILES; i++) ramfs[i].active = 0;
}

int find_file(const char* name) {
    for(int i = 0; i < MAX_FILES; i++) {
        if(ramfs[i].active) {
            int j = 0;
            while(ramfs[i].name[j] != '\0' && name[j] != '\0' && ramfs[i].name[j] == name[j]) j++;
            if(ramfs[i].name[j] == '\0' && name[j] == '\0') return i;
        }
    }
    return -1;
}

int create_node(const char* name, int is_dir) {
    if(find_file(name) != -1) return 0;
    for(int i = 0; i < MAX_FILES; i++) {
        if(!ramfs[i].active) {
            ramfs[i].active = 1;
            ramfs[i].is_dir = is_dir;
            int j = 0;
            while(name[j] != '\0' && j < 31) {
                ramfs[i].name[j] = name[j];
                j++;
            }
            ramfs[i].name[j] = '\0';
            ramfs[i].data[0] = '\0';
            return 1;
        }
    }
    return 0;
}

static int streq(const char* a, const char* b) {
    int i = 0;
    while (a[i] != '\0' && b[i] != '\0') {
        if (a[i] != b[i]) return 0;
        i++;
    }
    return a[i] == b[i];
}

static int starts_with(const char* s, const char* prefix) {
    int i = 0;
    while (prefix[i] != '\0') {
        if (s[i] != prefix[i]) return 0;
        i++;
    }
    return 1;
}

static void wipe_buffer(char *buffer, unsigned size) {
    volatile char *p = buffer;
    while (size--) *p++ = 0;
}

static int read_secret(const char *prompt, char *out, int cap) {
    int n = 0;
    uint8_t last = 0;
    if (cap > 0) out[0] = '\0';
    kputs(prompt);
    for (;;) {
        uint8_t sc = inb(0x60);
        if (!sc || sc == last) continue;
        last = sc;
        if (sc & 0x80) continue;
        if (sc == 0x1C) break;
        if (sc == 0x0E) {
            if (n > 0) { n--; out[n] = '\0'; kputchar('\b'); }
            continue;
        }
        if (sc < 128) {
            char c = kbd_layout[sc];
            if (c >= 32 && c <= 126 && n + 1 < cap) {
                out[n++] = c; out[n] = '\0'; kputchar('*');
            }
        }
    }
    kputchar('\n');
    return n;
}

static int command_allowed(uint32_t cap, const char *name) {
    if (user_has_cap(user_current_uid(), cap)) return 1;
    kputs(name); kputs(": permission denied\n");
    return 0;
}

static uint32_t cap_from_name(const char *s) {
    if (streq(s, "users")) return USER_CAP_USER_ADMIN;
    if (streq(s, "packages")) return USER_CAP_PACKAGE_INSTALL;
    if (streq(s, "files")) return USER_CAP_FILE_WRITE;
    if (streq(s, "network")) return USER_CAP_NETWORK;
    if (streq(s, "sysinfo")) return USER_CAP_SYSTEM_INFO;
    if (streq(s, "power")) return USER_CAP_POWER;
    return 0;
}

static void print_user_caps(uint32_t caps) {
    kputs(" caps:");
    if (caps & USER_CAP_USER_ADMIN) kputs(" users");
    if (caps & USER_CAP_PACKAGE_INSTALL) kputs(" packages");
    if (caps & USER_CAP_FILE_WRITE) kputs(" files");
    if (caps & USER_CAP_NETWORK) kputs(" network");
    if (caps & USER_CAP_SYSTEM_INFO) kputs(" sysinfo");
    if (caps & USER_CAP_POWER) kputs(" power");
    if (caps == USER_CAP_ALL) kputs(" all");
}

static void acpi_poweroff(void) {
    uint8_t* ptr = (uint8_t*)0x000E0000;
    uint32_t rsdt_address = 0;
    
    while((uint32_t)ptr < 0x000FFFFF) {
        if (ptr[0] == 'R' && ptr[1] == 'S' && ptr[2] == 'D' && ptr[3] == ' ' &&
            ptr[4] == 'P' && ptr[5] == 'T' && ptr[6] == 'R' && ptr[7] == ' ') {
            rsdt_address = *(uint32_t*)(ptr + 16);
            break;
        }
        ptr += 16;
    }

    if (rsdt_address != 0) {
        struct {
            char signature[4];
            uint32_t length;
            uint8_t revision;
            uint8_t checksum;
            char oem_id[6];
            char oem_table_id[8];
            uint32_t oem_revision;
            uint32_t creator_id;
            uint32_t creator_revision;
        } *rsdt = (void*)rsdt_address;

        int entries = (rsdt->length - sizeof(*rsdt)) / 4;
        uint32_t* pointers = (uint32_t*)(rsdt_address + sizeof(*rsdt));

        for (int i = 0; i < entries; i++) {
            uint32_t* h = (uint32_t*)pointers[i];
            if (h[0] == 'F' + ('A' << 8) + ('C' << 16) + ('P' << 24)) {
                uint16_t* pm1a_cnt = (uint16_t*)((uint8_t*)h + 64);
                if (*pm1a_cnt != 0) {
                    __asm__ volatile ("outw %0, %1" : : "a"((uint16_t)0x2000), "Nd"(*pm1a_cnt));
                }
            }
        }
    }

    __asm__ volatile ("outw %0, %1" : : "a"((uint16_t)0x2000), "Nd"((uint16_t)0x604));
    __asm__ volatile ("outw %0, %1" : : "a"((uint16_t)0x3400), "Nd"((uint16_t)0x4004));
    
    while(1) { __asm__ volatile ("cli; hlt"); }
}

static void execute_command(void) {
    kputchar('\n');
    uint32_t sudo_restore = 0xFFFFFFFFu;
    if (starts_with(cmd_buffer, "sudo ")) {
        if (!user_is_root()) {
            char pass[96] = {0};
            user_t *self = user_get_by_uid(user_current_uid());
            if (self && self->password_set) read_secret("[sudo] password: ", pass, sizeof(pass));
            sudo_restore = user_sudo_enter(pass);
            for (int i = 0; i < 96; i++) pass[i] = 0;
            if (sudo_restore == 0xFFFFFFFFu) {
                kputs("sudo: authentication failed\n");
                cmd_buffer[0] = 0; cmd_index = 0; kputs("> ");
                return;
            }
        }
        for (int i = 0; cmd_buffer[i + 5]; i++) cmd_buffer[i] = cmd_buffer[i + 5];
        cmd_buffer[cmd_index - 5] = 0;
        cmd_index -= 5;
    }
    
    if (cmd_buffer[0] == '\0') {
        // empty
    } 
    else if (streq(cmd_buffer, "usrmng") || starts_with(cmd_buffer, "usrmng ")) {
        char *arg = cmd_buffer + 6;
        while (*arg == ' ') arg++;
        if (streq(arg, "list")) {
            for (unsigned i = 0;; i++) {
                user_t *u = user_get_at(i); if (!u) break;
                kputs(u->name); kputs(" uid=");
                char num[12]; int n=0; uint32_t v=u->uid;
                do { num[n++]=(char)('0'+v%10); v/=10; } while(v && n<11);
                while(n) kputchar(num[--n]);
                print_user_caps(u->capabilities);
                kputs("\n");
            }
        } else if (starts_with(arg, "passwd")) {
            char *name=arg+6; while(*name==' ')name++;
            user_t *target=(*name=='\0')?user_get_by_uid(user_current_uid()):user_get_by_name(name);
            if(!target) kputs("usrmng: unknown user\n");
            else if(!user_is_root() && target->uid!=user_current_uid()) kputs("usrmng: root required\n");
            else {
                char old[96]={0},a[96]={0},b[96]={0}; int ok=1;
                if(target->password_set && target->uid==user_current_uid() && !user_is_root()){
                    read_secret("Current password: ",old,sizeof(old)); ok=user_authenticate(target->uid,old)==0;
                }
                if(ok){
                    read_secret("New password: ",a,sizeof(a)); read_secret("Repeat password: ",b,sizeof(b));
                    if(!streq(a,b)) kputs("usrmng: passwords do not match\n");
                    else if(user_set_password(target->uid,a)==0) kputs("usrmng: password updated (RAM only)\n");
                    else kputs("usrmng: password must be at least 4 characters\n");
                } else kputs("usrmng: authentication failed\n");
                for(int i=0;i<96;i++)old[i]=a[i]=b[i]=0;
            }
        } else if (starts_with(arg,"add ")) {
            if(!command_allowed(USER_CAP_USER_ADMIN,"usrmng add")) { }
            else {
                char *p=arg+4,*name=p; while(*p&&*p!=' ')p++;
                if(!*p) kputs("usage: usrmng add <name> <uid>\n");
                else { *p++=0; while(*p==' ')p++; uint32_t uid=0; while(*p>='0'&&*p<='9'){uid=uid*10+(*p++-'0');}
                    if(user_add(name,uid,uid,"/home/user")==0) kputs("user created\n"); else kputs("user creation failed\n");
                }
            }
        } else if (starts_with(arg, "grant ") || starts_with(arg, "revoke ")) {
            if (!user_is_root()) kputs("usrmng: root required\n");
            else {
                int grant=starts_with(arg,"grant ");
                char *p=arg+(grant?6:7), *name=p;
                while(*p && *p!=' ')p++;
                if(!*p) kputs("usage: usrmng grant|revoke <user> <capability>\n");
                else {
                    *p++=0; while(*p==' ')p++;
                    user_t *u=user_get_by_name(name); uint32_t cap=cap_from_name(p);
                    if(!u || !cap) kputs("usrmng: unknown user or capability\n");
                    else {
                        uint32_t caps=user_get_capabilities(u->uid);
                        caps=grant?(caps|cap):(caps&~cap);
                        user_set_capabilities(u->uid,caps);
                        kputs("usrmng: permissions updated\n");
                    }
                }
            }
        } else kputs("usrmng: list | passwd [user] | add <name> <uid> | grant|revoke <user> <cap>\n");
    }
    else if (streq(cmd_buffer, "exit")) {
        if (user_exit() == 0) kputs("returned to previous user\n");
        else kputs("exit: already at the unprivileged session\n");
    }
    else if (starts_with(cmd_buffer, "su ")) {
        char *name=cmd_buffer+3; user_t *target=user_get_by_name(name);
        if(!target) kputs("su: unknown user\n");
        else { char pass[96]={0}; read_secret("Password: ",pass,sizeof(pass));
            if(user_switch_authenticated(target->uid,pass)==0) kputs("user switched\n");
            else kputs("su: authentication failed\n");
            for(int i=0;i<96;i++)pass[i]=0;
        }
    }
    else if (streq(cmd_buffer, "help")) {
        kputs("Available commands:\n");
        kputs("  help                - show this help\n");
        kputs("  usrmng              - user/password/permission manager\n");
        kputs("  sudo <command>      - run command as root\n");
        kputs("  su <user>           - switch user after password check\n");
        kputs("  exit                - return to previous user\n");
        kputs("  clear               - clear screen\n");
        kputs("  ls                  - list directory (real RAMFS)\n");
        kputs("  cat <file>          - read file content\n");
        kputs("  echo <text>         - print text\n");
        kputs("  cd <dir>            - change directory\n");
        kputs("  mkdir <path>        - create directory\n");
        kputs("  touch <file>        - create empty file\n");
        kputs("  free [-d|-r]        - show disk or RAM info\n");
        kputs("  name [-k|-u|-tu]    - system/user info\n");
        kputs("  reboot              - reboot system\n");
        kputs("  poweroff            - shutdown system via ACPI\n");
    } 
    else if (streq(cmd_buffer, "ls")) {
        int found = 0;
        for(int i = 0; i < MAX_FILES; i++) {
            if(ramfs[i].active) {
                kputs(ramfs[i].name);
                if(ramfs[i].is_dir) kputs("/");
                kputs("   ");
                found = 1;
            }
        }
        if(!found) kputs("(empty)");
        kputs("\n");
    } 
    else if (starts_with(cmd_buffer, "cat ")) {
        const char* filename = cmd_buffer + 4;
        int idx = find_file(filename);
        if(idx != -1 && !ramfs[idx].is_dir) {
            if(ramfs[idx].data[0] != '\0') {
                kputs(ramfs[idx].data);
                kputs("\n");
            } else {
                kputs("(empty file)\n");
            }
        } else {
            kputs("cat: no such file\n");
        }
    } 
    else if (starts_with(cmd_buffer, "echo ")) {
        kputs(cmd_buffer + 5);
        kputs("\n");
    } 
    else if (starts_with(cmd_buffer, "cd ")) {
        const char* target = cmd_buffer + 3;
        if (target[0] != '\0') {
            int idx = find_file(target);
            if(idx != -1 && ramfs[idx].is_dir) {
                int i = 0;
                while(target[i] != '\0' && i < 63) {
                    current_dir[i] = target[i];
                    i++;
                }
                current_dir[i] = '\0';
            } else {
                kputs("cd: no such directory\n");
            }
        }
    } 
    else if (starts_with(cmd_buffer, "mkdir") || starts_with(cmd_buffer, "cdir")) {
        if (!command_allowed(USER_CAP_FILE_WRITE, "mkdir")) goto command_done;
        int offset = starts_with(cmd_buffer, "mkdir") ? 5 : 4;
        const char* arg = cmd_buffer + offset;
        while (*arg == ' ') arg++;
        if (arg[0] == '\0') {
            kputs("mkdir: missing operand\n");
        } else {
            if(create_node(arg, 1)) {
                kputs("Directory created: ");
                kputs(arg);
                kputs("\n");
            } else {
                kputs("mkdir: failed to create directory\n");
            }
        }
    } 
    else if (starts_with(cmd_buffer, "touch ")) {
        if (!command_allowed(USER_CAP_FILE_WRITE, "touch")) goto command_done;
        const char* filename = cmd_buffer + 6;
        if (filename[0] == '\0') {
            kputs("touch: missing file operand\n");
        } else {
            if(create_node(filename, 0)) {
                kputs("File created: ");
                kputs(filename);
                kputs("\n");
            } else {
                kputs("touch: failed (exists or full)\n");
            }
        }
    } 
    else if (streq(cmd_buffer, "free -d")) {
        kputs("Disk Total: 16 KB | Free: 12 KB (RAMFS memory pool)\n");
    } 
    else if (streq(cmd_buffer, "free -r") || streq(cmd_buffer, "free")) {
        kputs("RAM Total: 16384 KB | Used: 512 KB | Free: 15872 KB\n");
    } 
    else if (streq(cmd_buffer, "name") || streq(cmd_buffer, "name -u")) {
        user_t *u = user_get_by_uid(user_current_uid());
        kputs(u ? u->name : "unknown");
        kputs("\n");
    } 
    else if (streq(cmd_buffer, "name -k")) {
        kputs("NextOS Kernel 0.1.0-alpha (i386-freestanding)\n");
    } 
    else if (streq(cmd_buffer, "name -tu")) {
        if (user_is_root()) {
            kputs("root (supervising user)\n");
        } else {
            kputs("regular user (non-root)\n");
        }
    } 
    else if (streq(cmd_buffer, "clear")) {
        kclear();
    } 
    else if (streq(cmd_buffer, "reboot")) {
        if (!command_allowed(USER_CAP_POWER, "reboot")) goto command_done;
        kputs("Rebooting...\n");
        __asm__ volatile ("outb %0, %1" : : "a"((uint8_t)0xFE), "Nd"((uint16_t)0x64));
    } 
    else if (streq(cmd_buffer, "poweroff") || streq(cmd_buffer, "halt")) {
        if (!command_allowed(USER_CAP_POWER, "poweroff")) goto command_done;
        kputs("Sending ACPI power-off signal...\n");
        acpi_poweroff();
    } 
    else {
        kputs("Unknown command: ");
        kputs(cmd_buffer);
        kputs("\nType 'help' for commands.\n");
    }

command_done:
    if (sudo_restore != 0xFFFFFFFFu) user_restore_uid(sudo_restore);
    for (int i = 0; i < 80; i++) cmd_buffer[i] = 0;
    cmd_index = 0;
    user_t *active = user_get_by_uid(user_current_uid());
    if (active) { kputs(active->name); kputs("> "); }
}


static int read_console_line(char *out, int cap) {
    int n=0; uint8_t last=0;
    for (;;) {
        uint8_t sc=inb(0x60);
        if (!sc || sc==last) continue;
        last=sc;
        if (sc & 0x80) continue;
        if (sc==0x1C) { kputchar('\n'); out[n]=0; return n; }
        if (sc==0x0E) { if(n>0){n--;out[n]=0;kputchar('\b');} continue; }
        if(sc<128){ char c=kbd_layout[sc]; if(c>=32&&c<=126&&n+1<cap){out[n++]=c;out[n]=0;kputchar(c);} }
    }
}

static void login_wait(void) {
    char name[64], pass[96];
    while (!user_is_logged_in()) {
        kputs("\nNextOS login\nAvailable users:\n");
        for (unsigned i=0;;i++) {
            user_t *u=user_get_at(i); if(!u) break;
            kputs("  "); kputs(u->name);
            if(!u->password_set) kputs(" (no password)");
            kputchar('\n');
        }
        kputs("login: ");
        read_console_line(name,sizeof(name));
        user_t *u=user_get_by_name(name);
        if(!u){
            wipe_buffer(pass,sizeof(pass));
            kputs("login: unknown user\n");
            continue;
        }
        wipe_buffer(pass,sizeof(pass));
        if(u->password_set) read_secret("Password: ",pass,sizeof(pass));
        if(user_switch_authenticated(u->uid,pass)==0) {
            kputs("Welcome, ");
            if(user_is_logged_in()){kputs(u->name);kputchar('\n');}
        } else {
            kputs("Login incorrect\n");
        }
        /* Wipe the secret on both success and failure before the next prompt. */
        wipe_buffer(pass,sizeof(pass));
    }
}

void terminal_run(void) {
    init_ramfs();
    users_init();
    kputs("NextOS i386 kernel\n");
    kputs("First boot: set the user password with 'usrmng passwd'.\n");
    kputs("Then set root password with 'sudo usrmng passwd root'.\n");
    kputs("user> ");
    uint8_t last_scancode = 0;

    while (1) {
        if (!user_is_logged_in()) { login_wait(); user_t *u=user_get_by_uid(user_current_uid()); if(u){kputs(u->name);kputs("> ");} }
        uint8_t scancode = inb(0x60);
        if (scancode != last_scancode && scancode > 0) {
            last_scancode = scancode;
            
            if (!(scancode & 0x80)) {
                if (scancode == 0x1C) { // Enter
                    execute_command();
                } else if (scancode == 0x0E) { // Backspace
                    if (cmd_index > 0) {
                        cmd_index--;
                        cmd_buffer[cmd_index] = '\0';
                        kputchar('\b');
                    }
                } else {
                    char c = kbd_layout[scancode];
                    if (c && cmd_index < 79) {
                        cmd_buffer[cmd_index++] = c;
                        cmd_buffer[cmd_index] = '\0';
                        kputchar(c);
                    }
                }
            }
        }
    }
}