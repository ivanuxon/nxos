#include "net_stack.h"
#include <string.h>

#define ETH_TYPE_IPV4 0x0800u
#define ETH_TYPE_ARP  0x0806u
#define IP_PROTO_ICMP 1u
#define IP_PROTO_UDP  17u
#define ARP_ENTRIES 8u
#define UDP_SOCKETS 8u
#define ARP_REQUEST 1u
#define ARP_REPLY 2u
#define IP_HEADER_MIN 20u
#define UDP_HEADER_LEN 8u
#define ICMP_HEADER_LEN 8u

static net_stack_config_t g_cfg;
static net_link_send_fn g_send;
static uint8_t g_tx[NET_FRAME_MAX];
static uint16_t g_ip_id;

typedef struct { uint32_t ip; uint8_t mac[6]; uint8_t valid; } arp_entry_t;
typedef struct { uint16_t port; net_udp_receive_fn callback; void *context; } udp_socket_t;
static arp_entry_t g_arp[ARP_ENTRIES];
static udp_socket_t g_udp[UDP_SOCKETS];

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(((uint16_t)p[0] << 8) | p[1]); }
static uint32_t rd32(const uint8_t *p) { return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3]; }
static void wr16(uint8_t *p, uint16_t v) { p[0]=(uint8_t)(v>>8); p[1]=(uint8_t)v; }
static void wr32(uint8_t *p, uint32_t v) { p[0]=(uint8_t)(v>>24); p[1]=(uint8_t)(v>>16); p[2]=(uint8_t)(v>>8); p[3]=(uint8_t)v; }
uint32_t net_ipv4_from_bytes(const uint8_t a[4]) { return a ? rd32(a) : 0; }

uint16_t net_checksum(const void *data, size_t length) {
    const uint8_t *p=(const uint8_t *)data; uint32_t sum=0;
    while (length >= 2) { sum += rd16(p); p += 2; length -= 2; }
    if (length) sum += (uint16_t)((uint16_t)p[0] << 8);
    while (sum >> 16) sum=(sum & 0xFFFFu)+(sum >> 16);
    return (uint16_t)~sum;
}

static int mac_equal(const uint8_t *a,const uint8_t *b) { for(unsigned i=0;i<6;i++) if(a[i]!=b[i]) return 0; return 1; }
static int ip_is_zero(uint32_t ip) { return ip==0; }
static uint32_t local_ip(void) { return net_ipv4_from_bytes(g_cfg.ipv4); }
static uint32_t gateway_ip(void) { return net_ipv4_from_bytes(g_cfg.gateway); }
static int emit(uint16_t len) { return g_send ? g_send(g_tx,len) : -1; }

