#include "rtl8168.h"
#include "net_drv.h"
#include "../kernel/dma.h"
#include "../net/net_stack.h"
#include "../net/dhcp.h"
#include <string.h>

#define RTL_VENDOR       0x10ECu
#define RTL_DEVICE       0x8168u
#define RTL_RX_DESC_COUNT 64u
#define RTL_TX_DESC_COUNT 16u
#define RTL_BUFFER_SIZE   2048u
#define RTL_RXCFG         0x44u
#define RTL_TXCFG         0x40u
#define RTL_CHIPCMD       0x37u
#define RTL_TXPOLL        0x38u
#define RTL_IMR           0x3Cu
#define RTL_ISR           0x3Eu
#define RTL_CFG9346       0x50u
#define RTL_MAC0          0x00u
#define RTL_TX_DESC_LO    0x20u
#define RTL_TX_DESC_HI    0x24u
#define RTL_RX_DESC_LO    0xE4u
#define RTL_RX_DESC_HI    0xE8u
#define RTL_RX_MAX_SIZE   0xDAu
#define RTL_PHY_STATUS    0x6Cu
#define RTL_CMD_RESET     0x10u
#define RTL_CMD_RX_TX     0x0Cu
#define RTL_DESC_OWN      0x80000000u
#define RTL_DESC_EOR      0x40000000u
#define RTL_DESC_FS       0x20000000u
#define RTL_DESC_LS       0x10000000u
#define RTL_DESC_LEN_MASK 0x00001FFFu

/* RTL8168 descriptor format: four little-endian DWORDs. */
typedef struct __attribute__((packed, aligned(16))) {
    volatile uint32_t opts1;
    volatile uint32_t opts2;
    volatile uint64_t address;
} rtl_desc_t;

static int g_present;
static int g_active;
static int g_dhcp_applied;
static int g_dhcp_started;
static uint16_t g_io;
static uint8_t g_mac[6];
static rtl_desc_t *g_rx_desc;
static rtl_desc_t *g_tx_desc;
static uint8_t *g_rx_bufs;
static uint8_t *g_tx_bufs;
static uint64_t g_rx_desc_phys, g_tx_desc_phys, g_rx_buf_phys, g_tx_buf_phys;
static unsigned g_rx_index, g_tx_index;
static net_dev_t g_netdev;

static inline void io_out8(uint16_t p, uint8_t v) { __asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p)); }
static inline void io_out16(uint16_t p, uint16_t v) { __asm__ volatile("outw %0,%1"::"a"(v),"Nd"(p)); }
static inline void io_out32(uint16_t p, uint32_t v) { __asm__ volatile("outl %0,%1"::"a"(v),"Nd"(p)); }
static inline uint8_t io_in8(uint16_t p) { uint8_t v; __asm__ volatile("inb %1,%0":"=a"(v):"Nd"(p)); return v; }
static inline uint16_t io_in16(uint16_t p) { uint16_t v; __asm__ volatile("inw %1,%0":"=a"(v):"Nd"(p)); return v; }
static inline uint32_t io_in32(uint16_t p) { uint32_t v; __asm__ volatile("inl %1,%0":"=a"(v):"Nd"(p)); return v; }
static void reg_write8(uint16_t r, uint8_t v) { io_out8((uint16_t)(g_io+r),v); }
static void reg_write16(uint16_t r, uint16_t v) { io_out16((uint16_t)(g_io+r),v); }
static void reg_write32(uint16_t r, uint32_t v) { io_out32((uint16_t)(g_io+r),v); }
static uint8_t reg_read8(uint16_t r) { return io_in8((uint16_t)(g_io+r)); }
static uint16_t reg_read16(uint16_t r) { return io_in16((uint16_t)(g_io+r)); }

static int wait_reset_clear(void) {
    for (uint32_t i=0;i<1000000u;i++) {
        if (!(reg_read8(RTL_CHIPCMD)&RTL_CMD_RESET)) return 0;
        __asm__ volatile("pause");
    }
    return -1;
}

