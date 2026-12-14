#include "nap.h"
#include "../users.h"
#include "../../drivers/net_drv.h"
#include "../../kernel/vfs.h"
#include "../../kernel/klib.h"

static uint32_t simple_checksum(const uint8_t *data, uint32_t len) {
    uint32_t sum = 0;
    for (uint32_t i = 0; i < len; i++) {
        sum = (sum << 5) + sum + data[i];
    }
    return sum;
}

static int ensure_bin_dir(void) {
    int bin_idx = vfs_find(0, "bin");
    if (bin_idx >= 0) return bin_idx;
    return vfs_mkdir(0, "bin");
}

int napi_verify_package(const uint8_t *raw_data, uint32_t total_size) {
    if (!raw_data || total_size < sizeof(nap_header_t)) return -1;

    const nap_header_t *hdr = (const nap_header_t *)raw_data;
    if (hdr->magic != NAP_MAGIC) return -2;
    if (hdr->format_ver != NAP_VERSION) return -3;
    if (sizeof(nap_header_t) + hdr->payload_size > total_size) return -4;

    const uint8_t *payload = raw_data + sizeof(nap_header_t);
    if (simple_checksum(payload, hdr->payload_size) != hdr->checksum) return -5;

    return 0;
}

int napi_install_from_buffer(const uint8_t *raw_data, uint32_t total_size) {
    if (!user_is_root()) return -10;

    int err = napi_verify_package(raw_data, total_size);
    if (err != 0) return err;

    const nap_header_t *hdr = (const nap_header_t *)raw_data;
    const uint8_t *payload = raw_data + sizeof(nap_header_t);

    int bin_idx = ensure_bin_dir();
    if (bin_idx < 0) return -12;

    int file_idx = vfs_find(bin_idx, hdr->pkg_name);
    if (file_idx < 0) {
        file_idx = vfs_create_file(bin_idx, hdr->pkg_name);
    }
    if (file_idx < 0) return -13;

    int written = vfs_write(file_idx, 0, (const char *)payload, hdr->payload_size, 1);
    return (written < 0) ? -14 : 0;
}

int napi_install_remote(const char *repo_url, const char *pkg_name) {
    if (!user_is_root()) return -10;
    if (!repo_url || !pkg_name) return -11;

    char full_url[160];
    full_url[0] = '\0';
    strncat(full_url, repo_url, sizeof(full_url) - 1);
    strncat(full_url, "/", sizeof(full_url) - strlen(full_url) - 1);
    strncat(full_url, pkg_name, sizeof(full_url) - strlen(full_url) - 1);
    strncat(full_url, ".nap", sizeof(full_url) - strlen(full_url) - 1);

    static uint8_t download_buf[65536];
    uint32_t downloaded = 0;

    if (net_http_get(full_url, download_buf, sizeof(download_buf), &downloaded) != 0) {
        return -20;
    }

    return napi_install_from_buffer(download_buf, downloaded);
}