static int arp_lookup(uint32_t ip,uint8_t mac[6]) {
    for(unsigned i=0;i<ARP_ENTRIES;i++) if(g_arp[i].valid && g_arp[i].ip==ip) { memcpy(mac,g_arp[i].mac,6); return 0; }
    return -1;
}
static void arp_store(uint32_t ip,const uint8_t mac[6]) {
    if(!ip || !mac) return;
    unsigned slot=0; for(unsigned i=0;i<ARP_ENTRIES;i++) { if(g_arp[i].valid && g_arp[i].ip==ip) { slot=i; goto save; } if(!g_arp[i].valid) { slot=i; goto save; } }
save: g_arp[slot].ip=ip; memcpy(g_arp[slot].mac,mac,6); g_arp[slot].valid=1;
}
static int send_arp(uint16_t operation,uint32_t target_ip,const uint8_t target_mac[6]) {
    uint8_t *f=g_tx; memset(f,0,42); memset(f,0xFF,6); memcpy(f+6,g_cfg.mac,6); wr16(f+12,ETH_TYPE_ARP);
    uint8_t *a=f+14; wr16(a,1); wr16(a+2,ETH_TYPE_IPV4); a[4]=6; a[5]=4; wr16(a+6,operation);
    memcpy(a+8,g_cfg.mac,6); memcpy(a+14,g_cfg.ipv4,4);
    if (target_mac) memcpy(a + 18, target_mac, 6);
    wr32(a + 24, target_ip);
    if(operation==ARP_REPLY && target_mac) memcpy(f,target_mac,6);
    return emit(42);
}
static void handle_arp(const uint8_t *f,uint16_t len) {
    if (len < 42) return;
    const uint8_t *a = f + 14;
    if(rd16(a)!=1 || rd16(a+2)!=ETH_TYPE_IPV4 || a[4]!=6 || a[5]!=4) return;
    uint16_t op=rd16(a+6); uint32_t sender=rd32(a+14), target=rd32(a+24);
    arp_store(sender,a+8);
    if(op==ARP_REQUEST && target==local_ip() && !ip_is_zero(local_ip())) send_arp(ARP_REPLY,sender,a+8);
}
static int route_mac(uint32_t destination,uint8_t mac[6]) {
    uint32_t mask=net_ipv4_from_bytes(g_cfg.netmask);
    uint32_t next=(mask && ((destination&mask)==(local_ip()&mask)))?destination:gateway_ip();
    if(!next || arp_lookup(next,mac)<0) { if(next) send_arp(ARP_REQUEST,next,0); return -1; }
    return 0;
}
static int send_ipv4(uint32_t dst,uint8_t protocol,const uint8_t *payload,uint16_t plen) {
    if(!g_send || !g_cfg.configured || plen>NET_ETH_MTU-IP_HEADER_MIN) return -1;
    uint8_t mac[6]; if(route_mac(dst,mac)<0) return -2;
    uint8_t *f=g_tx; memcpy(f,mac,6); memcpy(f+6,g_cfg.mac,6); wr16(f+12,ETH_TYPE_IPV4);
    uint8_t *ip=f+14; memset(ip,0,20); ip[0]=0x45; wr16(ip+2,(uint16_t)(20+plen)); wr16(ip+4,++g_ip_id); wr16(ip+6,0x4000); ip[8]=64; ip[9]=protocol;
    wr32(ip+12,local_ip()); wr32(ip+16,dst); wr16(ip+10,net_checksum(ip,20)); memcpy(ip+20,payload,plen);
    return emit((uint16_t)(14+20+plen));
}
static void handle_udp(uint32_t src,uint32_t dst,const uint8_t *p,uint16_t len) {
    if (len < UDP_HEADER_LEN) return;
    uint16_t sport = rd16(p), dport = rd16(p + 2), ulen = rd16(p + 4);
    if(ulen<8 || ulen>len) return;
    for(unsigned i=0;i<UDP_SOCKETS;i++) if(g_udp[i].callback && g_udp[i].port==dport) {
        g_udp[i].callback(src,sport,p+8,(uint16_t)(ulen-8),g_udp[i].context); break;
    }
    (void)dst;
}
static void handle_icmp(uint32_t src,const uint8_t *p,uint16_t len) {
    if(len<ICMP_HEADER_LEN || p[0]!=8 || net_checksum(p,len)!=0) return;
    uint8_t reply[NET_ETH_MTU-IP_HEADER_MIN]; if(len>sizeof(reply)) return;
    memcpy(reply,p,len); reply[0]=0; reply[2]=reply[3]=0; wr16(reply+2,net_checksum(reply,len));
    (void)send_ipv4(src,IP_PROTO_ICMP,reply,len);
}
static void handle_ipv4(const uint8_t *p,uint16_t len) {
    if(len<IP_HEADER_MIN || (p[0]>>4)!=4) return;
    uint8_t ihl=(uint8_t)((p[0]&15u)*4u); if(ihl<20 || ihl>len || net_checksum(p,ihl)!=0) return;
    uint16_t total=rd16(p+2); if(total<ihl || total>len || (rd16(p+6)&0x3FFFu)) return;
    uint32_t src=rd32(p+12),dst=rd32(p+16); if(dst!=local_ip() && dst!=0xFFFFFFFFu) return;
    const uint8_t *payload=p+ihl; uint16_t plen=(uint16_t)(total-ihl);
    if(p[9]==IP_PROTO_ICMP) handle_icmp(src,payload,plen);
    else if(p[9]==IP_PROTO_UDP) handle_udp(src,dst,payload,plen);
}

