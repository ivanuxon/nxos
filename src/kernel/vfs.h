#ifndef VFS_H
#define VFS_H

#include <stddef.h>
#include <stdint.h>

#define VFS_MAX_NODES    128
#define VFS_NAME_MAX     63
#define VFS_FILE_CAP     65536

typedef enum {
    VFS_NODE_NONE = 0,
    VFS_NODE_DIR,
    VFS_NODE_FILE
} vfs_node_type_t;

typedef struct {
    int used;
    vfs_node_type_t type;
    int parent;
    char name[VFS_NAME_MAX + 1];
    size_t size;
    uint8_t data[VFS_FILE_CAP];
} vfs_node_t;

void vfs_init(void);
int vfs_mkdir(int parent, const char *name);
int vfs_create_file(int parent, const char *name);
int vfs_find(int parent, const char *name);
int vfs_write(int node_idx, size_t offset, const void *buf, size_t len, int truncate);
int vfs_read(int node_idx, size_t offset, void *buf, size_t len);
int vfs_remove(int node_idx);
void vfs_print_dir(int dir_idx, void (*out_puts)(const char *));

#endif
