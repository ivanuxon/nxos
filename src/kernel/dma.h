#ifndef NXOS_DMA_H
#define NXOS_DMA_H
#include <stddef.h>
#include <stdint.h>
#include "limine.h"

typedef struct {
    void *virtual_address;
    uint64_t physical_address;
    size_t size;
} dma_region_t;

/* Initializes a conservative contiguous DMA allocator from Limine USABLE
 * memory. Allocations are monotonic and intentionally never freed yet. */
int dma_init(struct limine_memmap_response *memmap, uint64_t hhdm_offset);
int dma_alloc(size_t size, size_t alignment, uint64_t max_physical_address,
              dma_region_t *out);
uint64_t dma_bytes_allocated(void);
#endif
