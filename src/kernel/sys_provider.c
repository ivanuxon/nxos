#include "sys_provider.h"

static struct limine_memmap_response *g_memmap = NULL;
static struct limine_framebuffer *g_fb = NULL;
static int g_allow_mem = 1;
static int g_allow_fb = 1;

void ksys_init(struct limine_memmap_response *memmap, struct limine_framebuffer *fb) {
    g_memmap = memmap;
    g_fb = fb;
}

void ksys_set_policies(int allow_mem, int allow_fb) {
    g_allow_mem = allow_mem ? 1 : 0;
    g_allow_fb = allow_fb ? 1 : 0;
}

ksys_status_t ksys_get_mem_info(ksys_mem_info_t *out) {
    if (!out) return KSYS_KNK;
    if (!g_allow_mem) return KSYS_KNA;
    if (!g_memmap || g_memmap->entry_count == 0 || !g_memmap->entries) {
        return KSYS_KNK;
    }

    uint64_t usable_bytes = 0;
    uint64_t detected_bytes = 0;

    for (uint64_t i = 0; i < g_memmap->entry_count; i++) {
        struct limine_memmap_entry *e = g_memmap->entries[i];
        if (!e) continue;
        detected_bytes += e->length;
        if (e->type == LIMINE_MEMMAP_USABLE) {
            usable_bytes += e->length;
        }
    }

    out->usable_mib = usable_bytes / (1024ULL * 1024ULL);
    out->detected_mib = detected_bytes / (1024ULL * 1024ULL);
    out->entries = g_memmap->entry_count;
    return KSYS_OK;
}

ksys_status_t ksys_get_fb_info(ksys_fb_info_t *out) {
    if (!out) return KSYS_KNK;
    if (!g_allow_fb) return KSYS_KNA;
    if (!g_fb) return KSYS_KNK;

    out->width = g_fb->width;
    out->height = g_fb->height;
    out->pitch = g_fb->pitch;
    out->addr = (uint64_t)(uintptr_t)g_fb->address;
    return KSYS_OK;
}

ksys_status_t ksys_get_boot_info(const char **out_boot) {
    if (!out_boot) return KSYS_KNK;
    *out_boot = "Limine (BIOS/UEFI)";
    return KSYS_OK;
}