int net_stack_init(const net_stack_config_t *config,net_link_send_fn send) {
    if (!config || !send) return -1;
    g_cfg = *config;
    g_send = send;
    memset(g_arp, 0, sizeof(g_arp));
    memset(g_udp, 0, sizeof(g_udp));
    g_ip_id = 1;
    return 0;
}
void net_stack_set_ipv4(const uint8_t a[4],const uint8_t m[4],const uint8_t g[4]) {
    if (!a || !m || !g) return;
    memcpy(g_cfg.ipv4, a, 4);
    memcpy(g_cfg.netmask, m, 4);
    memcpy(g_cfg.gateway, g, 4);
    g_cfg.configured = (a[0] | a[1] | a[2] | a[3]) != 0;
}
int net_stack_udp_bind(uint16_t port,net_udp_receive_fn cb,void *ctx) {
    if(!port || !cb) return -1;
    for(unsigned i=0;i<UDP_SOCKETS;i++) if(g_udp[i].callback && g_udp[i].port==port) return -2;
    for(unsigned i=0;i<UDP_SOCKETS;i++) if(!g_udp[i].callback) { g_udp[i].port=port; g_udp[i].callback=cb; g_udp[i].context=ctx; return 0; }
    return -3;
}
int net_stack_udp_send_bootstrap(uint16_t sport,uint16_t dport,const void *payload,uint16_t len) {
    uint8_t packet[NET_ETH_MTU-IP_HEADER_MIN];
    if ((!payload && len) || len > sizeof(packet)-8 || !sport || !dport || !g_send) return -1;
    memset(packet,0,8); wr16(packet,sport); wr16(packet+2,dport);
    wr16(packet+4,(uint16_t)(8+len)); if(len) memcpy(packet+8,payload,len);
    uint8_t *f=g_tx; memset(f,0xFF,6); memcpy(f+6,g_cfg.mac,6); wr16(f+12,ETH_TYPE_IPV4);
    uint8_t *ip=f+14; memset(ip,0,20); ip[0]=0x45; wr16(ip+2,(uint16_t)(28+len));
    wr16(ip+4,++g_ip_id); wr16(ip+6,0); ip[8]=64; ip[9]=IP_PROTO_UDP;
    wr32(ip+12,0); wr32(ip+16,0xFFFFFFFFu); wr16(ip+10,net_checksum(ip,20));
    memcpy(ip+20,packet,8+len); return emit((uint16_t)(14+28+len));
}

int net_stack_udp_send(uint32_t dst,uint16_t sport,uint16_t dport,const void *payload,uint16_t len) {
    uint8_t packet[NET_ETH_MTU-IP_HEADER_MIN]; if((!payload && len) || len>sizeof(packet)-8 || !sport || !dport) return -1;
    memset(packet,0,8); wr16(packet,sport); wr16(packet+2,dport); wr16(packet+4,(uint16_t)(8+len)); if(len) memcpy(packet+8,payload,len);
    return send_ipv4(dst,IP_PROTO_UDP,packet,(uint16_t)(8+len));
}
void net_stack_input(const uint8_t *f,uint16_t len) {
    if(!f || len<14 || len>NET_FRAME_MAX) return;
    if(!mac_equal(f,g_cfg.mac) && !(f[0]==0xFF&&f[1]==0xFF&&f[2]==0xFF&&f[3]==0xFF&&f[4]==0xFF&&f[5]==0xFF)) return;
    uint16_t type = rd16(f + 12);
    if (type == ETH_TYPE_ARP) {
        handle_arp(f, len);
    } else if (type == ETH_TYPE_IPV4) {
        if (len >= 34) arp_store(rd32(f + 28), f + 6);
        handle_ipv4(f + 14, (uint16_t)(len - 14));
    }
}
