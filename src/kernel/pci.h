#ifndef NXOS_PCI_H
#define NXOS_PCI_H

#include <stdint.h>
#include <stddef.h>

typedef struct {
    uint8_t bus;
    uint8_t slot;
    uint8_t function;
    uint8_t revision;
    uint8_t class_code;
    uint8_t subclass;
    uint8_t prog_if;
    uint8_t header_type;
    uint8_t interrupt_line;
    uint8_t interrupt_pin;
    uint16_t command;
    uint16_t vendor_id;
    uint16_t device_id;
    uint32_t bar[6];
} pci_device_t;

/* Scans PCI configuration space using legacy mechanism #1 (0xCF8/0xCFC).
 * All discovered functions are retained in a bounded static table. */
void pci_scan(void);
size_t pci_device_count(void);
const pci_device_t *pci_device_get(size_t index);
/* Backward-compatible network-class accessors. */
size_t pci_network_device_count(void);
const pci_device_t *pci_network_device_get(size_t index);
int pci_enable_mmio_busmaster(const pci_device_t *dev);
int pci_enable_io_busmaster(const pci_device_t *dev);
uint64_t pci_bar_address(const pci_device_t *dev, uint8_t index, int *is_io);

#endif
