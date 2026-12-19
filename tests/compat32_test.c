#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../src/compat/elf32.h"

typedef struct __attribute__((packed)) {
    uint8_t ident[16]; uint16_t type, machine; uint32_t version, entry, phoff, shoff, flags;
    uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
} ehdr_t;
typedef struct __attribute__((packed)) {
    uint32_t type, offset, vaddr, paddr, filesz, memsz, flags, align;
} phdr_t;

int main(void) {
    uint8_t image[256]; memset(image, 0, sizeof(image));
    ehdr_t *e = (ehdr_t *)image;
    e->ident[0]=0x7f; e->ident[1]='E'; e->ident[2]='L'; e->ident[3]='F';
    e->ident[4]=1; e->ident[5]=1; e->ident[6]=1;
    e->type=2; e->machine=3; e->version=1; e->entry=0x08048008;
    e->phoff=sizeof(ehdr_t); e->ehsize=sizeof(ehdr_t); e->phentsize=sizeof(phdr_t); e->phnum=1;
    phdr_t *p=(phdr_t *)(image+e->phoff);
    p->type=1; p->offset=128; p->vaddr=0x08048000; p->filesz=16; p->memsz=32; p->flags=5; p->align=1;
    elf32_info_t info;
#if defined(__x86_64__)
    assert(compat32_cpu_supported() == 1);
#endif
    assert(elf32_validate(image,sizeof(image),&info)==ELF32_OK);
    assert(info.entry==0x08048008 && info.load_segment_count==1);
    assert(elf32_validate(image,20,&info)==ELF32_ERR_TRUNCATED);
    e->ident[4]=2; assert(elf32_validate(image,sizeof(image),&info)==ELF32_ERR_CLASS);
    e->ident[4]=1; p->offset=250; p->filesz=16; assert(elf32_validate(image,sizeof(image),&info)==ELF32_ERR_SEGMENT);
    puts("compat32 ELF32 validation tests: PASS");
    return 0;
}
