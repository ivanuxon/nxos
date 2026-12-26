#include "probe.h"
static int rd(const blockdev_t*d,uint64_t base,uint64_t part_sectors,uint64_t off,void*out,size_t n){uint8_t sec[512];uint8_t*p=out;if(!d||!d->read||d->sector_size!=512)return -1;while(n){uint64_t rel=off/512,lba=base+rel;if(rel>=part_sectors||rel>=d->sector_count||lba<base||lba>=d->sector_count||rel>=UINT64_MAX/512)return -1;size_t at=off%512,k=n<512-at?n:512-at;if(d->read(d->context,lba,1,sec)<0)return -1;for(size_t i=0;i<k;i++)p[i]=sec[at+i];p+=k;off+=k;n-=k;}return 0;}
static int eq(const uint8_t*a,const char*b,size_t n){for(size_t i=0;i<n;i++)if(a[i]!=(uint8_t)b[i])return 0;return 1;}
fs_type_t fs_probe(const blockdev_t*d,uint64_t lba,uint64_t count){uint8_t b[512];if(!d||!count||lba>=d->sector_count||count>d->sector_count-lba)return FS_UNKNOWN;
 if(rd(d,lba,count,0,b,512)<0)return FS_UNKNOWN;
 if(eq(b+3,"NTFS    ",8))return FS_NTFS;
 if(eq(b+3,"EXFAT   ",8))return FS_EXFAT;
 if(eq(b+54,"FAT12   ",8))return FS_FAT12;
 if(eq(b+54,"FAT16   ",8))return FS_FAT16;
 if(eq(b+82,"FAT32   ",8))return FS_FAT32;
 if(count>128){if(rd(d,lba,count,65536,b,512)==0&&eq(b+0x40,"_BHRfS_M",8))return FS_BTRFS;}
 if(eq(b,"XFSB",4))return FS_XFS;
 if(count>2&&rd(d,lba,count,16*2048,b,512)==0&&eq(b+1,"CD001",5))return FS_ISO9660;
 uint8_t sb[1024];if(rd(d,lba,count,1024,sb,sizeof(sb))==0&&sb[56]==0x53&&sb[57]==0xef)return FS_EXT;
 return FS_UNKNOWN;}
const char *fs_type_name(fs_type_t t){switch(t){case FS_EXT:return "ext2/3/4";case FS_NTFS:return "NTFS";case FS_FAT12:return "FAT12";case FS_FAT16:return "FAT16";case FS_FAT32:return "FAT32";case FS_EXFAT:return "exFAT";case FS_BTRFS:return "Btrfs";case FS_XFS:return "XFS";case FS_ISO9660:return "ISO9660";default:return "unknown";}}
