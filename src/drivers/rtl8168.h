#ifndef NXOS_RTL8168_H
#define NXOS_RTL8168_H
#include <stdint.h>
#include "../kernel/pci.h"

/* Standalone polling driver component. Probe returns 0 only after hardware
 * initialization and netif registration; positive means recognized but
 * deliberately left inactive; negative means unsupported/error. */
int rtl8168_probe(const pci_device_t *pci, uint64_t hhdm_offset);
int rtl8168_present(void);
int rtl8168_active(void);
void rtl8168_poll(void);
#endif
