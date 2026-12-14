#ifndef NAP_H
#define NAP_H

#include <stdint.h>

#define NAP_MAGIC 0x50414E21 // "!NAP"
#define NAP_VERSION 1

#define NAP_FLAG_NET_ACCESS  (1 << 0)
#define NAP_FLAG_ROOT_ONLY   (1 << 1)

#pragma pack(push, 1)
typedef struct {
    uint32_t magic;
    uint16_t format_ver;
    uint16_t flags;
    char     pkg_name[32];
    char     pkg_ver[16];
    uint32_t payload_size;
    uint32_t checksum;
} nap_header_t;
#pragma pack(pop)

int napi_verify_package(const uint8_t *raw_data, uint32_t total_size);
int napi_install_from_buffer(const uint8_t *raw_data, uint32_t total_size);
int napi_install_remote(const char *repo_url, const char *pkg_name);

#endif
