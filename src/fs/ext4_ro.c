#include "ext4_ro.h"

#define EXT4_FEATURE_INCOMPAT_FILETYPE 0x0002u
#define EXT4_FEATURE_INCOMPAT_EXTENTS  0x0040u
#define EXT4_FEATURE_INCOMPAT_64BIT    0x0080u
#define EXT4_FEATURE_INCOMPAT_FLEX_BG  0x0200u
#define EXT4_EXTENTS_FL                0x00080000u
#define EXT4_S_IFMT                    0xF000u
#define EXT4_S_IFDIR                   0x4000u
#define EXT4_S_IFREG                   0x8000u

static uint16_t rd16(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1]<<8) | ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24); }
static void zero_bytes(void *p, size_t n) { uint8_t *b=p; while(n--) *b++=0; }
static int str_equal_n(const char *a, const uint8_t *b, size_t n) { size_t i=0; while(i<n && a[i] && (uint8_t)a[i]==b[i]) i++; return i==n && a[i]=='\0'; }

static int read_bytes(ext4_ro_t *fs, uint64_t byte_off, void *dst, size_t len) {
    uint8_t sector[512]; uint8_t *out=(uint8_t *)dst;
    if (!fs || !fs->dev.read || !dst || fs->dev.sector_size != 512) return -1;
    while (len) {
        uint64_t lba=fs->partition_lba + byte_off/512;
        size_t in= (size_t)(byte_off%512), take=512-in;
        if (take>len) take=len;
        if (lba < fs->partition_lba || lba >= fs->dev.sector_count) return -1;
        if (fs->dev.read(fs->dev.context,lba,1,sector)<0) return -1;
        for(size_t i=0;i<take;i++) out[i]=sector[in+i];
        out+=take; byte_off+=take; len-=take;
    }
    return 0;
}
static int read_block(ext4_ro_t *fs,uint64_t block,void *buf) {
    if (block>=fs->blocks_count) return -1;
    return read_bytes(fs,block*(uint64_t)fs->block_size,buf,fs->block_size);
}

int ext4_ro_mount(ext4_ro_t *fs,const blockdev_t *dev,uint64_t part_lba) {
    uint8_t sb[1024]; uint32_t log, rev;
    if(!fs||!dev||!dev->read||dev->sector_size!=512) return -1;
    zero_bytes(fs,sizeof(*fs)); fs->dev=*dev; fs->partition_lba=part_lba;
    if(read_bytes(fs,1024,sb,sizeof(sb))<0 || rd16(sb+56)!=EXT4_RO_MAGIC) return -2;
    log=rd32(sb+24); if(log>2) return -3;
    fs->block_size=1024u<<log;
    fs->blocks_count=rd32(sb+4);
    fs->blocks_per_group=rd32(sb+32); fs->inodes_per_group=rd32(sb+40);
    rev=rd32(sb+76); fs->inode_size=(rev?rd16(sb+88):128);
    fs->incompat=rd32(sb+96); fs->ro_compat=rd32(sb+100);
    if(fs->incompat & ~(EXT4_FEATURE_INCOMPAT_FILETYPE|EXT4_FEATURE_INCOMPAT_EXTENTS|EXT4_FEATURE_INCOMPAT_64BIT|EXT4_FEATURE_INCOMPAT_FLEX_BG)) return -4;
    if(!(fs->incompat & EXT4_FEATURE_INCOMPAT_EXTENTS) || !fs->blocks_per_group || !fs->inodes_per_group || fs->inode_size<128 || fs->inode_size>256) return -5;
    if(fs->incompat & EXT4_FEATURE_INCOMPAT_64BIT) fs->blocks_count |= (uint64_t)rd32(sb+336)<<32;
    fs->desc_size=(fs->incompat & EXT4_FEATURE_INCOMPAT_64BIT)?rd16(sb+254):32;
    if(fs->desc_size<32 || fs->desc_size>64) return -6;
    if(part_lba>=dev->sector_count || fs->blocks_count==0 ||
       fs->blocks_count > ((dev->sector_count-part_lba)*512ull)/fs->block_size) return -7;
    fs->mounted=1; return 0;
}

static int inode_location(ext4_ro_t *fs,uint32_t ino,uint64_t *byte_off) {
    uint64_t group,index,gdt_block; uint8_t gd[64];
    if(!fs||!fs->mounted||ino==0) return -1;
    group=(ino-1)/fs->inodes_per_group; index=(ino-1)%fs->inodes_per_group;
    gdt_block=(fs->block_size==1024)?2:1;
    if(read_block(fs,gdt_block,gd)<0) return -1;
    /* Group descriptor table may span blocks. */
    uint64_t gd_off=gdt_block*(uint64_t)fs->block_size+group*fs->desc_size;
    if(read_bytes(fs,gd_off,gd,fs->desc_size)<0) return -1;
    uint64_t table=rd32(gd+8);
    if(fs->desc_size>=64) table|=(uint64_t)rd32(gd+40)<<32;
    *byte_off=table*(uint64_t)fs->block_size+index*fs->inode_size;
    return 0;
}

