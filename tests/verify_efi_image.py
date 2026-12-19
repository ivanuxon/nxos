#!/usr/bin/env python3
"""Verify the generated FAT16 ESP contains Limine, kernel, config and ELF32 module."""
from pathlib import Path
import struct
import sys

if len(sys.argv) != 4:
    raise SystemExit("usage: verify_efi_image.py ESP KERNEL ELF32_MODULE")
esp, kernel_path, module_path = map(Path, sys.argv[1:])
data = esp.read_bytes()
assert len(data) == 16 * 1024 * 1024
bps, spc, reserved, fats, root_entries, total16, media, fat_secs = struct.unpack_from('<HBHBHHBH', data, 11)
assert bps == 512 and spc == 1 and reserved == 1 and fats == 2
root_secs = (root_entries * 32 + bps - 1) // bps
fat_start = reserved * bps
root_start = (reserved + fats * fat_secs) * bps
root = data[root_start:root_start + root_secs * bps]
fat = data[fat_start:fat_start + fat_secs * bps]
data_start_sector = reserved + fats * fat_secs + root_secs

def entries(blob):
    out = []
    for off in range(0, len(blob), 32):
        e = blob[off:off+32]
        if len(e) < 32 or e[0] == 0: break
        if e[0] == 0xE5 or e[11] == 0x0F: continue
        name = e[:11].decode('ascii', 'replace').rstrip()
        cluster = struct.unpack_from('<H', e, 26)[0]
        size = struct.unpack_from('<I', e, 28)[0]
        out.append((name, e[11], cluster, size))
    return out

def read_chain(first, size):
    result = bytearray()
    cluster = first
    seen = set()
    while cluster >= 2 and cluster < 0xFFF8 and cluster not in seen and len(result) < size:
        seen.add(cluster)
        off = (data_start_sector + cluster - 2) * bps
        result.extend(data[off:off + bps * spc])
        nxt = struct.unpack_from('<H', fat, cluster * 2)[0]
        if nxt >= 0xFFF8: break
        cluster = nxt
    return bytes(result[:size])

def find(dir_blob, wanted):
    for name, attr, cluster, size in entries(dir_blob):
        if name == wanted:
            return attr, cluster, size
    raise AssertionError(f"missing FAT16 entry {wanted}")

# root: LIMINE.CON (8.3 alias), EFI, BOOT
_, conf_cluster, conf_size = find(root, 'LIMINE~1CON')
_, efi_cluster, _ = find(root, 'EFI')
_, boot_cluster, _ = find(root, 'BOOT')
assert b'module_path: boot():/boot/apps/probe32.elf' in read_chain(conf_cluster, conf_size)
boot_dir = read_chain(boot_cluster, bps)
_, kernel_cluster, kernel_size = find(boot_dir, 'NEXTOS  ELF')
_, apps_cluster, _ = find(boot_dir, 'APPS')
apps_dir = read_chain(apps_cluster, bps)
_, module_cluster, module_size = find(apps_dir, 'PROBE32 ELF')
assert read_chain(kernel_cluster, kernel_size) == kernel_path.read_bytes()
assert read_chain(module_cluster, module_size) == module_path.read_bytes()
efi_dir = read_chain(efi_cluster, bps)
_, boot_efi_cluster, _ = find(efi_dir, 'BOOT')
boot_efi_dir = read_chain(boot_efi_cluster, bps)
_, loader_cluster, loader_size = find(boot_efi_dir, 'BOOTX64 EFI')
assert read_chain(loader_cluster, loader_size)[:2] == b'MZ'
print('FAT16 ESP verification: PASS (Limine config, EFI loader, x86_64 kernel, ELF32 module)')
