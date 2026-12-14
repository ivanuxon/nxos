#ifndef MOD_FETCH_BRIDGE_H
#define MOD_FETCH_BRIDGE_H

#include <stdint.h>
#include "../kernel/sys_provider.h"

typedef struct {
    int ok;
    ksys_status_t status;
    const char *reason; /* "kna (kernel_not_allow)" или "permission denied" */
    ksys_mem_info_t mem;
} mod_mem_result_t;

typedef struct {
    int ok;
    ksys_status_t status;
    const char *reason;
    ksys_fb_info_t fb;
} mod_fb_result_t;

typedef struct {
    int ok;
    ksys_status_t status;
    const char *reason;
    const char *boot;
} mod_boot_result_t;

mod_mem_result_t mod_fetch_query_mem(void);
mod_fb_result_t mod_fetch_query_fb(void);
mod_boot_result_t mod_fetch_query_boot(void);

#endif
