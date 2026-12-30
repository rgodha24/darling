/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef DARLING_TOOLS_CODESIGN_CERTIFICATE_H
#define DARLING_TOOLS_CODESIGN_CERTIFICATE_H

#include <Security/SecIdentity.h>
#include <Security/SecRequirement.h>
#include <limits.h>
#include <stdbool.h>
#include <sys/types.h>

/*
 * The identity that @p selector names, in the keychain file @p keychain or in the search list if that is NULL: the SHA-1 of its certificate in
 * hexadecimal, or its common name or a part of that. NULL after a message, also if more than one certificate matches.
 */
SecIdentityRef certificate_copy_identity(const char* selector, const char* keychain);

/* @p value is the text of a code requirement after a '=', or the path of a file with one as text or compiled; NULL after a message */
SecRequirementRef certificate_create_requirement(const char* value);

/*
 * Checks the code that process @p pid runs, called @p name in the messages: that the file it runs is valid code and is the code the kernel layer
 * recorded when the process started it. @p full checks the resources of a bundle and the designated requirement too, and reports each step.
 * 1, 0 if only a requirement is not satisfied, or -1; the last two after a message.
 */
int certificate_verify_process(const char* name, pid_t pid, bool full, SecRequirementRef requirement);
/* the file or bundle that process @p pid runs: 0, or -1 after a message */
int certificate_process_path(const char* name, pid_t pid, char path[PATH_MAX]);

#endif
