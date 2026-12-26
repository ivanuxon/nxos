#ifndef NX_FS_PROBE_H
#define NX_FS_PROBE_H
#include "blockdev.h"
#include <stdint.h>
typedef enum { FS_UNKNOWN=0,FS_EXT=1,FS_NTFS,FS_FAT12,FS_FAT16,FS_FAT32,FS_EXFAT,FS_BTRFS,FS_XFS,FS_ISO9660 } fs_type_t;
fs_type_t fs_probe(const blockdev_t *dev,uint64_t partition_lba,uint64_t partition_sectors);
const char *fs_type_name(fs_type_t type);
#endif
