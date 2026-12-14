#ifndef NET_DRV_H
#define NET_DRV_H

#include <stdint.h>
#include <stddef.h>

#define NET_MAC_LEN 6
#define NET_IPV4_LEN 4

typedef struct {
    char     name[16];          // Например, "eth0"
    uint8_t  mac[NET_MAC_LEN];
    uint8_t  ip[NET_IPV4_LEN];
    uint8_t  gw[NET_IPV4_LEN];
    uint8_t  link_up;
    int (*send_frame)(const uint8_t *frame, uint16_t len);
    int (*recv_frame)(uint8_t *buf, uint16_t max_len);
} net_dev_t;

int net_drv_register(net_dev_t *dev);
net_dev_t* net_drv_get(const char *name);
int net_drv_set_ipv4(const char *name, const uint8_t ip[4], const uint8_t gw[4]);
int net_http_get(const char *url, uint8_t *out_buf, uint32_t max_len, uint32_t *out_len);

#endif
