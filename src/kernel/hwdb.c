#include "hwdb.h"

typedef struct { uint16_t vendor, device; const char *name, *status; } hwdb_entry_t;

/* Hardware profiles are kept separate. These entries include Artem's Lenovo platform.
 * PCI IDs identify PCI functions; the Realtek HDA codec is documented separately. */
static const hwdb_entry_t hwdb[] = {
    {0x10EC, 0x8168, "Realtek RTL8111/8168 Ethernet", "RTL8168 probe available; TX/RX network path incomplete"},
    {0x1002, 0x4383, "AMD SBx00 Azalia HD Audio controller", "controller identified; HDA codec/stream driver pending"},
    {0x1002, 0xAAB0, "AMD Radeon HDMI Audio", "controller identified; HDMI audio driver pending"},
    {0x1002, 0x683F, "AMD Cape Verde PRO (Radeon HD 7750 family)", "GPU identified; native GPU driver not implemented; Limine framebuffer in use"},
    {0x168C, 0x0042, "Qualcomm Atheros QCA9377 Wireless Network Adapter", "PCI device identified; Wi-Fi driver not implemented"},
    {0x8086, 0x5916, "Intel HD Graphics 620 (Kaby Lake GT2)", "GPU identified; native graphics driver not implemented; Limine framebuffer in use"},
};

const char *hwdb_device_name(uint16_t vendor, uint16_t device) {
    for (unsigned i=0; i<sizeof(hwdb)/sizeof(hwdb[0]); ++i)
        if (hwdb[i].vendor==vendor && hwdb[i].device==device) return hwdb[i].name;
    return 0;
}
const char *hwdb_device_status(uint16_t vendor, uint16_t device) {
    for (unsigned i=0; i<sizeof(hwdb)/sizeof(hwdb[0]); ++i)
        if (hwdb[i].vendor==vendor && hwdb[i].device==device) return hwdb[i].status;
    return 0;
}
