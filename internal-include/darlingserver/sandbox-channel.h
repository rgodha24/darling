/**
 * This file is part of Darling.
 *
 * Copyright (C) 2026 Darling Developers
 *
 * Darling is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Darling is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Darling.  If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef _DARLINGSERVER_SANDBOX_CHANNEL_H_
#define _DARLINGSERVER_SANDBOX_CHANNEL_H_

#include <stdint.h>
#include <sys/types.h>
#include <sys/un.h>

/*
 * What the broker of a sandbox and darlingserver say to each other over a socket that only the
 * two have. Every request but `forward` is answered with a dserver_sandbox_answer_t.
 */

enum {
	/* The process is in this sandbox (only the kernel could tell the broker) */
	dserver_sandbox_request_enter = 1,
	/* Is the process in this sandbox? 1 or 0 */
	dserver_sandbox_request_member,
	/* A call to darlingserver that carries descriptors, from a process whose sendmsg()
	 * the broker carries out; the message and its descriptors follow in the same packet */
	dserver_sandbox_request_forward,
};

typedef struct dserver_sandbox_request {
	uint32_t type;
	int32_t pid;
	uint32_t uid;
	uint32_t gid;
	uint32_t address_length;
	struct sockaddr_un address; /* where the reply goes */
} dserver_sandbox_request_t;

typedef struct dserver_sandbox_answer {
	int32_t result;
} dserver_sandbox_answer_t;

#endif /* _DARLINGSERVER_SANDBOX_CHANNEL_H_ */
