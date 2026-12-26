# User Manager

`src/modules/users.c` is shared by the x86_64 and i386 kernels.

## First boot and passwordless accounts

The default session starts as `user` (UID 1000). The built-in accounts are
`root` (UID 0) and `user` (UID 1000). Until an account has a password, that
account is intentionally in first-boot mode:

- login succeeds without asking for a password;
- `su` switches to it without a password prompt;
- `sudo` succeeds without a password prompt;
- all capability checks are allowed for that account.

Usernames are limited to 31 ASCII characters from letters, digits, `_`, `-` and `.`;
the reserved UID `0xFFFFFFFF` cannot be assigned. Passwords must contain 4–95
characters to fit the current terminal input buffers.

This is a convenience mode, not a secure configuration. Set passwords with
`usrmng passwd` and `sudo usrmng passwd root` as appropriate. Once a password
is set, that account's capability mask is enforced.

## Logout and login prompt

`exit` logs out the current session. When no account is logged in, the shell
prints the list of available usernames and waits for `login: <name>`. Accounts
without passwords can be selected immediately; accounts with passwords require
the password.

Use `usrmng list` to see accounts and their capabilities while logged in.

## Permissions

`sudo` authenticates the current account and temporarily changes the effective
shell UID to root; `su <user>` authenticates against the target account.
Capabilities include user administration, package installation, file mutation,
network diagnostics, system diagnostics and power control.

## Limitations

The account database and password hashes are volatile and reset on reboot.
The filesystem is RAM-only, the kernel has no ring-3 process isolation, and
shell permission checks are not a security boundary against arbitrary kernel
code. The current iterated SHA-256 password hash is a bring-up implementation,
not a production password KDF. RDRAND is used for salts when the CPU supports
it; the fallback based on timer/counter state is not cryptographically strong.
There is no lockout policy after repeated failed logins. Configure passwords
only for testing; do not reuse important passwords.

## Session replacement and root authority

`su <account>` performs a full account-session replacement. After successful
authentication, the previous account is not kept on a return stack. The shell
changes its working directory to the target account's home directory and
clears the terminal. `exit` terminates the current login session and returns
to the login prompt; it does not restore the previous account.

`sudo <command>` remains a one-command privilege elevation: it authenticates
the current account, executes the command as UID 0, and restores the caller's
UID when the command returns. It does not create an interactive root session.

UID 0 bypasses NXFS protected-path checks for `rm` and `rmdir`, including
recursive deletion. Non-root accounts remain blocked. The VFS namespace root
node itself is structurally non-removable; this is a VFS invariant, not a
root privilege policy. The current kernel has no general process manager, so
session replacement currently resets account identity, shell state and
working directory; it cannot yet kill independently scheduled user processes
or revoke process-owned handles that do not exist in this implementation.
