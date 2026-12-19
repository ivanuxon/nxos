#include "elf32.h"

#define ELFCLASS32 1u
#define ELFDATA2LSB 1u
#define EV_CURRENT 1u
#define EM_386 3u
#define ET_EXEC 2u
#define PT_LOAD 1u
#define PF_X 1u

#if defined(__GNUC__)
#define PACKED __attribute__((packed))
#else
#define PACKED
#endif

typedef struct PACKED {
    uint8_t ident[16];
    uint16_t type;
    uint16_t machine;
    uint32_t version;
    uint32_t entry;
    uint32_t phoff;
    uint32_t shoff;
    uint32_t flags;
    uint16_t ehsize;
    uint16_t phentsize;
    uint16_t phnum;
    uint16_t shentsize;
    uint16_t shnum;
    uint16_t shstrndx;
} elf32_ehdr_t;

typedef struct PACKED {
    uint32_t type;
    uint32_t offset;
    uint32_t vaddr;
    uint32_t paddr;
    uint32_t filesz;
    uint32_t memsz;
    uint32_t flags;
    uint32_t align;
} elf32_phdr_t;

static int range_ok(size_t total, uint32_t offset, uint32_t length) {
    return (size_t)offset <= total && (size_t)length <= total - (size_t)offset;
}

elf32_status_t elf32_validate(const void *image, size_t image_size, elf32_info_t *info) {
    if (!image) return ELF32_ERR_NULL;
    if (image_size < sizeof(elf32_ehdr_t)) return ELF32_ERR_TRUNCATED;

    const uint8_t *bytes = (const uint8_t *)image;
    const elf32_ehdr_t *eh = (const elf32_ehdr_t *)image;
    if (bytes[0] != 0x7f || bytes[1] != 'E' || bytes[2] != 'L' || bytes[3] != 'F')
        return ELF32_ERR_MAGIC;
    if (eh->ident[4] != ELFCLASS32) return ELF32_ERR_CLASS;
    if (eh->ident[5] != ELFDATA2LSB || eh->ident[6] != EV_CURRENT)
        return ELF32_ERR_ENDIAN;
    if (eh->machine != EM_386) return ELF32_ERR_MACHINE;
    if (eh->type != ET_EXEC) return ELF32_ERR_TYPE;
    if (eh->version != EV_CURRENT || eh->ehsize != sizeof(elf32_ehdr_t))
        return ELF32_ERR_HEADER;
    if (eh->phentsize != sizeof(elf32_phdr_t) || eh->phnum == 0 ||
        eh->phnum > ELF32_MAX_PROGRAM_HEADERS)
        return ELF32_ERR_PROGRAM_HEADERS;

    uint32_t ph_bytes = (uint32_t)eh->phnum * (uint32_t)sizeof(elf32_phdr_t);
    if (!range_ok(image_size, eh->phoff, ph_bytes)) return ELF32_ERR_PROGRAM_HEADERS;

    const elf32_phdr_t *ph = (const elf32_phdr_t *)(bytes + eh->phoff);
    uint16_t loads = 0;
    uint32_t low = 0xffffffffu, high = 0;
    int entry_is_executable = 0;

    for (uint16_t i = 0; i < eh->phnum; ++i) {
        if (ph[i].type != PT_LOAD) continue;
        if (ph[i].filesz > ph[i].memsz ||
            !range_ok(image_size, ph[i].offset, ph[i].filesz) ||
            ph[i].vaddr > 0xffffffffu - ph[i].memsz)
            return ELF32_ERR_SEGMENT;
        if (ph[i].align > 1u && ((ph[i].align & (ph[i].align - 1u)) != 0u))
            return ELF32_ERR_SEGMENT;
        if (ph[i].align > 1u && ((ph[i].vaddr - ph[i].offset) & (ph[i].align - 1u)) != 0u)
            return ELF32_ERR_SEGMENT;
        if (ph[i].memsz == 0) continue;
        uint32_t end = ph[i].vaddr + ph[i].memsz;
        if (ph[i].vaddr < low) low = ph[i].vaddr;
        if (end > high) high = end;
        if ((ph[i].flags & PF_X) && eh->entry >= ph[i].vaddr && eh->entry < end)
            entry_is_executable = 1;
        ++loads;
    }

    if (loads == 0) return ELF32_ERR_SEGMENT;
    if (!entry_is_executable) return ELF32_ERR_ENTRY;
    if (info) {
        info->entry = eh->entry;
        info->program_header_count = eh->phnum;
        info->load_segment_count = loads;
        info->lowest_address = low;
        info->highest_address = high;
    }
    return ELF32_OK;
}

const char *elf32_status_string(elf32_status_t status) {
    switch (status) {
        case ELF32_OK: return "valid i386 executable";
        case ELF32_ERR_NULL: return "null image";
        case ELF32_ERR_TRUNCATED: return "truncated ELF header";
        case ELF32_ERR_MAGIC: return "invalid ELF magic";
        case ELF32_ERR_CLASS: return "not ELF32";
        case ELF32_ERR_ENDIAN: return "unsupported byte order/version";
        case ELF32_ERR_MACHINE: return "not Intel 80386";
        case ELF32_ERR_TYPE: return "not a static executable (ET_EXEC)";
        case ELF32_ERR_HEADER: return "invalid ELF header";
        case ELF32_ERR_PROGRAM_HEADERS: return "invalid program header table";
        case ELF32_ERR_SEGMENT: return "invalid loadable segment";
        case ELF32_ERR_ENTRY: return "entry is not inside an executable segment";
        default: return "unknown ELF32 error";
    }
}

int compat32_cpu_supported(void) {
#if defined(__x86_64__)
    uint32_t max_leaf, eax, ebx, ecx, edx;
    __asm__ volatile("cpuid" : "=a"(max_leaf), "=b"(ebx), "=c"(ecx), "=d"(edx) : "a"(0x80000000u), "c"(0));
    if (max_leaf < 0x80000001u) return 0;
    __asm__ volatile("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx) : "a"(0x80000001u), "c"(0));
    return (edx & (1u << 29)) != 0;
#else
    return 0;
#endif
}
