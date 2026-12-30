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

#ifndef _DARLINGSERVER_SANDBOX_POLICY_HPP_
#define _DARLINGSERVER_SANDBOX_POLICY_HPP_

#include <darlingserver/sandbox-profile.h>

#include <cstdint>
#include <functional>
#include <linux/filter.h>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct sandbox_regex;

namespace DarlingServer {
	/**
	 * A sandbox profile that a process applied: answers whether an operation is allowed.
	 *
	 * Used by darlingserver, which keeps the policy of each process, and by the broker of a
	 * sandbox (see sandbox-broker.cpp).
	 */
	class SandboxPolicy {
	public:
		struct Address {
			uint8_t protocol = dserver_sandbox_ip; // ip (neither TCP nor UDP), tcp, udp or unix
			uint8_t family = 0;                    // dserver_sandbox_ip4 or dserver_sandbox_ip6
			bool localhost = false;
			uint16_t port = 0;
		};

		/** What an operation is about: the values that filters look at */
		struct Subject {
			std::optional<std::string> strings[dserver_sandbox_string_key_count];
			/** One bit for each value that is true of the other process (dserver_sandbox_target_...) */
			uint32_t targets = 0;
			/** The same for the vnode type: a terminal is a character device as well */
			uint32_t vnodeTypes = 0;
			std::optional<uint64_t> numbers[dserver_sandbox_number_key_end - dserver_sandbox_key_vnode_type];
			std::optional<Address> remote;
			std::optional<Address> local;
			/** Whether the process holds an extension of a class that covers the object */
			std::function<bool(const std::string&)> hasExtension;

			Subject& set(int key, std::string value);
			Subject& setNumber(int key, uint64_t value);
		};

		struct Verdict {
			bool allowed = false;
			int signal = 0; // Darwin signal for a process that is denied
			/** The rule that decided names the object by its path */
			bool byPath = false;
			/** No rule that names the operation matched */
			bool byDefault = false;
		};

		enum class Constant { Depends, Allowed, Denied };

		/** Throws std::invalid_argument when the data is not a profile */
		explicit SandboxPolicy(const std::vector<char>& data);
		~SandboxPolicy();

		SandboxPolicy(const SandboxPolicy&) = delete;
		SandboxPolicy& operator=(const SandboxPolicy&) = delete;

		Verdict check(std::string_view operation, const Subject& subject) const;
		/** The answer that check() gives whatever the subject is, if there is one */
		Constant constant(std::string_view operation) const;
		bool always(std::string_view operation) const { return constant(operation) == Constant::Allowed; }
		bool never(std::string_view operation) const { return constant(operation) == Constant::Denied; }

		/** Whether no operation is ever denied */
		bool allowsEverything() const;

		/** Whether a rule looks for an extension of the class */
		bool usesExtension(const std::string& name) const;

		const std::vector<char>& data() const { return _data; }

		static bool isOperation(std::string_view name);

	private:
		struct Node {
			dserver_sandbox_node_t raw;
			std::string text;
			struct sandbox_regex* regex = nullptr;
			struct sandbox_regex* regexIgnoreCase = nullptr; // for paths
		};
		struct Rule {
			std::string operation;
			bool allow;
			int signal;
			uint32_t node;
			bool hasPath;
		};

		std::vector<char> _data;
		std::vector<Node> _nodes;
		std::vector<Rule> _rules;

		template<typename Visit>
		void _inOrder(std::string_view operation, Visit visit) const;
		bool _matches(uint32_t node, const Subject& subject, bool denies) const;
		bool _matchesString(const Node& node, const Subject& subject, bool denies) const;
		void _validate(uint32_t node, int depth, bool& hasPath) const;
		static bool _names(const std::string& pattern, std::string_view operation);
		void _free();
	};

	/** What a process installs to be held to a policy */
	struct SandboxFilter {
		std::vector<struct sock_filter> program;
		uint64_t landlockScopes = 0;
	};

	/** The seccomp filter for `policy`. The calls it cannot decide by itself go to the broker. */
	SandboxFilter makeSandboxFilter(const SandboxPolicy& policy);
};

#endif // _DARLINGSERVER_SANDBOX_POLICY_HPP_
