#include "partition.h"

static uint16_t le16(const uint8_t *p){return (uint16_t)p[0]|((uint16_t)p[1]<<8);}
static uint32_t le32(const uint8_t *p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static uint64_t le64(const uint8_t *p){return (uint64_t)le32(p)|((uint64_t)le32(p+4)<<32);}
static void zero(void *p,size_t n){uint8_t *b=p;while(n--)*b++=0;}
static int read_sector(const blockdev_t *d,uint64_t lba,uint8_t *b){if(!d||!d->read||d->sector_size!=512||lba>=d->sector_count)return -1;return d->read(d->context,lba,1,b)<0?-1:0;}
static uint32_t crc32(const uint8_t *p,size_t n){uint32_t c=0xffffffffu;while(n--){c^=*p++;for(unsigned k=0;k<8;k++)c=(c>>1)^((0u-(c&1u))&0xedb88320u);}return ~c;}
static int guid_zero(const uint8_t *g){for(unsigned i=0;i<16;i++)if(g[i])return 0;return 1;}
static void utf16_name(char *out,const uint8_t *in,size_t units){size_t n=0;for(size_t i=0;i<units&&n<PARTITION_NAME_MAX;i++){uint16_t c=le16(in+i*2);if(!c)break;out[n++]=(c>=32&&c<127)?(char)c:'?';}out[n]=0;}

static uint8_t gpt_entries[65536];
static int scan_gpt(const blockdev_t *d,partition_table_t *o){
    uint8_t h[512],entries[512];
    if(read_sector(d,1,h)<0||h[0]!='E'||h[1]!='F'||h[2]!='I'||h[3]!=' '||h[4]!='P'||h[5]!='A'||h[6]!='R'||h[7]!='T')return -2;
    uint32_t hs=le32(h+12),saved=le32(h+16);if(hs<92||hs>512)return -1;
    uint8_t hc[512];for(unsigned i=0;i<hs;i++)hc[i]=h[i];for(unsigned i=16;i<20;i++)hc[i]=0;if(crc32(hc,hs)!=saved)return -1;
    uint64_t current=le64(h+24),backup=le64(h+32),first=le64(h+40),last=le64(h+48),table_lba=le64(h+72);
    uint32_t n=le32(h+80),esz=le32(h+84),table_crc=le32(h+88);
    if(current!=1||backup>=d->sector_count||first>last||last>=d->sector_count||!n||n>128||esz<128||esz>512||(esz&7))return -1;
    uint64_t bytes=(uint64_t)n*esz,sectors=(bytes+511)/512;if(table_lba>=d->sector_count||sectors>d->sector_count-table_lba||bytes>sizeof(gpt_entries))return -1;
    uint8_t *raw=gpt_entries;size_t copied=0;
    while(copied<bytes){uint64_t lba=table_lba+copied/512;size_t take=bytes-copied;if(take>512)take=512;if(read_sector(d,lba,entries)<0)return -1;for(size_t j=0;j<take;j++)raw[copied+j]=entries[j];copied+=take;}
    if(crc32(raw,(size_t)bytes)!=table_crc)return -1;
    zero(o,sizeof(*o));o->scheme=PART_SCHEME_GPT;
    for(uint32_t i=0;i<n&&o->count<PARTITION_MAX;i++){const uint8_t *e=raw+(size_t)i*esz;if(guid_zero(e))continue;uint64_t a=le64(e+32),b=le64(e+40);if(a>b||a<first||b>last||b>=d->sector_count)continue;partition_t *p=&o->entries[o->count++];p->first_lba=a;p->sector_count=b-a+1;for(unsigned j=0;j<16;j++){p->type_guid[j]=e[j];p->unique_guid[j]=e[16+j];}utf16_name(p->name,e+56,esz>56?(esz-56)/2:0);}
    return 0;
}
int partition_scan(const blockdev_t *d,partition_table_t *o){
    uint8_t mbr[512];if(!d||!o||!d->read||d->sector_size!=512||d->sector_count<1)return -1;
    if(read_sector(d,0,mbr)<0)return -1;
    if(mbr[510]!=0x55||mbr[511]!=0xaa)return -2;
    /* A protective MBR means GPT is authoritative; never silently fall back. */
    for(unsigned i=0;i<4;i++)if(mbr[446+i*16+4]==0xee)return scan_gpt(d,o);
    zero(o,sizeof(*o));o->scheme=PART_SCHEME_MBR;
    for(unsigned i=0;i<4;i++){const uint8_t *e=mbr+446+i*16;uint8_t type=e[4];uint32_t start=le32(e+8),count=le32(e+12);if(!type||!count)continue;if((uint64_t)start>=d->sector_count||(uint64_t)count>d->sector_count-start)continue;partition_t *p=&o->entries[o->count++];p->first_lba=start;p->sector_count=count;p->type_mbr=type;p->bootable=e[0]==0x80;}
    return 0;
}
