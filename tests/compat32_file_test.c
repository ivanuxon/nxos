#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include "../src/compat/elf32.h"

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror("fopen"); return 2; }
    if (fseek(f, 0, SEEK_END) != 0) return 2;
    long n = ftell(f);
    if (n <= 0 || fseek(f, 0, SEEK_SET) != 0) return 2;
    uint8_t *buf = (uint8_t *)malloc((size_t)n);
    if (!buf || fread(buf, 1, (size_t)n, f) != (size_t)n) return 2;
    fclose(f);
    elf32_info_t info;
    elf32_status_t status = elf32_validate(buf, (size_t)n, &info);
    if (status != ELF32_OK) {
        fprintf(stderr, "fixture rejected: %s\n", elf32_status_string(status));
        free(buf); return 1;
    }
    printf("real i386 fixture: PASS (entry=0x%08x, load segments=%u)\n",
           info.entry, (unsigned)info.load_segment_count);
    free(buf);
    return 0;
}