int ext4_ro_read_inode(ext4_ro_t *fs,uint32_t ino,ext4_ro_inode_t *out) {
    uint64_t off; uint8_t raw[256];
    if(!out||inode_location(fs,ino,&off)<0||read_bytes(fs,off,raw,fs->inode_size)<0) return -1;
    zero_bytes(out,sizeof(*out));
    out->mode=rd16(raw); out->uid=rd16(raw+2); out->size=rd32(raw+4);
    out->gid=rd16(raw+24); out->links=rd16(raw+26); out->flags=rd32(raw+32);
    for(int i=0;i<15;i++) out->block[i]=rd32(raw+40+i*4);
    if(fs->inode_size>=256) out->size|=(uint64_t)rd32(raw+108)<<32;
    for(size_t i=0;i<fs->inode_size;i++) out->raw[i]=raw[i];
    if((out->mode&EXT4_S_IFMT)!=EXT4_S_IFDIR && (out->mode&EXT4_S_IFMT)!=EXT4_S_IFREG) return -2;
    if(!(out->flags&EXT4_EXTENTS_FL)) return -3;
    return 0;
}

/* Resolve a logical file block through extent nodes, with a strict depth cap. */
static int extent_walk(ext4_ro_t *fs, const uint8_t *node, uint32_t logical,
                       unsigned expected_depth, uint64_t *physical) {
    uint16_t entries=rd16(node+2), depth=rd16(node+6);
    if(rd16(node)!=0xF30A || depth!=expected_depth || depth>2 ||
       entries>(fs->block_size-12)/12) return -1;
    if(depth==0) {
        for(uint16_t i=0;i<entries;i++) {
            const uint8_t *e=node+12+i*12;
            uint32_t first=rd32(e); uint16_t len=rd16(e+4)&0x7fff;
            uint64_t start=rd32(e+8)|((uint64_t)rd16(e+6)<<32);
            if(logical>=first && (uint64_t)logical<(uint64_t)first+len) {
                *physical=start+(logical-first); return 0;
            }
        }
        return 1; /* sparse/unallocated extent */
    }
    const uint8_t *chosen=0;
    for(uint16_t i=0;i<entries;i++) {
        const uint8_t *e=node+12+i*12;
        if(rd32(e)<=logical) chosen=e; else break;
    }
    if(!chosen) return 1;
    uint64_t child=rd32(chosen+4)|((uint64_t)rd16(chosen+8)<<32);
    uint8_t child_node[4096];
    if(fs->block_size>sizeof(child_node) || read_block(fs,child,child_node)<0) return -1;
    return extent_walk(fs,child_node,logical,expected_depth-1,physical);
}
static int extent_map(ext4_ro_t *fs,const ext4_ro_inode_t *ino,uint32_t logical,uint64_t *physical) {
    const uint8_t *root=ino->raw+40;
    if(rd16(root)!=0xF30A) return -1;
    return extent_walk(fs,root,logical,rd16(root+6),physical);
}

int ext4_ro_read_file(ext4_ro_t *fs,const ext4_ro_inode_t *inode,uint64_t offset,void *buffer,size_t length) {
    uint8_t blockbuf[4096]; uint8_t *dst=buffer; size_t done=0;
    if(!fs||!fs->mounted||!inode||!buffer||(((inode->mode&EXT4_S_IFMT)!=EXT4_S_IFREG)&&((inode->mode&EXT4_S_IFMT)!=EXT4_S_IFDIR))) return -1;
    if(offset>=inode->size) return 0;
    if(length>inode->size-offset) length=(size_t)(inode->size-offset);
    if(fs->block_size>sizeof(blockbuf))return -1;
    while(done<length){uint64_t pos=offset+done;uint32_t logical=(uint32_t)(pos/fs->block_size);size_t in=(size_t)(pos%fs->block_size),take=fs->block_size-in;uint64_t physical;
        if(take>length-done)take=length-done;
        int m=extent_map(fs,inode,logical,&physical); if(m<0)return -1;
        if(m==1)zero_bytes(dst+done,take); else {if(read_block(fs,physical,blockbuf)<0)return -1;for(size_t i=0;i<take;i++)dst[done+i]=blockbuf[in+i];}
        done+=take;
    }
    return (int)done;
}

int ext4_ro_lookup(ext4_ro_t *fs,uint32_t dir_ino,const char *name,uint32_t *result) {
    ext4_ro_inode_t dir; uint8_t buf[4096]; uint64_t off=0;
    if(!name||!result||ext4_ro_read_inode(fs,dir_ino,&dir)<0||(dir.mode&EXT4_S_IFMT)!=EXT4_S_IFDIR)return -1;
    while(off<dir.size){size_t n=(size_t)((dir.size-off)>sizeof(buf)?sizeof(buf):(dir.size-off));int got=ext4_ro_read_file(fs,&dir,off,buf,n);if(got<0)return -1;
        size_t p=0;while(p+8<=(size_t)got){uint32_t ino=rd32(buf+p);uint16_t rec=rd16(buf+p+4);uint8_t namelen=(fs->incompat&EXT4_FEATURE_INCOMPAT_FILETYPE)?buf[p+6]:(uint8_t)rd16(buf+p+6);if(rec<8||p+rec>(size_t)got||namelen>rec-8)return -1;if(ino&&str_equal_n(name,buf+p+8,namelen)){*result=ino;return 0;}p+=rec;}
        if(got==0) break;
        off+=(uint64_t)got;
    }return -2;
}

int ext4_ro_resolve(ext4_ro_t *fs,const char *path,uint32_t *result) {
    uint32_t cur=2; char name[256]; size_t i=0;
    if(!path||path[0]!='/'||!result)return -1;
    while(*path=='/')path++;
    while(*path){size_t n=0;while(path[i]&&path[i]!='/'){if(n>=255)return -1;name[n++]=path[i++];}name[n]=0;while(path[i]=='/')i++;if(n){uint32_t next;if(ext4_ro_lookup(fs,cur,name,&next)<0)return -2;cur=next;}path+=i;i=0;}
    *result=cur;return 0;
}
