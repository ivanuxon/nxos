#ifndef GARMONYKERNEL_FAULT_H
#define GARMONYKERNEL_FAULT_H

#include <stdint.h>

typedef enum {
    FAULT_HARDWARE = 0,
    FAULT_SYSTEM = 1,
    FAULT_USER = 2
} fault_type_t;

typedef enum {
    FAULT_WARNING = 0,
    FAULT_ERROR = 1,
    FAULT_FATAL = 2
} fault_level_t;

void fault_report(fault_type_t type, fault_level_t level,
                  const char *subsystem, const char *message, int64_t code);
__attribute__((noreturn)) void fault_panic(const char *subsystem,
                                           const char *message, uint64_t code);

#endif
