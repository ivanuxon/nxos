#include <stdbool.h>
#include <stdint.h>
#include "ps2_kbd.h"

#define KBD_DATA_PORT   0x60
#define KBD_STATUS_PORT 0x64
#define KBD_STAT_OBF    0x01

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

/* Scancode Set 1 (без Shift) */
static const char scancode_map[128] = {
    0,    27,  '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b',
    '\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n',
    0,    'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`',
    0,    '\\','z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', 0,
    '*',  0,   ' '
};

/* Scancode Set 1 (с Shift) */
static const char scancode_shift_map[128] = {
    0,    27,  '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', '\b',
    '\t', 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', '\n',
    0,    'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~',
    0,    '|', 'Z', 'X', 'C', 'V', 'B', 'N', 'M', '<', '>', '?', 0,
    '*',  0,   ' '
};

char kbd_getchar_poll(void) {
    static bool shift = false;
    static bool extended = false;

    if ((inb(KBD_STATUS_PORT) & KBD_STAT_OBF) == 0) {
        return 0;
    }

    uint8_t sc = inb(KBD_DATA_PORT);

    if (sc == 0xE0) {
        extended = true;
        return 0;
    }

    if (extended) {
        extended = false;
        return 0;
    }

    /* Отпускание клавиши */
    if (sc & 0x80) {
        uint8_t released = sc & 0x7F;
        if (released == 0x2A || released == 0x36) {
            shift = false;
        }
        return 0;
    }

    /* Нажатие Shift */
    if (sc == 0x2A || sc == 0x36) {
        shift = true;
        return 0;
    }

    if (sc < 128) {
        return shift ? scancode_shift_map[sc] : scancode_map[sc];
    }

    return 0;
}
