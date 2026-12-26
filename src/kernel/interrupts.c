#include <stdint.h>
#include "interrupts.h"
#include "fault.h"
#include "../drivers/fb_term.h"

#define IDT_ENTRIES 256
#define IDT_PRESENT 0x80
#define IDT_INTERRUPT_GATE 0x0E

typedef struct __attribute__((packed)) {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t ist;
    uint8_t type_attr;
    uint16_t offset_mid;
    uint32_t offset_high;
    uint32_t reserved;
} idt_entry_t;

typedef struct __attribute__((packed)) {
    uint16_t limit;
    uint64_t base;
} idtr_t;

typedef struct {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rdi, rsi, rbp, rdx, rcx, rbx, rax;
    uint64_t vector, error_code, rip, cs, rflags;
} interrupt_frame_t;

extern void *isr_stub_table[32];
static idt_entry_t idt[IDT_ENTRIES] __attribute__((aligned(16)));

static void idt_set_gate(uint8_t vector, void *handler, uint16_t selector) {
    uint64_t addr = (uint64_t)handler;
    idt[vector].offset_low = (uint16_t)addr;
    idt[vector].selector = selector;
    idt[vector].ist = 0;
    idt[vector].type_attr = IDT_PRESENT | IDT_INTERRUPT_GATE;
    idt[vector].offset_mid = (uint16_t)(addr >> 16);
    idt[vector].offset_high = (uint32_t)(addr >> 32);
    idt[vector].reserved = 0;
}

static const char *exception_name(uint64_t v) {
    static const char *names[32] = {
        "Divide Error", "Debug", "Non-maskable Interrupt", "Breakpoint",
        "Overflow", "Bound Range Exceeded", "Invalid Opcode", "Device Not Available",
        "Double Fault", "Coprocessor Segment Overrun", "Invalid TSS", "Segment Not Present",
        "Stack-Segment Fault", "General Protection Fault", "Page Fault", "Reserved",
        "x87 Floating-Point", "Alignment Check", "Machine Check", "SIMD Floating-Point",
        "Virtualization", "Control Protection", "Reserved", "Reserved", "Reserved",
        "Reserved", "Reserved", "Reserved", "Hypervisor Injection", "VMM Communication",
        "Security", "Reserved"
    };
    return v < 32 ? names[v] : "Unknown";
}

static void print_hex(uint64_t value) {
    static const char digits[] = "0123456789ABCDEF";
    term_puts("0x");
    for (int i = 60; i >= 0; i -= 4) term_putc(digits[(value >> i) & 0xF]);
}

__attribute__((noreturn)) void interrupt_exception_handler(interrupt_frame_t *f) {
    __asm__ volatile("cli");
    term_set_colors(0x00FFFFFF, 0x00A00000);
    term_puts("\nCPU exception: "); term_puts(exception_name(f->vector));
    term_puts(" (vector "); print_hex(f->vector); term_puts(")\n");
    term_puts("Error code: "); print_hex(f->error_code);
    term_puts(" | RIP: "); print_hex(f->rip);
    term_puts(" | CS: "); print_hex(f->cs);
    term_puts(" | RFLAGS: "); print_hex(f->rflags);
    if (f->vector == 14) {
        uint64_t cr2;
        __asm__ volatile("mov %%cr2, %0" : "=r"(cr2));
        term_puts(" | CR2: "); print_hex(cr2);
    }
    fault_panic("CPU/IDT", exception_name(f->vector), f->error_code);
}

void interrupts_init(void) {
    uint16_t cs;
    __asm__ volatile("mov %%cs, %0" : "=r"(cs));
    for (unsigned i = 0; i < 32; ++i) idt_set_gate((uint8_t)i, isr_stub_table[i], cs);
    idtr_t idtr = { .limit = (uint16_t)(sizeof(idt) - 1), .base = (uint64_t)&idt[0] };
    __asm__ volatile("lidt %0" : : "m"(idtr));
}
