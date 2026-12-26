# NXFS — NextOS filesystem namespace

NXFS is the native, case-sensitive namespace layout used by NextOS. It is not a claim of a finished on-disk filesystem: the current VFS is RAM-backed and is rebuilt at boot.

```text
/
├── Core/       kernel-owned core components and modules
├── System/     system configuration, services and state
├── Hardware/   hardware drivers and firmware-related data
├── Users/      independent user environments (root/, user/, ivanux/)
├── Programs/   installed applications
├── Libraries/  shared libraries
├── Devices/    device interfaces
├── Runtime/    volatile runtime state
├── Storage/    storage devices and volumes
├── Logs/       system logs and release information
├── Temporary/  temporary data
└── Boot/       boot assets and boot configuration
```

## Ownership and protection policy

- `/Users/<account>` is the user's environment. The system should not inspect or repair its internal contents as a normal policy. It still enforces access boundaries and resource limits.
- `/Core`, `/System`, `/Hardware`, `/Programs`, `/Libraries`, `/Devices`, `/Runtime`, `/Storage`, `/Logs`, and `/Boot` are protected system namespaces. The current shell's `rm` and `rmdir` refuse removal of these roots and anything below them, regardless of `-f` or `-r`.
- `/Temporary` is not protected by this path-level removal policy.
- A refused removal is a `USER FAULT`, not a kernel panic. This policy is currently path-based and applies to all accounts; per-file ownership, capabilities, mount flags and a privileged maintenance mode are future work.

## Current implementation limits

The VFS is an in-memory node table, not a persistent filesystem. There is no disk format, mount implementation, symlinks, open-file lifetime model, per-node UID/GID/mode metadata, quotas, or full POSIX semantics. `ls -la` reports node type and system/user classification rather than real permission bits. The namespace is case-sensitive. User account records currently point to `/Users/root` and `/Users/user`; account creation and directory provisioning are not yet fully integrated.

## Read-only ext4 parser (initial)

`src/fs/ext4_ro.c` adds a read-only ext4 reader over the `blockdev_t` contract in
`src/fs/blockdev.h`. It validates the ext4 superblock, reads inode metadata,
walks extent trees (depth 0/1/2), reads regular-file data and looks up directory
entries. There are deliberately no write APIs.

This is not yet an automatically mounted disk filesystem: the kernel currently
has no SATA/AHCI, NVMe, USB mass-storage or virtio-blk block-device backend.
A storage driver must register a 512-byte-sector `blockdev_t` before this reader
can access a physical disk. Unsupported ext4 incompat feature flags are rejected
rather than interpreted unsafely. Journal replay is not performed; mount only
reads metadata and data, so use a cleanly unmounted filesystem for testing.

## Partition and filesystem identification layer

`src/fs/partition.c` scans an MBR or a protective-MBR/GPT disk through the
read-only `blockdev_t` interface. GPT header and partition-array CRC32 values
are checked before entries are exposed. The implementation currently accepts
up to 128 GPT entries and returns primary MBR entries; extended MBR/logical
partitions are not implemented yet.

`src/fs/probe.c` identifies ext-family, NTFS, FAT12/16/32, exFAT, Btrfs, XFS
and ISO9660 signatures. Identification is not equivalent to mounting or full
filesystem validation. Only ext4 has an initial file-reading implementation;
NTFS and the other formats are detected, not mounted. No physical block-device
backend is included yet, so these layers can currently be exercised with a
registered/test block device but do not discover SATA/NVMe/USB disks by
hardware on their own.

Run `make test-fs` for host-side MBR/GPT and filesystem-signature tests.
