#include "net_drv.h"
#include <string.h>

#define MAX_NET_DEVS 8
static net_dev_t *devs[MAX_NET_DEVS];
static int dev_count = 0;

int net_drv_register(net_dev_t *dev) {
    if (!dev || dev_count >= MAX_NET_DEVS) return -1;
    devs[dev_count++] = dev;
    return 0;
}

net_dev_t* net_drv_get(const char *name) {
    if (!name) return (dev_count > 0) ? devs[0] : NULL;
    for (int i = 0; i < dev_count; i++) {
        if (devs[i] && strcmp(devs[i]->name, name) == 0) {
            return devs[i];
        }
    }
    return NULL;
}

int net_drv_set_ipv4(const char *name, const uint8_t ip[4], const uint8_t gw[4]) {
    net_dev_t *dev = net_drv_get(name);
    if (!dev || !ip || !gw) return -1;
    memcpy(dev->ip, ip, NET_IPV4_LEN);
    memcpy(dev->gw, gw, NET_IPV4_LEN);
    return 0;
}

// Заглушка под реальный TCP/HTTP-стек поверх send_frame/recv_frame
int net_http_get(const char *url, uint8_t *out_buf, uint32_t max_len, uint32_t *out_len) {
    net_dev_t *dev = net_drv_get(NULL);
    if (!dev || !dev->link_up || !url || !out_buf || !out_len) return -1;
    (void)max_len;
    *out_len = 0;
    return -2; // Подключается к TCP/IP стеку драйвера
}
