# Storage integration status

This patch connects the existing partition/filesystem probing code to the kernel shell
through a read-only block-device registry.

## Implemented
- `blockdev_t` registry with bounded capacity and validation.
- `disks` shell command reports registered block devices and capacity.
- `partitions` shell command scans registered devices for MBR/GPT and probes each
  discovered partition for a filesystem signature.
- Commands require `USER_CAP_SYSTEM_INFO`.
- No write operations are exposed.

## Not implemented
- No AHCI/SATA, NVMe, or USB mass-storage backend is present in this patch.
- Therefore no physical disk is registered at boot yet; `disks` will explicitly
  report that no block-device backend has registered a disk.
- ext4 is not mounted into VFS by this patch. NTFS and other detected formats
  are identification-only, not readable filesystem drivers.

## Verification
- `make x86_64`
- `make test-fs`
- `make test-ext4-ro`
- `make test-users`
- `make test-compat32`
- `make test-net-stack`

These are compile/host-side tests. They do not constitute real-hardware testing.
