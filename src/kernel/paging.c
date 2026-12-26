#include "paging.h"

#define PTE_PRESENT       (1ULL << 0)
#define PTE_LARGE         (1ULL << 7)
#define PTE_ADDR_MASK     0x000FFFFFFFFFF000ULL
#define PAGE_SIZE_4K      0x1000ULL
#define PAGE_SIZE_2M      0x200000ULL
#define PAGE_SIZE_1G      0x40000000ULL

static inline uint64_t read_cr3(void) {
    uint64_t value;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(value));
    return value;
}

static int canonical_address(uint64_t address) {
    uint64_t top = address >> 48;
    return ((address >> 47) & 1u) ? top == 0xFFFFu : top == 0;
}

static volatile const uint64_t *table_from_phys(uint64_t physical,
                                                uint64_t hhdm) {
    if (physical > UINT64_MAX - hhdm) return 0;
    uint64_t virtual_address = hhdm + physical;
    if (!canonical_address(virtual_address)) return 0;
    return (volatile const uint64_t *)(uintptr_t)virtual_address;
}

/* Walk the active four-level page tables. This is deliberately read-only:
 * a driver must never assume that the HHDM maps a PCI BAR. */
static int translate_current(uint64_t virtual_address, uint64_t hhdm,
                             uint64_t *physical_out) {
    if (!canonical_address(virtual_address) || !physical_out) return 0;

    uint64_t cr3 = read_cr3() & PTE_ADDR_MASK;
    const volatile uint64_t *pml4 = table_from_phys(cr3, hhdm);
    if (!pml4) return 0;

    uint64_t e4 = pml4[(virtual_address >> 39) & 0x1FFu];
    if (!(e4 & PTE_PRESENT)) return 0;
    const volatile uint64_t *pdpt = table_from_phys(e4 & PTE_ADDR_MASK, hhdm);
    if (!pdpt) return 0;

    uint64_t e3 = pdpt[(virtual_address >> 30) & 0x1FFu];
    if (!(e3 & PTE_PRESENT)) return 0;
    if (e3 & PTE_LARGE) {
        *physical_out = (e3 & 0x000FFFFFC0000000ULL) |
                        (virtual_address & (PAGE_SIZE_1G - 1));
        return 1;
    }

    const volatile uint64_t *pd = table_from_phys(e3 & PTE_ADDR_MASK, hhdm);
    if (!pd) return 0;
    uint64_t e2 = pd[(virtual_address >> 21) & 0x1FFu];
    if (!(e2 & PTE_PRESENT)) return 0;
    if (e2 & PTE_LARGE) {
        *physical_out = (e2 & 0x000FFFFFFFE00000ULL) |
                        (virtual_address & (PAGE_SIZE_2M - 1));
        return 1;
    }

    const volatile uint64_t *pt = table_from_phys(e2 & PTE_ADDR_MASK, hhdm);
    if (!pt) return 0;
    uint64_t e1 = pt[(virtual_address >> 12) & 0x1FFu];
    if (!(e1 & PTE_PRESENT)) return 0;
    *physical_out = (e1 & PTE_ADDR_MASK) | (virtual_address & 0xFFFu);
    return 1;
}

int paging_range_maps_physical(uint64_t virtual_address,
                               uint64_t physical_address,
                               size_t length,
                               uint64_t hhdm_offset) {
    if (!length || !hhdm_offset ||
        virtual_address > UINT64_MAX - (uint64_t)length ||
        physical_address > UINT64_MAX - (uint64_t)length) return 0;

    uint64_t offset = 0;
    while (offset < (uint64_t)length) {
        uint64_t translated = 0;
        if (!translate_current(virtual_address + offset, hhdm_offset,
                               &translated)) return 0;
        if (translated != physical_address + offset) return 0;

        uint64_t next_page = ((virtual_address + offset) & ~(PAGE_SIZE_4K - 1)) + PAGE_SIZE_4K;
        uint64_t step = next_page - (virtual_address + offset);
        if (!step) step = PAGE_SIZE_4K;
        offset += step;
    }
    return 1;
}
