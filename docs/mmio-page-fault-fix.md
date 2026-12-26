# RTL8168 MMIO Page Fault guard

## Observed failure

The supplied hardware panic dump reports:

- Page-fault vector: `0x0E`
- Error code: `0`
- RIP: `0xFFFFFFFF8000013A`
- CR2: `0xFFFF8000A4204040`

The exact ISO kernel ELF maps RIP `0xFFFFFFFF8000013A` to the load instruction
inside `mmio_read32()` in `src/drivers/rtl8168.c`. The faulting virtual address
is the RTL8168 BAR-derived register address (`BAR + HHDM + 0x40`). This
establishes the faulting access; it does not, by itself, prove why the mapping
was absent.

## Change

Added a read-only four-level x86-64 page-table walker in `src/kernel/paging.c`.
Before enabling PCI memory/bus mastering or dereferencing the RTL8168 BAR, the
driver verifies that the complete first 4 KiB BAR page is currently mapped at
the expected HHDM virtual address to the expected physical address.

If the mapping is absent, invalid, non-canonical, or does not translate to the
expected physical page, the probe returns `-7` and leaves the device untouched.
The driver manager reports a failed hardware probe; the kernel continues booting.

## Important limitations

This is a safety guard, not a complete MMIO mapper. It does not create page-table
entries, configure PAT/MTRR cache attributes, or implement a general device-MMIO
mapping API. A mapped BAR can still require correct uncached memory attributes
and device-specific handling. RTL8168 TX/RX networking remains incomplete.

## Verification

- `make x86_64`: PASS
- `make test-users`: PASS
- `make test-compat32`: PASS
- ISO rebuild: NOT RUN TO COMPLETION; `xorriso` is unavailable in the build
  environment. The rebuilt ELF is included as `prebuilt/nextos-x86_64.elf`.
- Real-hardware retest: pending.
