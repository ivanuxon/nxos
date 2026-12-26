# NextOS networking — RTL8168 polling bring-up

This source revision moves RTL8168 from passive PCI identification to a
separate driver component with a bounded polling TX/RX path.

## Driver component

- `src/drivers/rtl8168.c` is compiled as its own object and registered through
  the PCI driver manager at boot.
- It matches Realtek `10EC:8168`, requires Ethernet class/subclass, and
  checks BAR0 and then BAR2 for an I/O-port register window. This is important
  because common RTL8168 revisions expose MMIO in BAR0 and legacy I/O in
  BAR2. It deliberately does not dereference an un-mapped MMIO BAR.
- It enables PCI I/O decoding + bus mastering, performs a bounded reset,
  allocates 32-bit DMA descriptor/buffer regions, initializes RX/TX rings,
  reads the MAC address, and registers `eth0`.
- TX is descriptor-based and polling. RX descriptors are polled and passed to
  `net_stack_input()`. No device IRQ is enabled.
- DHCP DISCOVER starts only after the PHY reports link-up. The previous
  implementation sent its only DISCOVER immediately during probe, which could
  lose the packet when the cable/link was not ready yet. The shell polls the
  device continuously; `netinfo` reports link and DHCP state.

## Current limitations / validation required

- This is an initial RTL8168-family bring-up, not a claim of support for every
  RTL8168 revision. Register and descriptor behavior must be validated on the
  user's exact `10EC:8168 rev 06` adapter.
- If BAR0 is MMIO rather than I/O, the driver safely remains detected/inactive.
  MMIO mapping with uncached page attributes is not implemented yet.
- RX/TX use polling; APIC/IRQ routing is not implemented.
- DHCP sends DISCOVER after link-up and handles OFFER/REQUEST/ACK, but still
  has no retransmission, lease renewal, expiry, or NAK recovery. A lost DHCP
  packet can therefore still leave the client waiting until reboot.
- The current protocol stack supports Ethernet, ARP, IPv4, ICMP echo replies,
  and UDP. It does not yet implement TCP, DNS, or HTTP.
- The driver is a separately compiled and auto-probed kernel component, but
  not a dynamically unloadable or userspace-isolated module. NextOS does not
  yet have the module ABI/protection model required for that.

## First hardware test

1. Boot the ISO on the machine with the Realtek adapter.
2. Run `pciinfo` and confirm BAR0 is reported as `I/O`.
3. Run `netinfo`; expected successful initialization is `eth0`, a MAC address,
   `driver=Realtek RTL8168`, and DHCP state progressing from `discovering` to
   `bound`.
4. From another machine on the same LAN, ping the DHCP address shown by
   `netinfo`. The kernel's ICMP path should reply if the NIC RX/TX path is sound.

If BAR0 is MMIO or initialization fails, do not force-enable it. Capture
`pciinfo` output and the boot driver status for the next revision.
