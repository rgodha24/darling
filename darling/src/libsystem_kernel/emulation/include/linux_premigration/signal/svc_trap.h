/*
This file is part of Darling.

Copyright (C) 2026 Lubos Dolezel

Darling is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Darling is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Darling.  If not, see <http://www.gnu.org/licenses/>.
*/

#ifndef _DARLING_SVC_TRAP_H_
#define _DARLING_SVC_TRAP_H_

#include <stdbool.h>
#include <stdint.h>

// Darwin's ARM64 system call instruction is `svc #0x80`. Linux ignores the immediate and takes the instruction for one
// of its own calls, whose number would be whatever x8 holds. So mldr (the main executable) and dyld (every other image)
// replace the instruction by this UDF, and the SIGILL handler makes the call. UDF is permanently undefined (Arm
// Architecture Reference Manual, DDI 0487); see tsd_trap.h for the other words Darling uses.
#define DARLING_SVC_TRAP 0x0000DA80u

#if !defined(__ASSEMBLER__) && (defined(__aarch64__) || defined(__arm64__))
struct linux_ucontext;

// Makes the Darwin system call for which the thread trapped at DARLING_SVC_TRAP and stores its results in `ctxt`.
void darling_svc_trap(struct linux_ucontext* ctxt);
#endif

#endif // _DARLING_SVC_TRAP_H_
