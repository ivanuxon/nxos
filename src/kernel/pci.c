#include "pci.h"

#define PCI_CONFIG_ADDRESS 0x0CF8
#define PCI_CONFIG_DATA    0x0CFC
#define PCI_MAX_NET_DEVICES 64

static pci_device_t network_devices[PCI_MAX_NET_DEVICES];
static size_t network_device_count;

static inline void outl(uint16_t port, uint32_t value) {
    __asm__ volatile ("outl %0, %1" : : "a"(value), "Nd"(port));
}

static inline void outw(uint16_t port, uint16_t value) {
    __asm__ volatile ("outw %0, %1" : : "a"(value), "Nd"(port));
}

static inline uint16_t inw(uint16_t port) {
    uint16_t value;
    __asm__ volatile ("inw %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline uint32_t inl(uint16_t port) {
    uint32_t value;
    __asm__ volatile ("inl %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static uint32_t pci_read32(uint8_t bus, uint8_t slot, uint8_t function,
                           uint8_t offset) {
    uint32_t address = 0x80000000u
        | ((uint32_t)bus << 16)
        | ((uint32_t)slot << 11)
        | ((uint32_t)function << 8)
        | ((uint32_t)offset & 0xFCu);
    outl(PCI_CONFIG_ADDRESS, address);
    return inl(PCI_CONFIG_DATA);
}

static void pci_store_network_device(uint8_t bus, uint8_t slot,
                                     uint8_t function) {
    uint32_t id = pci_read32(bus, slot, function, 0x00);
    uint16_t vendor = (uint16_t)(id & 0xFFFFu);
    uint16_t device = (uint16_t)(id >> 16);
    if (vendor == 0xFFFFu || network_device_count >= PCI_MAX_NET_DEVICES) {
        return;
    }

    uint32_t class_reg = pci_read32(bus, slot, function, 0x08);
    uint8_t revision = (uint8_t)(class_reg & 0xFFu);
    uint8_t prog_if = (uint8_t)((class_reg >> 8) & 0xFFu);
    uint8_t subclass = (uint8_t)((class_reg >> 16) & 0xFFu);
    uint8_t class_code = (uint8_t)((class_reg >> 24) & 0xFFu);

    if (class_code != 0x02u) {
        return;
    }

    pci_device_t *entry = &network_devices[network_device_count++];
    entry->bus = bus;
    entry->slot = slot;
    entry->function = function;
    entry->revision = revision;
    entry->class_code = class_code;
    entry->subclass = subclass;
    entry->prog_if = prog_if;
    entry->command = (uint16_t)(pci_read32(bus, slot, function, 0x04) & 0xFFFFu);
    entry->vendor_id = vendor;
    entry->device_id = device;

    for (uint8_t i = 0; i < 6; i++) {
        entry->bar[i] = pci_read32(bus, slot, function,
                                   (uint8_t)(0x10u + i * 4u));
    }
}

void pci_scan(void) {
    network_device_count = 0;

    for (uint16_t bus = 0; bus < 256; bus++) {
        for (uint8_t slot = 0; slot < 32; slot++) {
            uint32_t id0 = pci_read32((uint8_t)bus, slot, 0, 0x00);
            if ((id0 & 0xFFFFu) == 0xFFFFu) {
                continue;
            }

            pci_store_network_device((uint8_t)bus, slot, 0);

            uint8_t header_type = (uint8_t)(
                (pci_read32((uint8_t)bus, slot, 0, 0x0C) >> 16) & 0xFFu);
            if ((header_type & 0x80u) != 0) {
                for (uint8_t function = 1; function < 8; function++) {
                    uint32_t id = pci_read32((uint8_t)bus, slot, function, 0x00);
                    if ((id & 0xFFFFu) != 0xFFFFu) {
                        pci_store_network_device((uint8_t)bus, slot, function);
                    }
                }
            }
        }
    }
}

size_t pci_network_device_count(void) {
    return network_device_count;
}

const pci_device_t *pci_network_device_get(size_t index) {
    if (index >= network_device_count) {
        return 0;
    }
    return &network_devices[index];
}


static void pci_write32(uint8_t bus, uint8_t slot, uint8_t function,
                        uint8_t offset, uint32_t value) {
    uint32_t address = 0x80000000u
        | ((uint32_t)bus << 16)
        | ((uint32_t)slot << 11)
        | ((uint32_t)function << 8)
        | ((uint32_t)offset & 0xFCu);
    outl(PCI_CONFIG_ADDRESS, address);
    outl(PCI_CONFIG_DATA, value);
}

int pci_enable_mmio_busmaster(const pci_device_t *dev) {
    if (!dev) return -1;
    uint32_t reg = pci_read32(dev->bus, dev->slot, dev->function, 0x04);
    uint16_t command = (uint16_t)reg;
    command |= (1u << 1) | (1u << 2); /* memory space + bus master */
    pci_write32(dev->bus, dev->slot, dev->function, 0x04,
                (reg & 0xFFFF0000u) | command);
    uint16_t verify = (uint16_t)pci_read32(dev->bus, dev->slot,
                                           dev->function, 0x04);
    return ((verify & ((1u << 1) | (1u << 2))) ==
            ((1u << 1) | (1u << 2))) ? 0 : -2;
}

uint64_t pci_bar_address(const pci_device_t *dev, uint8_t index, int *is_io) {
    if (!dev || index >= 6) return 0;
    uint32_t low = dev->bar[index];
    if (low == 0 || low == 0xFFFFFFFFu) return 0;
    if (low & 1u) {
        if (is_io) *is_io = 1;
        return (uint64_t)(low & ~3u);
    }
    if (is_io) *is_io = 0;
    uint32_t type = (low >> 1) & 3u;
    if (type == 2u && index < 5) {
        return ((uint64_t)dev->bar[index + 1] << 32) |
               (uint64_t)(low & ~0xFULL);
    }
    return (uint64_t)(low & ~0xFULL);
}
