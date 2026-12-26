#ifndef NXOS_DRIVER_H
#define NXOS_DRIVER_H
#include <stddef.h>
#include <stdint.h>
#include "pci.h"

typedef enum { DRIVER_UNBOUND=0, DRIVER_PROBING, DRIVER_BOUND, DRIVER_DETECTED, DRIVER_FAILED } driver_state_t;
typedef int (*pci_driver_probe_fn)(const pci_device_t *dev, uint64_t hhdm);
typedef struct {
    const char *name;
    uint16_t vendor_id, device_id; /* 0xFFFF means wildcard */
    pci_driver_probe_fn probe;
} pci_driver_t;

void driver_init(uint64_t hhdm);
int driver_register_pci(const pci_driver_t *driver);
void driver_probe_all(void);
size_t driver_bound_count(void);
size_t driver_detected_count(void);
size_t driver_failed_count(void);
const char *driver_state_name(driver_state_t state);
#endif