static int rtl_send(const uint8_t *frame, uint16_t length) {
    if (!g_active || !frame || length < 14 || length > 1514) return -1;
    unsigned slot=g_tx_index;
    rtl_desc_t *d=&g_tx_desc[slot];
    if (d->opts1 & RTL_DESC_OWN) return -2;
    uint8_t *buffer=g_tx_bufs+(size_t)slot*RTL_BUFFER_SIZE;
    memcpy(buffer,frame,length);
    if (length < 60) memset(buffer+length,0,60-length);
    d->address=g_tx_buf_phys+(uint64_t)slot*RTL_BUFFER_SIZE;
    d->opts2=0;
    d->opts1=(uint32_t)((length<60?60:length)&RTL_DESC_LEN_MASK)|RTL_DESC_FS|RTL_DESC_LS|
             ((slot==RTL_TX_DESC_COUNT-1)?RTL_DESC_EOR:0)|RTL_DESC_OWN;
    __asm__ volatile("sfence" ::: "memory");
    reg_write8(RTL_TXPOLL,0x40u);
    g_tx_index=(slot+1u)%RTL_TX_DESC_COUNT;
    return 0;
}

static void rtl_receive_poll(void) {
    for (unsigned budget=0;budget<RTL_RX_DESC_COUNT;budget++) {
        unsigned slot=g_rx_index;
        rtl_desc_t *d=&g_rx_desc[slot];
        uint32_t status=d->opts1;
        if (status&RTL_DESC_OWN) break;
        __asm__ volatile("lfence" ::: "memory");
        uint32_t length=status&RTL_DESC_LEN_MASK;
        if ((status&(RTL_DESC_FS|RTL_DESC_LS))==(RTL_DESC_FS|RTL_DESC_LS) &&
            length>=18u && length<=RTL_BUFFER_SIZE) {
            /* RTL8168 normally includes the four-byte Ethernet CRC. */
            uint16_t frame_len=(uint16_t)(length-4u);
            net_stack_input(g_rx_bufs+(size_t)slot*RTL_BUFFER_SIZE,frame_len);
        }
        d->opts2=0;
        d->opts1=RTL_DESC_OWN|((slot==RTL_RX_DESC_COUNT-1u)?RTL_DESC_EOR:0)|RTL_BUFFER_SIZE;
        __asm__ volatile("sfence" ::: "memory");
        g_rx_index=(slot+1u)%RTL_RX_DESC_COUNT;
    }
}

void rtl8168_poll(void) {
    if (!g_active) return;
    /* Polling mode intentionally avoids IRQ setup until the kernel has a
     * complete APIC/IRQ routing implementation. */
    (void)reg_read16(RTL_ISR); /* acknowledge pending device status */
    rtl_receive_poll();
    g_netdev.link_up=(uint8_t)((reg_read8(RTL_PHY_STATUS)&0x02u)!=0);
    /* Do not fire the one-shot DHCP DISCOVER while the PHY is disconnected.
     * The old code sent it during probe, often before the cable/link was up,
     * then had no retry path and remained in DHCP_SELECTING forever. */
    if (g_netdev.link_up && !g_dhcp_started) {
        if (dhcp_start(g_mac) == 0) g_dhcp_started=1;
    }
    dhcp_poll();
    if (!g_dhcp_applied && dhcp_state()==DHCP_BOUND) {
        net_stack_config_t lease;
        if (dhcp_get_config(&lease)==0) {
            memcpy(g_netdev.ip,lease.ipv4,4);
            memcpy(g_netdev.gw,lease.gateway,4);
            g_dhcp_applied=1;
        }
    }
}

static int alloc_dma(void) {
    dma_region_t r;
    if (dma_alloc(sizeof(rtl_desc_t)*RTL_RX_DESC_COUNT,256,0xFFFFFFFFULL,&r)<0) return -1;
    g_rx_desc=(rtl_desc_t *)r.virtual_address; g_rx_desc_phys=r.physical_address;
    if (dma_alloc(sizeof(rtl_desc_t)*RTL_TX_DESC_COUNT,256,0xFFFFFFFFULL,&r)<0) return -2;
    g_tx_desc=(rtl_desc_t *)r.virtual_address; g_tx_desc_phys=r.physical_address;
    if (dma_alloc((size_t)RTL_RX_DESC_COUNT*RTL_BUFFER_SIZE,16,0xFFFFFFFFULL,&r)<0) return -3;
    g_rx_bufs=(uint8_t *)r.virtual_address; g_rx_buf_phys=r.physical_address;
    if (dma_alloc((size_t)RTL_TX_DESC_COUNT*RTL_BUFFER_SIZE,16,0xFFFFFFFFULL,&r)<0) return -4;
    g_tx_bufs=(uint8_t *)r.virtual_address; g_tx_buf_phys=r.physical_address;
    for (unsigned i=0;i<RTL_RX_DESC_COUNT;i++) {
        g_rx_desc[i].address=g_rx_buf_phys+(uint64_t)i*RTL_BUFFER_SIZE;
        g_rx_desc[i].opts2=0;
        g_rx_desc[i].opts1=RTL_DESC_OWN|((i==RTL_RX_DESC_COUNT-1u)?RTL_DESC_EOR:0)|RTL_BUFFER_SIZE;
    }
    for (unsigned i=0;i<RTL_TX_DESC_COUNT;i++) {
        g_tx_desc[i].address=g_tx_buf_phys+(uint64_t)i*RTL_BUFFER_SIZE;
        g_tx_desc[i].opts2=0;
        g_tx_desc[i].opts1=(i==RTL_TX_DESC_COUNT-1u)?RTL_DESC_EOR:0;
    }
    __asm__ volatile("sfence" ::: "memory");
    return 0;
}

