#include "blockdev.h"

static blockdev_entry_t devices[BLOCKDEV_MAX];
static size_t device_count;

int blockdev_register(const char *name, const blockdev_t *device) {
    if (!name || !*name || !device || !device->read ||
        device->sector_size != 512 || !device->sector_count ||
        device_count >= BLOCKDEV_MAX) return -1;
    size_t n = 0;
    while (name[n] && n < BLOCKDEV_NAME_MAX) ++n;
    if (name[n]) return -1;
    for (size_t i = 0; i < device_count; ++i) {
        size_t j = 0;
        while (j < n && devices[i].name[j] == name[j]) ++j;
        if (j == n && devices[i].name[j] == 0) return -2;
    }
    for (size_t i = 0; i < n; ++i) devices[device_count].name[i] = name[i];
    devices[device_count].name[n] = 0;
    devices[device_count].device = *device;
    ++device_count;
    return 0;
}

size_t blockdev_count(void) { return device_count; }

const blockdev_entry_t *blockdev_get(size_t index) {
    return index < device_count ? &devices[index] : 0;
}
