#ifndef MODULES_USERS_H
#define MODULES_USERS_H

#include <stdint.h>

#define MAX_USERS 32
#define MAX_USERNAME 32
#define MAX_HOME_PATH 64
#define USER_PASSWORD_HASH_SIZE 32
#define USER_PASSWORD_SALT_SIZE 16

#define USER_CAP_USER_ADMIN       (1u << 0)
#define USER_CAP_PACKAGE_INSTALL  (1u << 1)
#define USER_CAP_FILE_WRITE       (1u << 2)
#define USER_CAP_NETWORK          (1u << 3)
#define USER_CAP_SYSTEM_INFO      (1u << 4)
#define USER_CAP_POWER            (1u << 5)
#define USER_CAP_ALL              0xFFFFFFFFu
#define USER_CAP_DEFAULT          (USER_CAP_FILE_WRITE | USER_CAP_SYSTEM_INFO)

typedef struct {
    uint32_t uid;
    uint32_t gid;
    char name[MAX_USERNAME];
    char home[MAX_HOME_PATH];
    uint8_t active;
    uint8_t password_set;
    uint8_t password_salt[USER_PASSWORD_SALT_SIZE];
    uint8_t password_hash[USER_PASSWORD_HASH_SIZE];
    uint32_t capabilities;
} user_t;

void users_init(void);
int user_add(const char *name, uint32_t uid, uint32_t gid, const char *home);
user_t *user_get_by_uid(uint32_t uid);
user_t *user_get_by_name(const char *name);
user_t *user_get_at(unsigned index);
int user_set_password(uint32_t uid, const char *password);
int user_authenticate(uint32_t uid, const char *password);
int user_switch(uint32_t uid);
int user_switch_authenticated(uint32_t uid, const char *password);
int user_exit(void);
int user_is_logged_in(void);
uint32_t user_current_uid(void);
int user_is_root(void);
int user_has_cap(uint32_t uid, uint32_t capability);
int user_set_capabilities(uint32_t uid, uint32_t capabilities);
uint32_t user_get_capabilities(uint32_t uid);
uint32_t user_sudo_enter(const char *password);
void user_restore_uid(uint32_t uid);

#endif
