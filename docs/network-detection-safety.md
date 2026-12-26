# Network controller detection and RTL8168 safety

## Current behavior

- PCI enumeration retains all discovered PCI functions.
- Network controllers are identified by PCI class `0x02`; the Ethernet
  controller count is shown separately during boot.
- The RTL8168/RTL8111 family match (`10EC:8168`) is checked against both its
  vendor/device IDs and Ethernet class/subclass.
- A matching RTL8168 is reported as `detected/inactive`.

## Why RTL8168 is inactive

The earlier real-hardware test on Artem's PC faulted while the driver read a
register through the BAR-derived MMIO address. The previous probe also enabled
bus mastering and reset the NIC before a general MMIO mapping and DMA subsystem
existed.

The probe is now deliberately passive. It does not dereference BARs, enable
bus mastering, reset the controller, or register a fake `eth0`. This prevents
the known MMIO access path from causing the same page fault during detection.

## Not implemented yet

This change detects the PCI device only. It does not read the MAC address,
report physical link state, transmit/receive frames, or provide internet access.
Those require a proper MMIO mapper with device memory attributes, RTL8168
register initialization, DMA buffer/ring allocation, and a tested TX/RX path.
