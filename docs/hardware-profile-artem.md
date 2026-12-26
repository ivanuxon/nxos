# Hardware profile: Artem's Lenovo test PC

Source: `nextos-hardware.txt` supplied on 2026-12-22.

| Identifier | Identified device | NextOS status |
|---|---|---|
| `PCI 168C:0042` (subsystem `17AA:0901`, rev `31`) | Qualcomm Atheros QCA9377 wireless adapter | PCI identification only; Wi-Fi driver and wireless stack are not implemented. |
| `PCI 8086:5916` (subsystem `17AA:3963`, rev `07`) | Intel HD Graphics 620 (Kaby Lake GT2) | PCI identification only; no native GPU driver. Limine framebuffer remains the display path. |
| `HDAUDIO 10EC:0230` (subsystem `17AA:3820`, rev `1000`) | Realtek High Definition Audio codec | HDA codec identity recorded from Windows Hardware ID; no audio codec/stream driver yet. This is an HDAUDIO codec ID, not a PCI function. |

## Implementation notes

- The two PCI functions are added to the descriptive PCI hardware database used by `pcilist` / `pciinfo`.
- The Realtek codec is documented separately because it is enumerated behind an HD Audio controller and does not appear as a PCI device with `10EC:0230`.
- No driver is claimed to be operational for these three devices. Identification in the hardware database is not driver support.
- This profile is distinct from the owner's previously recorded AMD/Realtek hardware profile.
