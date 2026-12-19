#ifndef GARMONY_COMPAT_ELF32_H
#define GARMONY_COMPAT_ELF32_H

#include <stddef.h>
#include <stdint.h>

#define ELF32_MAX_PROGRAM_HEADERS 64u
#define ELF32_PT_LOAD 1u
#define ELF32_PF_X 1u
#define ELF32_ET_EXEC 2u
#define ELF32_EM_386 3u

typedef enum {
    ELF32_OK = 0,
    ELF32_ERR_NULL,
    ELF32_ERR_TRUNCATED,
    ELF32_ERR_MAGIC,
    ELF32_ERR_CLASS,
    ELF32_ERR_ENDIAN,
    ELF32_ERR_MACHINE,
    ELF32_ERR_TYPE,
    ELF32_ERR_HEADER,
    ELF32_ERR_PROGRAM_HEADERS,
    ELF32_ERR_SEGMENT,
    ELF32_ERR_ENTRY
} elf32_status_t;

typedef struct {
    uint32_t entry;
    uint16_t program_header_count;
    uint16_t load_segment_count;
    uint32_t lowest_address;
    uint32_t highest_address;
} elf32_info_t;

/* Validates a 32-bit little-endian i386 ET_EXEC image without executing it. */
elf32_status_t elf32_validate(const void *image, size_t image_size, elf32_info_t *info);
const char *elf32_status_string(elf32_status_t status);

/* True when the CPU exposes long mode (which includes IA-32 compatibility mode). */
int compat32_cpu_supported(void);

#endif
