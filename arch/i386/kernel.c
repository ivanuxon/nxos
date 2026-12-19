#include <stdint.h>

static volatile uint16_t* vga_buffer = (uint16_t*)0xB8000;
static int terminal_row = 0;
static int terminal_col = 0;

// Низкоуровневый ввод-вывод портов
uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

void kclear(void) {
    for (int y = 0; y < 25; y++) {
        for (int x = 0; x < 80; x++) {
            vga_buffer[y * 80 + x] = (0x0A << 8) | ' ';
        }
    }
    terminal_row = 0;
    terminal_col = 0;
}

void kscroll(void) {
    for (int y = 1; y < 25; y++) {
        for (int x = 0; x < 80; x++) {
            vga_buffer[(y - 1) * 80 + x] = vga_buffer[y * 80 + x];
        }
    }
    for (int x = 0; x < 80; x++) {
        vga_buffer[24 * 80 + x] = (0x0A << 8) | ' ';
    }
    terminal_row = 24;
}

void kputchar(char c) {
    if (c == '\n') {
        terminal_col = 0;
        terminal_row++;
    } else if (c == '\b') {
        if (terminal_col > 0) {
            terminal_col--;
            vga_buffer[terminal_row * 80 + terminal_col] = (0x0A << 8) | ' ';
        }
    } else {
        vga_buffer[terminal_row * 80 + terminal_col] = (0x0A << 8) | c;
        terminal_col++;
        if (terminal_col >= 80) {
            terminal_col = 0;
            terminal_row++;
        }
    }
    if (terminal_row >= 25) {
        kscroll();
    }
}

void kputs(const char* str) {
    for (int i = 0; str[i] != '\0'; i++) {
        kputchar(str[i]);
    }
}

extern void terminal_run(void);

void kernel_main(void) {
    kclear();
    kputs("=====================================\n");
    kputs("           NextOS Kernel          \n");
    kputs("=====================================\n\n");
    kputs("[ OK ] Core initialized successfully.\n");
    kputs("[ OK ] Launching NextOS Shell...\n\n");
    
    terminal_run();
}