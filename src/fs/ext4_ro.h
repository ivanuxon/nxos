#ifndef NX_EXT4_RO_H
#define NX_EXT4_RO_H
#include "blockdev.h"
#include <stdint.h>
#include <stddef.h>

#define EXT4_RO_MAGIC 0xEF53
#define EXT4_RO_NAME_MAX 255

typedef struct {
    blockdev_t dev;
    uint64_t partition_lba;
    uint32_t block_size, blocks_per_group, inodes_per_group;
    uint32_t inode_size, desc_size;
    uint64_t blocks_count;
    uint32_t incompat, ro_compat;
    int mounted;
} ext4_ro_t;

typedef struct {
    uint16_t mode;
    uint32_t uid, gid;
    uint64_t size;
    uint32_t links;
    uint32_t flags;
    uint32_t block[15];
    uint64_t blocks[15];
    uint8_t raw[256];
} ext4_ro_inode_t;

/* Returns 0 on success. No write operation exists in this interface. */
int ext4_ro_mount(ext4_ro_t *fs, const blockdev_t *dev, uint64_t partition_lba);
int ext4_ro_read_inode(ext4_ro_t *fs, uint32_t ino, ext4_ro_inode_t *out);
int ext4_ro_read_file(ext4_ro_t *fs, const ext4_ro_inode_t *inode,
                      uint64_t offset, void *buffer, size_t length);
int ext4_ro_lookup(ext4_ro_t *fs, uint32_t directory_ino,
                   const char *name, uint32_t *result_ino);
int ext4_ro_resolve(ext4_ro_t *fs, const char *absolute_path, uint32_t *result_ino);

#endif
