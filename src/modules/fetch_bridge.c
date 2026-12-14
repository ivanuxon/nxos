#include "fetch_bridge.h"

static const char *status_to_reason(ksys_status_t st) {
    if (st == KSYS_KNA) return "kna (kernel_not_allow)";
    return "knk (kernel_not_know)";
}

mod_mem_result_t mod_fetch_query_mem(void) {
    mod_mem_result_t res = {0};
    ksys_status_t st = ksys_get_mem_info(&res.mem);
    res.status = st;
    if (st == KSYS_OK) {
        res.ok = 1;
    } else {
        res.ok = 0;
        res.reason = status_to_reason(st);
    }
    return res;
}

mod_fb_result_t mod_fetch_query_fb(void) {
    mod_fb_result_t res = {0};
    ksys_status_t st = ksys_get_fb_info(&res.fb);
    res.status = st;
    if (st == KSYS_OK) {
        res.ok = 1;
    } else {
        res.ok = 0;
        res.reason = status_to_reason(st);
    }
    return res;
}

mod_boot_result_t mod_fetch_query_boot(void) {
    mod_boot_result_t res = {0};
    ksys_status_t st = ksys_get_boot_info(&res.boot);
    res.status = st;
    if (st == KSYS_OK && res.boot) {
        res.ok = 1;
    } else {
        res.ok = 0;
        res.reason = status_to_reason(st == KSYS_OK ? KSYS_KNK : st);
    }
    return res;
}
