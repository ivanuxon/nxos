#ifndef NX_PARTITION_H
#define NX_PARTITION_H
#include "blockdev.h"
#include <stdint.h>
#include <stddef.h>

#define PARTITION_MAX 128
#define PARTITION_NAME_MAX 36

typedef enum { PART_SCHEME_NONE=0, PART_SCHEME_MBR, PART_SCHEME_GPT } partition_scheme_t;
typedef struct {
    uint64_t first_lba, sector_count;
    uint8_t type_mbr;
    uint8_t type_guid[16];
    uint8_t unique_guid[16];
    uint8_t bootable;
    char name[PARTITION_NAME_MAX+1];
} partition_t;
typedef struct {
    partition_scheme_t scheme;
    uint32_t count;
    partition_t entries[PARTITION_MAX];
} partition_table_t;

/* Returns 0 on success, -1 for I/O/invalid table, -2 if no table is present. */
int partition_scan(const blockdev_t *dev, partition_table_t *out);
#endif
