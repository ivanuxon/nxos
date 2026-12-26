#include "vfs.h"

static vfs_node_t g_nodes[VFS_MAX_NODES];

static int str_eq(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b) {
        if (*a != *b) return 0;
        a++;
        b++;
    }
    return *a == *b;
}

static void str_copy_max(char *dst, const char *src, size_t max_len) {
    size_t i = 0;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    while (src[i] && i < max_len) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static void mem_copy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0; i < n; i++) {
        d[i] = s[i];
    }
}

static int alloc_node(void) {
    for (int i = 1; i < VFS_MAX_NODES; i++) {
        if (!g_nodes[i].used) {
            for (size_t b = 0; b < sizeof(vfs_node_t); b++) {
                ((uint8_t *)&g_nodes[i])[b] = 0;
            }
            g_nodes[i].used = 1;
            return i;
        }
    }
    return -1;
}

void vfs_init(void) {
    for (int i = 0; i < VFS_MAX_NODES; i++) {
        g_nodes[i].used = 0;
        g_nodes[i].type = VFS_NODE_NONE;
        g_nodes[i].parent = -1;
        g_nodes[i].name[0] = '\0';
        g_nodes[i].size = 0;
    }

    /* Узел 0 — корень '/' */
    g_nodes[0].used = 1;
    g_nodes[0].type = VFS_NODE_DIR;
    g_nodes[0].parent = -1;
    str_copy_max(g_nodes[0].name, "/", VFS_NAME_MAX);

    /* NXFS: native NextOS namespace. Names are case-sensitive. */
    const char *dirs[] = {"Core", "System", "Hardware", "Users", "Programs",
                          "Libraries", "Devices", "Runtime", "Storage", "Logs",
                          "Temporary", "Boot"};
    for (size_t i = 0; i < sizeof(dirs) / sizeof(dirs[0]); ++i) vfs_mkdir(0, dirs[i]);

    int users = vfs_find(0, "Users");
    if (users >= 0) {
        vfs_mkdir(users, "root");
        vfs_mkdir(users, "user");
        vfs_mkdir(users, "ivanux");
    }
    const char *subdirs[] = {"Config", "Services", "State"};
    int system = vfs_find(0, "System");
    if (system >= 0) for (size_t i = 0; i < sizeof(subdirs) / sizeof(subdirs[0]); ++i) vfs_mkdir(system, subdirs[i]);
    int core = vfs_find(0, "Core");
    if (core >= 0) { vfs_mkdir(core, "Kernel"); vfs_mkdir(core, "Modules"); }
    int hardware = vfs_find(0, "Hardware");
    if (hardware >= 0) { vfs_mkdir(hardware, "Drivers"); vfs_mkdir(hardware, "Firmware"); }
    int logs = vfs_find(0, "Logs");
    if (logs >= 0) {
        int readme = vfs_create_file(logs, "nextos-release.txt");
        if (readme >= 0) {
            const char *msg = "NextOS Horizon\nGarmonyKernel\nNXFS namespace\n";
            size_t len = 0; while (msg[len]) len++;
            vfs_write(readme, 0, msg, len, 1);
        }
    }

}

int vfs_find(int parent, const char *name) {
    if (parent < 0 || parent >= VFS_MAX_NODES || !g_nodes[parent].used) {
        return -1;
    }
    if (str_eq(name, "/")) return 0;
    if (str_eq(name, ".")) return parent;
    if (str_eq(name, "..")) {
        return g_nodes[parent].parent >= 0 ? g_nodes[parent].parent : 0;
    }

    for (int i = 0; i < VFS_MAX_NODES; i++) {
        if (g_nodes[i].used && g_nodes[i].parent == parent && str_eq(g_nodes[i].name, name)) {
            return i;
        }
    }
    return -1;
}

static int protected_root_name(const char *n) {
    /* User-owned data lives only under /Users and /Temporary. */
    return str_eq(n,"Core") || str_eq(n,"System") || str_eq(n,"Hardware") || str_eq(n,"Users") ||
           str_eq(n,"Programs") || str_eq(n,"Libraries") || str_eq(n,"Devices") ||
           str_eq(n,"Runtime") || str_eq(n,"Storage") || str_eq(n,"Logs") ||
           str_eq(n,"Boot");
}

int vfs_is_system_protected(int idx) {
    if (idx < 0 || idx >= VFS_MAX_NODES || !g_nodes[idx].used) return 0;
    while (idx > 0) {
        if (g_nodes[idx].parent == 0 && protected_root_name(g_nodes[idx].name)) return 1;
        idx = g_nodes[idx].parent;
        if (idx < 0) break;
    }
    return 0;
}

int vfs_resolve_path(int cwd, const char *path) {
    if (!path || !path[0]) return -1;
    int cur = path[0] == '/' ? 0 : cwd;
    char part[VFS_NAME_MAX + 1];
    size_t i = 0;
    while (path[i]) {
        while (path[i] == '/') i++;
        if (!path[i]) break;
        size_t n = 0;
        while (path[i] && path[i] != '/') {
            if (n < VFS_NAME_MAX) part[n++] = path[i];
            i++;
        }
        part[n] = 0;
        if (str_eq(part, ".")) continue;
        if (str_eq(part, "..")) { cur = vfs_find(cur, ".."); continue; }
        cur = vfs_find(cur, part);
        if (cur < 0) return -1;
    }
    return cur;
}

static int remove_tree(int idx) {
    if (idx <= 0 || idx >= VFS_MAX_NODES || !g_nodes[idx].used) return -1;
    if (g_nodes[idx].type == VFS_NODE_DIR) {
        for (;;) {
            int child = -1;
            for (int i = 1; i < VFS_MAX_NODES; ++i)
                if (g_nodes[i].used && g_nodes[i].parent == idx) { child = i; break; }
            if (child < 0) break;
            if (remove_tree(child) < 0) return -1;
        }
    }
    g_nodes[idx].used = 0; g_nodes[idx].type = VFS_NODE_NONE; g_nodes[idx].size = 0;
    return 0;
}

