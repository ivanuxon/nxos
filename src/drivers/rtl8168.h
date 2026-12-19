#ifndef RTL8168_H
#define RTL8168_H
#include <stdint.h>
#include "net_drv.h"
#include "../kernel/pci.h"
int rtl8168_probe(const pci_device_t *pci, uint64_t hhdm_offset);
int rtl8168_present(void);
#endif
