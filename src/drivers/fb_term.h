#ifndef FB_TERM_H
#define FB_TERM_H

#include <stddef.h>
#include <stdint.h>
#include "limine.h"

void term_init(struct limine_framebuffer *fb);
void term_clear(uint32_t bg_color);
void term_set_colors(uint32_t fg, uint32_t bg);
void term_putc(char c);
void term_puts(const char *s);
void term_put_hex64(uint64_t val);

#endif
