/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef DARLING_TOOLS_CODESIGN_CODE_H
#define DARLING_TOOLS_CODESIGN_CODE_H

#include <CoreFoundation/CoreFoundation.h>
#include <Security/SecCode.h>
#include <stdbool.h>
#include <stdint.h>

/* prints what @p status means for @p subject, and the details in @p error (or NULL): the files and components it is about */
void report_status(const char* subject, OSStatus status, CFErrorRef error);

/* the contents of the file at @p path, or NULL after a message */
CFDataRef read_file(const char* path);

/* the version of a versioned bundle that open_code opens, instead of the current one */
void set_bundle_version(const char* version);
/* opens the code at @p path; @p architecture (a name as arch(3) has it, or a CPU type number) chooses a slice of a universal file, or is NULL */
OSStatus open_code(const char* path, const char* architecture, SecStaticCodeRef* code);

/* whether @p code has a signature, whose flags are then in @p flags */
bool code_is_signed(SecStaticCodeRef code, uint32_t* flags);
/* whether the main executable of @p code is at or below the resolved path @p root, or @p root is a file: then a bundle that it is the executable of is meant */
bool code_is_within(SecStaticCodeRef code, const char* root);
/* whether the signature of @p code has launch or library constraints */
bool code_has_constraints(SecStaticCodeRef code);

#endif
