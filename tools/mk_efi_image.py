#!/usr/bin/env python3
"""Build a self-contained FAT16 EFI System Partition image for Limine."""
from pathlib import Path
import math
import struct
import sys

if len(sys.argv) != 6:
    raise SystemExit(f"usage: {sys.argv[0]} OUT EFI_APP LIMINE_CONF KERNEL ELF32_MODULE")

OUT, EFI, CONF, KERNEL, ELF32_MODULE = map(Path, sys.argv[1:])
SECTOR = 512
TOTAL_SECTORS = 32768             # 16 MiB FAT16 ESP
RESERVED_SECTORS = 1
FAT_COUNT = 2
ROOT_ENTRIES = 512
ROOT_SECTORS = ROOT_ENTRIES * 32 // SECTOR
SECTORS_PER_CLUSTER = 1

# Solve FAT size and data-cluster count together. FAT16 uses 2 bytes/entry.
fat_sectors = 1
while True:
    data_sectors = TOTAL_SECTORS - RESERVED_SECTORS - FAT_COUNT * fat_sectors - ROOT_SECTORS
    clusters = data_sectors // SECTORS_PER_CLUSTER
    required = math.ceil((clusters + 2) * 2 / SECTOR)
    if required == fat_sectors:
        break
    fat_sectors = required
if not (4085 <= clusters < 65525):
    raise SystemExit(f"invalid FAT16 cluster count: {clusters}")

DATA_START = RESERVED_SECTORS + FAT_COUNT * fat_sectors + ROOT_SECTORS
image = bytearray(TOTAL_SECTORS * SECTOR)

# FAT16 BIOS Parameter Block.
boot = bytearray(SECTOR)
boot[0:3] = b'\xeb\x3c\x90'
boot[3:11] = b'NXOSFAT '
struct.pack_into('<HBHBHHBHHHII', boot, 11,
                 SECTOR, SECTORS_PER_CLUSTER, RESERVED_SECTORS, FAT_COUNT,
                 ROOT_ENTRIES, TOTAL_SECTORS, 0xF8, fat_sectors,
                 63, 255, 0, 0)
boot[36] = 0x80
boot[38] = 0x29
struct.pack_into('<I', boot, 39, 0x4E584F53)
boot[43:54] = b'NEXTOS EFI '
boot[54:62] = b'FAT16   '
boot[510:512] = b'\x55\xaa'
image[:SECTOR] = boot

fat = bytearray(fat_sectors * SECTOR)
struct.pack_into('<HH', fat, 0, 0xFFF8, 0xFFFF)
next_cluster = 2

def alloc(data: bytes) -> int:
    global next_cluster
    count = max(1, math.ceil(len(data) / (SECTOR * SECTORS_PER_CLUSTER)))
    if next_cluster + count > clusters + 2:
        raise SystemExit(f"EFI image full while allocating {len(data)} bytes")
    chain = list(range(next_cluster, next_cluster + count))
    next_cluster += count
    for i, cluster in enumerate(chain):
        value = chain[i + 1] if i + 1 < len(chain) else 0xFFFF
        struct.pack_into('<H', fat, cluster * 2, value)
    for i, cluster in enumerate(chain):
        chunk = data[i * SECTOR:(i + 1) * SECTOR]
        start = (DATA_START + cluster - 2) * SECTOR
        image[start:start + len(chunk)] = chunk
    return chain[0]

def short(name: str, ext: str = '') -> bytes:
    return name.upper().ljust(8)[:8].encode('ascii') + ext.upper().ljust(3)[:3].encode('ascii')

def entry(name83: bytes, attr: int, cluster: int, size: int = 0) -> bytes:
    result = bytearray(32)
    result[0:11] = name83
    result[11] = attr
    struct.pack_into('<H', result, 26, cluster & 0xFFFF)
    struct.pack_into('<I', result, 28, size)
    return bytes(result)

