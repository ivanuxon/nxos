#include <stdint.h>
#include "fault.h"
#include "../drivers/fb_term.h"

static const char *type_name(fault_type_t type) {
    switch (type) {
        case FAULT_HARDWARE: return "HARDWARE FAULT";
        case FAULT_SYSTEM: return "SYSTEM FAULT";
        case FAULT_USER: return "USER FAULT";
        default: return "UNKNOWN FAULT";
    }
}

static const char *level_name(fault_level_t level) {
    switch (level) {
        case FAULT_WARNING: return "WARNING";
        case FAULT_ERROR: return "ERROR";
        case FAULT_FATAL: return "FATAL";
        default: return "UNKNOWN";
    }
}

static void print_hex(uint64_t value) {
    static const char digits[] = "0123456789ABCDEF";
    term_puts("0x");
    int started = 0;
    for (int shift = 60; shift >= 0; shift -= 4) {
        unsigned digit = (unsigned)((value >> shift) & 0xF);
        if (digit || started || shift == 0) {
            term_putc(digits[digit]);
            started = 1;
        }
    }
}

void fault_report(fault_type_t type, fault_level_t level,
                  const char *subsystem, const char *message, int64_t code) {
    term_puts("[GarmonyKernel] ");
    term_puts(type_name(type));
    term_puts(" ["); term_puts(level_name(level)); term_puts("]: ");
    term_puts(subsystem ? subsystem : "unknown subsystem");
    term_puts(": ");
    term_puts(message ? message : "unspecified fault");
    if (code != 0) { term_puts(" (code="); print_hex((uint64_t)code); term_putc(')'); }
    term_putc('\n');
}

__attribute__((noreturn)) void fault_panic(const char *subsystem,
                                           const char *message, uint64_t code) {
    __asm__ volatile("cli");
    term_set_colors(0x00FFFFFF, 0x00A00000);
    term_puts("\n\n!!! GARMONYKERNEL PANIC !!!\n");
    fault_report(FAULT_SYSTEM, FAULT_FATAL, subsystem, message, (int64_t)code);
    term_puts("System halted.\n");
    for (;;) __asm__ volatile("cli; hlt");
}
