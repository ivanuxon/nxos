#ifndef NXOS_DHCP_H
#define NXOS_DHCP_H
#include <stdint.h>
#include "net_stack.h"
typedef enum { DHCP_OFF=0, DHCP_SELECTING, DHCP_REQUESTING, DHCP_BOUND, DHCP_FAILED } dhcp_state_t;
int dhcp_start(const uint8_t mac[6]);
void dhcp_poll(void);
dhcp_state_t dhcp_state(void);
int dhcp_get_config(net_stack_config_t *out);
#endif
