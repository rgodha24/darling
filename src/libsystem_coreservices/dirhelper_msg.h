#ifndef _DIRHELPER_MSG_H
#define _DIRHELPER_MSG_H

#include <mach/mach.h>
#include <mach/mig_errors.h>
#include <bootstrap.h>
#include <bootstrap_priv.h>

// The user is the sender of the message, from its audit trailer.
#define DIRHELPER_CREATE 7780

struct dirhelper_request {
	mach_msg_header_t header;
};

struct dirhelper_reply {
	mach_msg_header_t header;
	int error;
};

#endif
