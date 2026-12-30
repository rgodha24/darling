/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 Lubos Dolezel */
#pragma once

#include <stdint.h>

// Answers the ioctls that read or change the addresses, flags and MTU of an interface (netintro(4), and bsd/netinet/in.c,
// bsd/netinet6/in6.c and bsd/net/if.c of xnu). Returns 0 if `cmd` is not one of them, else 1 with the BSD result.
int interface_config_ioctl(int fd, unsigned int cmd, void* argument, int* result);

// Says in the log of darlingserver what the host needs for `what`, which the host has refused with EPERM.
void host_network_refused(const char* what);

// The addresses of the host's interfaces, as rtnetlink(7) lists them. `family` is AF_INET or AF_INET6.
struct host_address
{
	uint32_t index;
	unsigned int prefix;
	unsigned char local[16];
	unsigned char other[16]; // the other end of a point-to-point interface, else the same as `local`
	unsigned char broadcast[16]; // zeroes if there is none
	uint32_t valid, preferred; // seconds, 0xffffffff for ever
};
#define HOST_ADDRESSES_MAX (1024 * 1024)

// Fills `buffer` for host_next_address() and returns the bytes used, or a negative BSD errno.
long host_addresses(int family, char* buffer, unsigned long capacity);
// Takes the next address from it; `*at` starts at 0. Returns 0 at the end.
int host_next_address(const char* buffer, long size, long* at, struct host_address* address);