def lfn_entry(long_name: str, short_name: bytes) -> bytes:
    chars = [ord(ch) for ch in long_name]
    if len(chars) > 13:
        raise SystemExit('LFN helper supports names up to 13 UTF-16 code units')
    chars.append(0)
    chars.extend([0xFFFF] * (13 - len(chars)))
    checksum = 0
    for value in short_name:
        checksum = (((checksum & 1) << 7) | (checksum >> 1)) + value
        checksum &= 0xFF
    result = bytearray(32)
    result[0] = 0x41
    result[11] = 0x0F
    result[12] = 0
    result[13] = checksum
    offsets = (1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30)
    for offset, value in zip(offsets, chars):
        struct.pack_into('<H', result, offset, value)
    return bytes(result)

def directory(entries: list[bytes]) -> bytes:
    raw = b''.join(entries) + b'\x00' * 32
    return raw.ljust(SECTOR, b'\x00')

def dot_entries(self_cluster: int, parent_cluster: int) -> list[bytes]:
    return [entry(short('.'), 0x10, self_cluster),
            entry(short('..'), 0x10, parent_cluster)]

# Files.
efi_data = EFI.read_bytes()
conf_data = CONF.read_bytes()
kernel_data = KERNEL.read_bytes()
elf32_data = ELF32_MODULE.read_bytes()
bootx_cluster = alloc(efi_data)
conf_cluster = alloc(conf_data)
kernel_cluster = alloc(kernel_data)
elf32_cluster = alloc(elf32_data)

# Directory tree: /EFI/BOOT/BOOTX64.EFI and /BOOT/NEXTOS.ELF.
boot_efi_cluster = alloc(directory(
    dot_entries(0, 0) + [entry(short('BOOTX64', 'EFI'), 0x20, bootx_cluster, len(efi_data))]
))
efi_cluster = alloc(directory(
    dot_entries(0, 0) + [entry(short('BOOT'), 0x10, boot_efi_cluster)]
))
apps_dir_cluster = alloc(directory(
    dot_entries(0, 0) + [entry(short('PROBE32', 'ELF'), 0x20, elf32_cluster, len(elf32_data))]
))
boot_kernel_cluster = alloc(directory(
    dot_entries(0, 0) + [
        entry(short('NEXTOS', 'ELF'), 0x20, kernel_cluster, len(kernel_data)),
        entry(short('APPS'), 0x10, apps_dir_cluster)
    ]
))

# Patch correct self/parent cluster numbers into directory dot entries.
def patch_dot(cluster: int, parent: int):
    start = (DATA_START + cluster - 2) * SECTOR
    struct.pack_into('<H', image, start + 26, cluster)
    struct.pack_into('<H', image, start + 32 + 26, parent)
patch_dot(boot_efi_cluster, efi_cluster)
patch_dot(efi_cluster, 0)
patch_dot(boot_kernel_cluster, 0)
patch_dot(apps_dir_cluster, boot_kernel_cluster)

# Fixed root directory: long LIMINE.CONF name plus its 8.3 alias.
root = bytearray(ROOT_SECTORS * SECTOR)
conf_short = short('LIMINE~1', 'CON')
root[0:32] = lfn_entry('limine.conf', conf_short)
root[32:64] = entry(conf_short, 0x20, conf_cluster, len(conf_data))
root[64:96] = entry(short('EFI'), 0x10, efi_cluster)
root[96:128] = entry(short('BOOT'), 0x10, boot_kernel_cluster)
root_start = (RESERVED_SECTORS + FAT_COUNT * fat_sectors) * SECTOR
image[root_start:root_start + len(root)] = root

fat_start = RESERVED_SECTORS * SECTOR
image[fat_start:fat_start + len(fat)] = fat
image[fat_start + len(fat):fat_start + 2 * len(fat)] = fat
OUT.parent.mkdir(parents=True, exist_ok=True)
OUT.write_bytes(image)
print(f'Created {OUT} ({len(image)} bytes), FAT16 ESP, {clusters} clusters')
print(f'EFI loader: {len(efi_data)} bytes; kernel: {len(kernel_data)} bytes; ELF32 module: {len(elf32_data)} bytes; config: {len(conf_data)} bytes')
