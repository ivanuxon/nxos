#include "dma.h"
#include "paging.h"

#define DMA_PAGE_SIZE 4096ULL
#define DMA_MIN_ALIGNMENT 16ULL

static struct limine_memmap_response *g_map;
static uint64_t g_hhdm;
static uint64_t g_cursor[256];
static uint8_t g_used[256];
static uint64_t g_allocated;

static int is_power_of_two(uint64_t x) { return x && !(x & (x - 1)); }
static int add_overflow_u64(uint64_t a, uint64_t b, uint64_t *out) {
    if (a > UINT64_MAX - b) return 1;
    *out = a + b;
    return 0;
}
static int align_up_u64(uint64_t value, uint64_t alignment, uint64_t *out) {
    uint64_t t;
    if (!is_power_of_two(alignment) || add_overflow_u64(value, alignment - 1, &t)) return 0;
    *out = t & ~(alignment - 1);
    return 1;
}

int dma_init(struct limine_memmap_response *memmap, uint64_t hhdm_offset) {
    if (!memmap || !memmap->entries || !memmap->entry_count ||
        memmap->entry_count > 256 || !hhdm_offset) return -1;
    g_map = memmap;
    g_hhdm = hhdm_offset;
    g_allocated = 0;
    for (uint64_t i = 0; i < memmap->entry_count; ++i) {
        g_used[i] = 0;
        g_cursor[i] = 0;
    }
    return 0;
}

int dma_alloc(size_t size, size_t alignment, uint64_t max_phys, dma_region_t *out) {
    if (!g_map || !out || !size || !is_power_of_two(alignment) ||
        alignment < DMA_MIN_ALIGNMENT) return -1;
    uint64_t need;
    if (!align_up_u64((uint64_t)size, DMA_PAGE_SIZE, &need)) return -2;

    for (uint64_t i = 0; i < g_map->entry_count; ++i) {
        struct limine_memmap_entry *e = g_map->entries[i];
        if (!e || e->type != LIMINE_MEMMAP_USABLE || e->length < need) continue;
        uint64_t end;
        if (add_overflow_u64(e->base, e->length, &end)) continue;
        uint64_t start = g_used[i] ? g_cursor[i] : e->base;
        if (!align_up_u64(start, alignment > DMA_PAGE_SIZE ? alignment : DMA_PAGE_SIZE, &start)) continue;
        uint64_t alloc_end;
        if (add_overflow_u64(start, need, &alloc_end) || alloc_end > end) continue;
        if (max_phys && (alloc_end - 1 > max_phys)) continue;
        if (start > UINT64_MAX - g_hhdm) continue;
        uint64_t virt = g_hhdm + start;
        if (!paging_range_maps_physical(virt, start, (size_t)need, g_hhdm)) continue;
        g_cursor[i] = alloc_end;
        g_used[i] = 1;
        g_allocated += need;
        out->virtual_address = (void *)(uintptr_t)virt;
        out->physical_address = start;
        out->size = (size_t)need;
        /* Clear only after the complete mapping has been verified. */
        volatile uint8_t *p = (volatile uint8_t *)out->virtual_address;
        for (uint64_t n = 0; n < need; ++n) p[n] = 0;
        return 0;
    }
    return -3;
}

uint64_t dma_bytes_allocated(void) { return g_allocated; }
