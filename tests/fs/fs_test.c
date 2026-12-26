#include "partition.h"
#include "probe.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define SECTORS 256
static unsigned char disk[SECTORS][512];
static int memread(void *ctx,uint64_t lba,uint32_t count,void *buf){(void)ctx;if(lba>=SECTORS||count>SECTORS-lba)return -1;memcpy(buf,disk[lba],count*512);return 0;}
static void put32(unsigned char*p,unsigned v){p[0]=v;p[1]=v>>8;p[2]=v>>16;p[3]=v>>24;}
static void put64(unsigned char*p,unsigned long long v){put32(p,(unsigned)v);put32(p+4,(unsigned)(v>>32));}
static unsigned crc32(const unsigned char*p,size_t n){unsigned c=0xffffffffu;while(n--){c^=*p++;for(int k=0;k<8;k++)c=(c>>1)^((0u-(c&1u))&0xedb88320u);}return ~c;}
static int check(int ok,const char *name){if(!ok){printf("FAIL: %s\n",name);return 1;}printf("PASS: %s\n",name);return 0;}
int main(void){int e=0;blockdev_t d={memread,0,SECTORS,512};partition_table_t pt;
 disk[0][510]=0x55;disk[0][511]=0xaa;disk[0][446+4]=0x83;put32(disk[0]+446+8,8);put32(disk[0]+446+12,100);
 e+=check(partition_scan(&d,&pt)==0&&pt.scheme==PART_SCHEME_MBR&&pt.count==1&&pt.entries[0].first_lba==8&&pt.entries[0].sector_count==100,"MBR primary partition scan");
 memcpy(&disk[8][3],"NTFS    ",8);e+=check(fs_probe(&d,8,100)==FS_NTFS,"NTFS signature detection");
 memset(disk[8],0,512);memcpy(&disk[8][82],"FAT32   ",8);e+=check(fs_probe(&d,8,100)==FS_FAT32,"FAT32 signature detection");
 memset(disk[8],0,512);disk[10][56]=0x53;disk[10][57]=0xef;e+=check(fs_probe(&d,8,100)==FS_EXT,"ext superblock magic detection");
 e+=check(fs_probe(&d,250,20)==FS_UNKNOWN,"partition bounds validation");
 /* A minimal valid GPT with one Linux filesystem partition. */
 memset(disk,0,sizeof(disk));disk[0][510]=0x55;disk[0][511]=0xaa;disk[0][446+4]=0xee;put32(disk[0]+446+8,1);put32(disk[0]+446+12,SECTORS-1);
 unsigned char *g=disk[1];memcpy(g,"EFI PART",8);put32(g+8,0x00010000);put32(g+12,92);put64(g+24,1);put64(g+32,SECTORS-1);put64(g+40,34);put64(g+48,SECTORS-2);put64(g+72,2);put32(g+80,1);put32(g+84,128);
 unsigned char *entry=disk[2];entry[0]=0x28;entry[16]=0x11;put64(entry+32,40);put64(entry+40,80);entry[56]='D';entry[58]='a';entry[60]='t';entry[62]='a';put32(g+88,crc32(entry,128));unsigned char gh[512];memcpy(gh,g,512);memset(gh+16,0,4);put32(g+16,crc32(gh,92));
 e+=check(partition_scan(&d,&pt)==0&&pt.scheme==PART_SCHEME_GPT&&pt.count==1&&pt.entries[0].first_lba==40&&pt.entries[0].sector_count==41,"GPT header and entry CRC validation");
 return e?1:0;}
