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

#ifndef _DARLINGSERVER_SANDBOX_HPP_
#define _DARLINGSERVER_SANDBOX_HPP_

#include <darlingserver/sandbox-policy.hpp>
#include <darlingserver/utility.hpp>

#include <memory>
#include <sys/types.h>

namespace DarlingServer {
	class Monitor;

	/**
	 * A sandbox: the policy that a process applied to itself and everything it starts, and the
	 * broker that carries out the system calls its members may not make themselves.
	 *
	 * Who is a member is up to the kernel: seccomp filters are inherited by every child and cannot
	 * be dropped, and only members can reach the broker. What a process says about itself or its
	 * parent does not count.
	 */
	class Sandbox: public std::enable_shared_from_this<Sandbox> {
	public:
		/** Starts the broker for the filter behind `listener`, which `pid` has just installed. */
		static std::shared_ptr<Sandbox> start(std::shared_ptr<const SandboxPolicy> policy, FD listener, pid_t pid);

		/**
		 * The sandbox that a process is in, if any. Throws std::system_error for a process that has
		 * a seccomp filter darlingserver does not have and that no broker has spoken for.
		 */
		static std::shared_ptr<Sandbox> ofProcess(pid_t pid);

		/** The process is gone; its number can be used again. */
		static void forget(pid_t pid);

		const SandboxPolicy& policy() const { return *_policy; }

	private:
		std::shared_ptr<const SandboxPolicy> _policy;
		std::shared_ptr<FD> _channel;

		void _receive(const std::shared_ptr<Monitor>& monitor);
	};
};

#endif // _DARLINGSERVER_SANDBOX_HPP_
