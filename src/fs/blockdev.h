#ifndef NX_BLOCKDEV_H
#define NX_BLOCKDEV_H
#include <stdint.h>
#include <stddef.h>

#define BLOCKDEV_MAX 8
#define BLOCKDEV_NAME_MAX 15

/* Read-only block device contract. read() transfers 512-byte sectors. */
typedef int (*blockdev_read_fn)(void *context, uint64_t lba, uint32_t count, void *buffer);
typedef struct {
    blockdev_read_fn read;
    void *context;
    uint64_t sector_count;
    uint32_t sector_size; /* currently must be 512 */
} blockdev_t;

typedef struct {
    char name[BLOCKDEV_NAME_MAX + 1];
    blockdev_t device;
} blockdev_entry_t;

/* Registry is populated only by real hardware backends after successful init. */
int blockdev_register(const char *name, const blockdev_t *device);
size_t blockdev_count(void);
const blockdev_entry_t *blockdev_get(size_t index);

#endif
