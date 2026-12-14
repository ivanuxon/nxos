#include "fetch.h"
#include "../drivers/fb_term.h"
#include "../modules/fetch_bridge.h"

#define BG_COL 0x000D1117

static const char *logo_lines[] = {
    "   _   ___  _____  ____  ",
    "  | \\ | \\ \\/ / _ \\/ ___| ",
    "  |  \\| |\\  / | | \\___ \\ ",
    "  | |\\  |/  \\ |_| |___) |",
    "  |_| \\_/_/\\_\\___/|____/ ",
    "                         "
};

static void put_u64(uint64_t val) {
    char buf[21];
    int i = 0;
    if (val == 0) {
        term_putc('0');
        return;
    }
    while (val > 0 && i < 20) {
        buf[i++] = (char)('0' + (val % 10));
        val /= 10;
    }
    while (i > 0) {
        term_putc(buf[--i]);
    }
}

static void print_info_line(size_t idx) {
    term_set_colors(0x0058A6FF, BG_COL);

    switch (idx) {
        case 0:
            term_puts("OS:     ");
            term_set_colors(0x00E6EDF3, BG_COL);
            term_puts("NXOS / NextOS (x86_64)");
            break;

        case 1: {
            mod_boot_result_t b = mod_fetch_query_boot();
            term_puts("Boot:   ");
            if (b.ok) {
                term_set_colors(0x00E6EDF3, BG_COL);
                term_puts(b.boot);
            } else {
                term_set_colors(0x00FF7B72, BG_COL);
                term_puts(b.reason);
            }
            break;
        }

        case 2:
            term_puts("Term:   ");
            term_set_colors(0x00E6EDF3, BG_COL);
            term_puts("fb_term 8x16");
            break;

        case 3: {
            mod_fb_result_t f = mod_fetch_query_fb();
            term_puts("FB:     ");
            if (f.ok) {
                term_set_colors(0x00E6EDF3, BG_COL);
                put_u64(f.fb.width);
                term_putc('x');
                put_u64(f.fb.height);
                term_puts(" @ ");
                term_put_hex64(f.fb.addr);
            } else {
                term_set_colors(0x00FF7B72, BG_COL);
                term_puts(f.reason);
            }
            break;
        }

        case 4: {
            mod_mem_result_t m = mod_fetch_query_mem();
            term_puts("RAM:    ");
            if (m.ok) {
                term_set_colors(0x00E6EDF3, BG_COL);
                put_u64(m.mem.usable_mib);
                term_puts(" MiB usable / ");
                put_u64(m.mem.detected_mib);
                term_puts(" MiB map");
            } else {
                term_set_colors(0x00FF7B72, BG_COL);
                term_puts(m.reason);
            }
            break;
        }

        case 5: {
            static const uint32_t palette[6] = {
                0x00FF7B72, 0x003FB950, 0x00D29922,
                0x0058A6FF, 0x00BC8CFF, 0x0039C5CF
            };
            for (int p = 0; p < 6; p++) {
                term_set_colors(palette[p], BG_COL);
                term_puts("### ");
            }
            break;
        }

        default:
            break;
    }

    term_set_colors(0x00E6EDF3, BG_COL);
    term_putc('\n');
}

void nap_fetch_print(void) {
    size_t rows = sizeof(logo_lines) / sizeof(logo_lines[0]);
    for (size_t i = 0; i < rows; i++) {
        term_set_colors(0x003FB950, BG_COL);
        term_puts(logo_lines[i]);
        term_puts("  ");
        print_info_line(i);
    }
}
