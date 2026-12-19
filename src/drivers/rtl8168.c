#include "rtl8168.h"
#include "../kernel/klib.h"

#define RTL_VENDOR 0x10ECu
#define RTL_DEVICE 0x8168u
#define RTL_REG_MAC0 0x00u
#define RTL_REG_TX_CONFIG 0x40u
#define RTL_REG_CHIP_CMD 0x37u
#define RTL_REG_PHY_STATUS 0x6Cu
#define RTL_CMD_RESET 0x10u

static volatile uint8_t *rtl_regs;
static net_dev_t rtl_netdev;
static int rtl_is_present;

static uint8_t mmio_read8(uint32_t off) {
    return rtl_regs[off];
}

static uint32_t mmio_read32(uint32_t off) {
    volatile uint32_t *p = (volatile uint32_t *)(rtl_regs + off);
    return *p;
}

static void mmio_write8(uint32_t off, uint8_t value) {
    rtl_regs[off] = value;
}

int rtl8168_probe(const pci_device_t *pci, uint64_t hhdm_offset) {
    if (!pci || pci->vendor_id != RTL_VENDOR || pci->device_id != RTL_DEVICE)
        return -1;

    int is_io = 0;
    uint64_t mmio_phys = pci_bar_address(pci, 2, &is_io);
    if (!mmio_phys || is_io || mmio_phys > 0xFFFFFFFFFFFFF000ULL)
        return -2;
    if (pci_enable_mmio_busmaster(pci) != 0)
        return -3;

    rtl_regs = (volatile uint8_t *)(uintptr_t)(hhdm_offset + mmio_phys);
    (void)mmio_read32(RTL_REG_TX_CONFIG); /* flush/check MMIO mapping */

    /* Reset the controller and wait for the self-clearing reset bit. */
    mmio_write8(RTL_REG_CHIP_CMD, RTL_CMD_RESET);
    uint32_t timeout = 10000000u;
    while ((mmio_read8(RTL_REG_CHIP_CMD) & RTL_CMD_RESET) && timeout--)
        __asm__ volatile("pause");
    if (timeout == 0) {
        rtl_regs = 0;
        return -4;
    }

    memset(&rtl_netdev, 0, sizeof(rtl_netdev));
    strncpy(rtl_netdev.name, "eth0", sizeof(rtl_netdev.name) - 1);
    for (uint32_t i = 0; i < 6; i++)
        rtl_netdev.mac[i] = mmio_read8(RTL_REG_MAC0 + i);

    uint8_t phy = mmio_read8(RTL_REG_PHY_STATUS);
    rtl_netdev.link_up = (phy & 0x02u) ? 1u : 0u;
    /* TX/RX callbacks intentionally remain unset until DMA rings and the
       interrupt/polling path are implemented. Do not claim internet access. */
    if (net_drv_register(&rtl_netdev) != 0) {
        rtl_regs = 0;
        return -5;
    }
    rtl_is_present = 1;
    return 0;
}

int rtl8168_present(void) { return rtl_is_present; }
