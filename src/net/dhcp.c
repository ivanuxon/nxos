#include "dhcp.h"
#include <string.h>
#define DHCP_CLIENT_PORT 68u
#define DHCP_SERVER_PORT 67u
#define DHCP_MAGIC 0x63825363u
#define DHCP_DISCOVER 1u
#define DHCP_OFFER 2u
#define DHCP_REQUEST 3u
#define DHCP_ACK 5u
static uint8_t mac_addr[6], xid[4], offered_ip[4], server_ip[4], mask_ip[4], router_ip[4];
static dhcp_state_t state;
static net_stack_config_t config;
static uint8_t packet[300];
static uint32_t nonce=0x4E584F53u;
static void put32(uint8_t *p,uint32_t v){p[0]=(uint8_t)(v>>24);p[1]=(uint8_t)(v>>16);p[2]=(uint8_t)(v>>8);p[3]=(uint8_t)v;}
static uint32_t get32(const uint8_t*p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
static int zero4(const uint8_t*p){return !(p[0]|p[1]|p[2]|p[3]);}
static int same6(const uint8_t*a,const uint8_t*b){for(unsigned i=0;i<6;i++)if(a[i]!=b[i])return 0;return 1;}
static void base_packet(uint8_t type){memset(packet,0,sizeof(packet));packet[0]=1;packet[1]=1;packet[2]=6;memcpy(packet+4,xid,4);packet[10]=0x80;memcpy(packet+28,mac_addr,6);put32(packet+236,DHCP_MAGIC);packet[240]=53;packet[241]=1;packet[242]=type;packet[243]=255;}
static int send_packet(uint8_t type){
    base_packet(type);
    uint16_t length=244;
    if(type==DHCP_REQUEST){
        packet[243]=50; packet[244]=4; memcpy(packet+245,offered_ip,4);
        packet[249]=54; packet[250]=4; memcpy(packet+251,server_ip,4);
        packet[255]=53; packet[256]=1; packet[257]=DHCP_REQUEST; packet[258]=255; length=259;
    }
    return net_stack_udp_send_bootstrap(DHCP_CLIENT_PORT,DHCP_SERVER_PORT,packet,length);
}
static void receive(uint32_t src,uint16_t sport,const uint8_t*p,uint16_t n,void*ctx){(void)src;(void)ctx;if(sport!=DHCP_SERVER_PORT||n<240||get32(p+4)!=get32(xid)||!same6(p+28,mac_addr)||get32(p+236)!=DHCP_MAGIC)return;uint8_t msg=0;uint8_t yi[4];memcpy(yi,p+16,4);uint8_t mask[4]={0},router[4]={0},server[4]={0};for(unsigned i=240;i<n;){uint8_t tag=p[i++];if(tag==255)break;if(tag==0)continue;if(i>=n)break;uint8_t l=p[i++];if(i+l>n)break;if(tag==53&&l==1)msg=p[i];else if(tag==1&&l==4)memcpy(mask,p+i,4);else if(tag==3&&l>=4)memcpy(router,p+i,4);else if(tag==54&&l==4)memcpy(server,p+i,4);i+=l;}
 if(state==DHCP_SELECTING&&msg==DHCP_OFFER&&!zero4(yi)&&!zero4(server)){memcpy(offered_ip,yi,4);memcpy(server_ip,server,4);memcpy(mask_ip,mask,4);memcpy(router_ip,router,4);state=DHCP_REQUESTING;(void)send_packet(DHCP_REQUEST);}
 else if(state==DHCP_REQUESTING&&msg==DHCP_ACK){memset(&config,0,sizeof(config));memcpy(config.mac,mac_addr,6);memcpy(config.ipv4,yi,4);memcpy(config.netmask,mask_ip,4);memcpy(config.gateway,router_ip,4);config.configured=!zero4(yi);if(config.configured){net_stack_set_ipv4(config.ipv4,config.netmask,config.gateway);state=DHCP_BOUND;}else state=DHCP_FAILED;}}
int dhcp_start(const uint8_t mac[6]){if(!mac)return -1;memcpy(mac_addr,mac,6);nonce=nonce*1664525u+1013904223u;put32(xid,nonce);memset(&config,0,sizeof(config));state=DHCP_SELECTING;if(net_stack_udp_bind(DHCP_CLIENT_PORT,receive,0)<0)return -2;return send_packet(DHCP_DISCOVER);}
void dhcp_poll(void){}
dhcp_state_t dhcp_state(void){return state;}
int dhcp_get_config(net_stack_config_t*out){if(!out||state!=DHCP_BOUND)return -1;*out=config;return 0;}