int vfs_remove_recursive(int idx) { return remove_tree(idx); }

int vfs_mkdir(int parent, const char *name) {
    if (!name || name[0] == '\0') return -1;
    if (vfs_find(parent, name) >= 0) return -1;
    int idx = alloc_node();
    if (idx < 0) return -1;

    g_nodes[idx].type = VFS_NODE_DIR;
    g_nodes[idx].parent = parent;
    str_copy_max(g_nodes[idx].name, name, VFS_NAME_MAX);
    return idx;
}

int vfs_create_file(int parent, const char *name) {
    if (!name || name[0] == '\0') return -1;
    int existing = vfs_find(parent, name);
    if (existing >= 0) return existing;

    int idx = alloc_node();
    if (idx < 0) return -1;

    g_nodes[idx].type = VFS_NODE_FILE;
    g_nodes[idx].parent = parent;
    str_copy_max(g_nodes[idx].name, name, VFS_NAME_MAX);
    g_nodes[idx].size = 0;
    return idx;
}

int vfs_write(int node_idx, size_t offset, const void *buf, size_t len, int truncate) {
    if (node_idx < 0 || node_idx >= VFS_MAX_NODES || !g_nodes[node_idx].used) return -1;
    if (g_nodes[node_idx].type != VFS_NODE_FILE || !buf) return -1;

    if (truncate) {
        g_nodes[node_idx].size = 0;
        offset = 0;
    }

    if (offset > VFS_FILE_CAP) return -1;
    if (offset + len > VFS_FILE_CAP) {
        len = VFS_FILE_CAP - offset;
    }

    mem_copy(g_nodes[node_idx].data + offset, buf, len);
    if (offset + len > g_nodes[node_idx].size) {
        g_nodes[node_idx].size = offset + len;
    }
    return (int)len;
}

int vfs_read(int node_idx, size_t offset, void *buf, size_t len) {
    if (node_idx < 0 || node_idx >= VFS_MAX_NODES || !g_nodes[node_idx].used) return -1;
    if (g_nodes[node_idx].type != VFS_NODE_FILE || !buf) return -1;
    if (offset >= g_nodes[node_idx].size) return 0;

    size_t avail = g_nodes[node_idx].size - offset;
    if (len > avail) len = avail;

    mem_copy(buf, g_nodes[node_idx].data + offset, len);
    return (int)len;
}

int vfs_remove(int node_idx) {
    if (node_idx <= 0 || node_idx >= VFS_MAX_NODES || !g_nodes[node_idx].used) return -1;

    if (g_nodes[node_idx].type == VFS_NODE_DIR) {
        for (int i = 0; i < VFS_MAX_NODES; i++) {
            if (g_nodes[i].used && g_nodes[i].parent == node_idx) {
                return -2; /* Папка не пуста */
            }
        }
    }

    g_nodes[node_idx].used = 0;
    g_nodes[node_idx].type = VFS_NODE_NONE;
    g_nodes[node_idx].size = 0;
    return 0;
}

void vfs_print_dir(int dir_idx, void (*out_puts)(const char *)) {
    if (!out_puts || dir_idx < 0 || dir_idx >= VFS_MAX_NODES || !g_nodes[dir_idx].used) return;
    if (g_nodes[dir_idx].type != VFS_NODE_DIR) return;

    for (int i = 0; i < VFS_MAX_NODES; i++) {
        if (g_nodes[i].used && g_nodes[i].parent == dir_idx) {
            out_puts(g_nodes[i].type == VFS_NODE_DIR ? "[DIR]  " : "[FILE] ");
            out_puts(g_nodes[i].name);
            out_puts("\n");
        }
    }
}

void vfs_print_dir_long(int dir_idx, void (*out_puts)(const char *)) {
    if (!out_puts || dir_idx < 0 || dir_idx >= VFS_MAX_NODES || !g_nodes[dir_idx].used || g_nodes[dir_idx].type != VFS_NODE_DIR) return;
    for (int i = 0; i < VFS_MAX_NODES; ++i) if (g_nodes[i].used && g_nodes[i].parent == dir_idx) {
        out_puts(g_nodes[i].type == VFS_NODE_DIR ? "d--  " : "-rw  ");
        out_puts(g_nodes[i].name); out_puts("  ");
        out_puts(vfs_is_system_protected(i) ? "[SYSTEM]" : "[USER]"); out_puts("\n");
    }
}


int vfs_get_path(int node_idx, char *out, size_t out_cap) {
    if (!out || out_cap < 2 || node_idx < 0 || node_idx >= VFS_MAX_NODES || !g_nodes[node_idx].used) return -1;
    if (node_idx == 0) { out[0] = '/'; out[1] = '\0'; return 0; }
    int chain[VFS_MAX_NODES]; size_t count = 0, needed = 1;
    int cur = node_idx;
    while (cur > 0 && count < VFS_MAX_NODES) {
        chain[count++] = cur;
        needed += 1;
        size_t n = 0; while (g_nodes[cur].name[n]) n++;
        needed += n;
        cur = g_nodes[cur].parent;
        if (cur < 0) return -1;
    }
    if (needed + 1 > out_cap) return -1;
    size_t pos = 0; out[pos++] = '/';
    while (count) {
        int idx = chain[--count];
        size_t n = 0; while (g_nodes[idx].name[n]) { out[pos++] = g_nodes[idx].name[n]; n++; }
        if (count) out[pos++] = '/';
    }
    out[pos] = '\0';
    return (int)pos;
}
