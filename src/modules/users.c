#include "users.h"
#include "../kernel/klib.h"
#include <stddef.h>

static user_t user_table[MAX_USERS];
static uint32_t current_uid = 0;
static uint32_t prev_uid = 0;

void users_init(void) {
    memset(user_table, 0, sizeof(user_table));
    user_add("root", 0, 0, "/root");
    current_uid = 0;
    prev_uid = 0;
}

int user_add(const char *name, uint32_t uid, uint32_t gid, const char *home) {
    if (!name || !home) return -1;
    for (int i = 0; i < MAX_USERS; i++) {
        if (!user_table[i].active) {
            user_table[i].uid = uid;
            user_table[i].gid = gid;
            strncpy(user_table[i].name, name, MAX_USERNAME - 1);
            strncpy(user_table[i].home, home, MAX_HOME_PATH - 1);
            user_table[i].active = 1;
            return 0;
        }
    }
    return -2;
}

user_t* user_get_by_uid(uint32_t uid) {
    for (int i = 0; i < MAX_USERS; i++) {
        if (user_table[i].active && user_table[i].uid == uid) {
            return &user_table[i];
        }
    }
    return NULL;
}

user_t* user_get_by_name(const char *name) {
    for (int i = 0; i < MAX_USERS; i++) {
        if (user_table[i].active && strcmp(user_table[i].name, name) == 0) {
            return &user_table[i];
        }
    }
    return NULL;
}

int user_switch(uint32_t uid) {
    user_t *u = user_get_by_uid(uid);
    if (!u) return -1;
    if (uid == 0 && current_uid != 0) return -2;
    prev_uid = current_uid;
    current_uid = uid;
    return 0;
}

int user_exit(void) {
    if (current_uid == 0) return -1;
    current_uid = prev_uid;
    prev_uid = 0;
    return 0;
}

uint32_t user_current_uid(void) {
    return current_uid;
}

int user_is_root(void) {
    return current_uid == 0;
}
