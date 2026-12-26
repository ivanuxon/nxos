#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../src/net/net_stack.h"

static uint8_t last_frame[NET_FRAME_MAX];
static uint16_t last_length;
static int tx(const uint8_t *frame, uint16_t length) {
    assert(length <= sizeof(last_frame));
    memcpy(last_frame, frame, length);
    last_length = length;
    return 0;
}
static uint16_t be16(const uint8_t *p) { return (uint16_t)(((uint16_t)p[0] << 8) | p[1]); }

int main(void) {
    static const uint8_t checksum_vector[] = {
        0x45,0x00,0x00,0x54,0x00,0x00,0x40,0x00,
        0x40,0x01,0x00,0x00,0xC0,0xA8,0x01,0x64,
        0xC0,0xA8,0x01,0x01
    };
    assert(net_checksum(checksum_vector, sizeof(checksum_vector)) == 0xB6F3);

    net_stack_config_t cfg = {0};
    const uint8_t mac[6] = {0x02,0x00,0x00,0x00,0x00,0x10};
    const uint8_t ip[4] = {192,168,1,10};
    const uint8_t mask[4] = {255,255,255,0};
    const uint8_t gw[4] = {192,168,1,1};
    memcpy(cfg.mac, mac, 6);
    memcpy(cfg.ipv4, ip, 4);
    memcpy(cfg.netmask, mask, 4);
    memcpy(cfg.gateway, gw, 4);
    cfg.configured = 1;
    assert(net_stack_init(&cfg, tx) == 0);

    uint8_t request[42] = {0};
    memset(request, 0xFF, 6);
    const uint8_t peer_mac[6] = {0x02,0xAA,0xBB,0xCC,0xDD,0xEE};
    memcpy(request + 6, peer_mac, 6);
    request[12] = 0x08; request[13] = 0x06;
    request[14] = 0x00; request[15] = 0x01;
    request[16] = 0x08; request[17] = 0x00;
    request[18] = 6; request[19] = 4;
    request[20] = 0; request[21] = 1;
    memcpy(request + 22, peer_mac, 6);
    request[28] = 192; request[29] = 168; request[30] = 1; request[31] = 1;
    request[38] = 192; request[39] = 168; request[40] = 1; request[41] = 10;
    net_stack_input(request, sizeof(request));
    assert(last_length == 42);
    assert(be16(last_frame + 20) == 2); /* ARP reply */
    assert(memcmp(last_frame, peer_mac, 6) == 0);
    assert(memcmp(last_frame + 22, mac, 6) == 0);
    puts("net_stack_test: PASS");
    return 0;
}
