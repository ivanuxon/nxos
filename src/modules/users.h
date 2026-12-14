#ifndef MODULES_USERS_H
#define MODULES_USERS_H

#include <stdint.h>

#define MAX_USERS 32
#define MAX_USERNAME 32
#define MAX_HOME_PATH 64

typedef struct {
    uint32_t uid;
    uint32_t gid;
    char name[MAX_USERNAME];
    char home[MAX_HOME_PATH];
    uint8_t active;
} user_t;

void users_init(void);
int user_add(const char *name, uint32_t uid, uint32_t gid, const char *home);
user_t* user_get_by_uid(uint32_t uid);
user_t* user_get_by_name(const char *name);
int user_switch(uint32_t uid);
int user_exit(void);
uint32_t user_current_uid(void);
int user_is_root(void);

#endif
