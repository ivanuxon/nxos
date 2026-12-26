#ifndef NXOS_PAGING_H
#define NXOS_PAGING_H

#include <stdint.h>
#include <stddef.h>

/* Returns nonzero only when the current page tables map every page in the
 * requested virtual range to the expected contiguous physical range. */
int paging_range_maps_physical(uint64_t virtual_address,
                               uint64_t physical_address,
                               size_t length,
                               uint64_t hhdm_offset);

#endif