int rtl8168_probe(const pci_device_t *pci, uint64_t hhdm_offset) {
    (void)hhdm_offset;
    if (!pci || pci->vendor_id!=RTL_VENDOR || pci->device_id!=RTL_DEVICE) return -1;
    if (pci->class_code!=0x02u || pci->subclass!=0x00u) return -2;
    g_present=1;

    /* RTL8168 commonly exposes its register window as MMIO in BAR0 and
     * the legacy I/O register window in BAR2.  Prefer BAR0 when it is an
     * I/O BAR (some revisions/platforms do this), otherwise check BAR2.
     * Never cast an MMIO BAR to a port: MMIO mapping is a separate feature. */
    int is_io=0;
    uint64_t bar=pci_bar_address(pci,0,&is_io);
    if (!bar || !is_io) {
        is_io=0;
        bar=pci_bar_address(pci,2,&is_io);
    }
    /* The highest register touched is 0xE8; require the full 0x100-byte
     * register window to fit in the 16-bit x86 I/O-port address space. */
    if (!bar || !is_io || bar>0xFF00u) return 1;
    g_io=(uint16_t)bar;
    if (pci_enable_io_busmaster(pci)<0) return -3;

    /* Reset and initialize only after all register accesses are known to be
     * port-I/O accesses. Every hardware wait has a finite timeout. */
    reg_write8(RTL_CHIPCMD,RTL_CMD_RESET);
    if (wait_reset_clear()<0) return -4;
    reg_write8(RTL_CFG9346,0xC0u);
    reg_write8(0x52u,(uint8_t)(reg_read8(0x52u)|0x01u)); /* PME enable */
    reg_write8(RTL_CFG9346,0x00u);

    for (unsigned i=0;i<6;i++) g_mac[i]=reg_read8((uint16_t)(RTL_MAC0+i));
    uint8_t any=0,all_ff=1;
    for (unsigned i=0;i<6;i++) { any|=g_mac[i]; if(g_mac[i]!=0xFFu) all_ff=0; }
    if (!any || all_ff || (g_mac[0]&1u)) return -5;

    if (alloc_dma()<0) return -6;
    reg_write16(RTL_IMR,0x0000u);
    reg_write16(RTL_ISR,0xFFFFu);
    reg_write32(RTL_TX_DESC_LO,(uint32_t)g_tx_desc_phys);
    reg_write32(RTL_TX_DESC_HI,(uint32_t)(g_tx_desc_phys>>32));
    reg_write32(RTL_RX_DESC_LO,(uint32_t)g_rx_desc_phys);
    reg_write32(RTL_RX_DESC_HI,(uint32_t)(g_rx_desc_phys>>32));
    reg_write16(RTL_RX_MAX_SIZE,1518u);
    reg_write32(RTL_TXCFG,0x03000700u);
    reg_write32(RTL_RXCFG,0x0000E70Eu); /* accept physical + broadcast */
    reg_write8(RTL_CHIPCMD,RTL_CMD_RX_TX);

    memset(&g_netdev,0,sizeof(g_netdev));
    memcpy(g_netdev.name,"eth0",5);
    memcpy(g_netdev.mac,g_mac,6);
    g_netdev.send_frame=rtl_send;
    g_netdev.recv_frame=0; /* receive is delivered to the protocol stack by poll */
    if (net_drv_register(&g_netdev)<0) return -7;
    net_stack_config_t cfg;
    memset(&cfg,0,sizeof(cfg));
    memcpy(cfg.mac,g_mac,6);
    if (net_stack_init(&cfg,rtl_send)<0) return -8;

    g_rx_index=0; g_tx_index=0; g_dhcp_applied=0; g_dhcp_started=0; g_active=1;
    /* DHCP starts from rtl8168_poll() once physical link is detected. */
    return 0;
}

int rtl8168_present(void) { return g_present; }
int rtl8168_active(void) { return g_active; }
