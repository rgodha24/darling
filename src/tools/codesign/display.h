/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef DARLING_TOOLS_CODESIGN_DISPLAY_H
#define DARLING_TOOLS_CODESIGN_DISPLAY_H

#include <limits.h>
#include <sys/types.h>

enum entitlements_format {
	ENTITLEMENTS_TEXT,
	ENTITLEMENTS_XML,
	ENTITLEMENTS_DER,
};

/* the files are written to standard output for "-"; an option that was not given is NULL */
struct display_options {
	int verbosity;
	const char* architecture;
	const char* requirements;         /* where to write the internal requirements */
	const char* entitlements;         /* where to write the entitlements */
	enum entitlements_format entitlements_format;
	const char* certificate_prefix;   /* the certificates of the signer go to the files <prefix>0 (the signer), <prefix>1, ... */
	const char* file_list;            /* where to append the paths of the files that signing writes */
};

/* the process that @p argument stands for, or 0 if it is a path */
pid_t process_argument(const char* argument);

/* displays the signature of the code at @p path, or of the process it stands for: 0, or -1 after a message */
int display_path(const char* path, const struct display_options* options);
/* appends to options->file_list the files that signing the code at @p path has written: 0, or -1 after a message */
int display_file_list(const char* path, const struct display_options* options);
/* reports that the code at @p path, which is called @p name, has been signed */
void display_signed(const char* name, const char* path, const char* architecture);

#endif
