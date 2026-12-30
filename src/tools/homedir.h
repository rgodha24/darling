#ifndef HOMEDIR_H
#define HOMEDIR_H

#include <pwd.h>

/* Makes the account's home directory from the user template, owned by the account.
 * Returns 0, or -1 with errno; EEXIST means that the directory was there already and was left alone. */
int make_home_directory(const struct passwd* account);

#endif
