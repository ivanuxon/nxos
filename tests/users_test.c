#include <stdio.h>
#include "modules/users.h"

int main(void) {
    users_init();
    if (user_current_uid() != 1000 || user_is_root()) return 1;
    /* Passwordless first-boot accounts intentionally have unrestricted access. */
    if (!user_has_cap(1000, USER_CAP_USER_ADMIN)) return 2;
    if (user_authenticate(1000, "") != 0) return 18;
    if (user_sudo_enter("") != 1000 || !user_is_root()) return 19;
    user_restore_uid(1000);
    if (user_set_password(1000, "test-user-pass") != 0) return 3;
    if (!user_has_cap(1000, USER_CAP_FILE_WRITE)) return 4;
    if (user_has_cap(1000, USER_CAP_USER_ADMIN)) return 5;
    if (user_authenticate(1000, "test-user-pass") != 0) return 5;
    if (user_authenticate(1000, "wrong-password") == 0) return 6;
    if (user_sudo_enter("wrong-password") != 0xFFFFFFFFu) return 7;
    if (user_sudo_enter("test-user-pass") != 1000 || !user_is_root()) return 8;
    if (user_add("root2", 0, 0, "/root2") == 0) return 9;
    if (user_add("reserved", 0xFFFFFFFFu, 0, "/home/reserved") == 0) return 20;
    if (user_add("name with spaces", 1002, 1002, "/home/bad") == 0) return 21;
    if (user_add("name/with/slash", 1002, 1002, "/home/bad") == 0) return 22;
    if (user_add("this_username_is_far_too_long_for_the_table", 1002, 1002, "/home/bad") == 0) return 23;
    if (user_add("tester", 1001, 1001, "/home/tester") != 0) return 10;
    if (user_add("tester", 1002, 1002, "/home/duplicate") == 0) return 24;
    if (user_add("other", 1002, 1002, "/home/other-path-that-is-longer-than-the-fixed-home-path-buffer-and-must-be-rejected") == 0) return 25;
    if (user_set_password(1001, "x") == 0) return 26;
    if (user_set_password(1001, "this-password-is-deliberately-longer-than-the-terminal-input-buffer-and-must-be-rejected-because-it-exceeds-ninety-five-characters-1234567890") == 0) return 27;
    if (user_set_password(1001, "tester-pass") != 0) return 11;
    if (user_set_capabilities(1001, USER_CAP_PACKAGE_INSTALL) != 0) return 11;
    if (!user_has_cap(1001, USER_CAP_PACKAGE_INSTALL)) return 12;
    if (user_has_cap(1001, USER_CAP_FILE_WRITE)) return 13;
    user_restore_uid(1000);
    if (user_is_root() || user_current_uid() != 1000) return 14;
    if (!user_is_logged_in()) return 15;
    if (user_exit() != 0 || user_is_logged_in()) return 16;
    if (user_switch_authenticated(1000, "test-user-pass") != 0 || !user_is_logged_in()) return 17;
    /* su replaces the old session; exit logs out instead of restoring it. */
    if (user_switch_authenticated(0, "") != 0 || !user_is_root()) return 28;
    if (user_exit() != 0 || user_is_logged_in()) return 29;
    /* A fresh login starts a new session and can be terminated independently. */
    if (user_switch_authenticated(1000, "test-user-pass") != 0 || !user_is_logged_in()) return 30;
    if (user_exit() != 0 || user_is_logged_in()) return 31;
    puts("User Manager test: PASS");
    return 0;
}
