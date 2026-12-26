#ifndef NXOS_NET_STACK_H
#define NXOS_NET_STACK_H
#include <stddef.h>
#include <stdint.h>

#define NET_ETH_ALEN 6u
#define NET_IPV4_ADDR_LEN 4u
#define NET_ETH_MTU 1500u
#define NET_FRAME_MAX 1514u

typedef int (*net_link_send_fn)(const uint8_t *frame, uint16_t length);
typedef void (*net_udp_receive_fn)(uint32_t source_ip, uint16_t source_port,
                                   const uint8_t *payload, uint16_t length,
                                   void *context);

typedef struct {
    uint8_t mac[NET_ETH_ALEN];
    uint8_t ipv4[4];
    uint8_t netmask[4];
    uint8_t gateway[4];
    uint8_t configured;
} net_stack_config_t;

/* Small allocation-free Ethernet/ARP/IPv4/ICMP/UDP stack. No NIC is activated
 * by this module; the hardware driver supplies a frame transmitter and calls
 * net_stack_input() for each received Ethernet frame. */
int net_stack_init(const net_stack_config_t *config, net_link_send_fn send);
void net_stack_set_ipv4(const uint8_t address[4], const uint8_t netmask[4],
                        const uint8_t gateway[4]);
int net_stack_udp_bind(uint16_t port, net_udp_receive_fn callback, void *context);
int net_stack_udp_send(uint32_t destination_ip, uint16_t source_port,
                       uint16_t destination_port, const void *payload,
                       uint16_t length);
/* Bootstrap UDP for DHCP before an IPv4 address is configured. */
int net_stack_udp_send_bootstrap(uint16_t source_port, uint16_t destination_port,
                                 const void *payload, uint16_t length);
void net_stack_input(const uint8_t *frame, uint16_t length);
uint32_t net_ipv4_from_bytes(const uint8_t address[4]);
uint16_t net_checksum(const void *data, size_t length);
#endif
