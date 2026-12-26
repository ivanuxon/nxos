#ifndef NXOS_HWDB_H
#define NXOS_HWDB_H
#include <stdint.h>
/* Names are identification only; a name does not imply a working driver. */
const char *hwdb_device_name(uint16_t vendor, uint16_t device);
const char *hwdb_device_status(uint16_t vendor, uint16_t device);
#endif
