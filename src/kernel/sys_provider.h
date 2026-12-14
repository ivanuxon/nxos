#ifndef KERNEL_SYS_PROVIDER_H
#define KERNEL_SYS_PROVIDER_H

#include <stddef.h>
#include <stdint.h>
#include "limine.h"

typedef enum {
    KSYS_OK = 0,
    KSYS_KNA,   /* kernel_not_allow: отказано в доступе */
    KSYS_KNK    /* kernel_not_know: ядро не знает / не найдено */
} ksys_status_t;

typedef struct {
    uint64_t usable_mib;
    uint64_t detected_mib;
    uint64_t entries;
} ksys_mem_info_t;

typedef struct {
    uint64_t width;
    uint64_t height;
    uint64_t pitch;
    uint64_t addr;
} ksys_fb_info_t;

void ksys_init(struct limine_memmap_response *memmap, struct limine_framebuffer *fb);
void ksys_set_policies(int allow_mem, int allow_fb);

ksys_status_t ksys_get_mem_info(ksys_mem_info_t *out);
ksys_status_t ksys_get_fb_info(ksys_fb_info_t *out);
ksys_status_t ksys_get_boot_info(const char **out_boot);

#endif
