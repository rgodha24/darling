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

#include <darlingserver/sandbox-policy.hpp>
#include <darlingserver/sandbox-regex.h>

#include <algorithm>
#include <cstring>
#include <strings.h>
#include <stdexcept>

using DarlingServer::SandboxPolicy;

namespace {
	struct Operation {
		std::string_view name;
		int flags;
	};

	const Operation operations[] = {
#define OPERATION(name, flags) { name, flags },
		DSERVER_SANDBOX_OPERATIONS(OPERATION)
#undef OPERATION
	};

	int operationFlags(std::string_view name) {
		for (const auto& operation: operations) {
			if (operation.name == name) {
				return operation.flags;
			}
		}
		return 0;
	}
}

bool SandboxPolicy::allowsEverything() const {
	static const char* const names[] = {
#define NAME(name, flags) name,
		DSERVER_SANDBOX_OPERATIONS(NAME)
#undef NAME
	};
	for (const char* name: names) {
		if (!always(name)) {
			return false;
		}
	}
	return true;
}

bool SandboxPolicy::usesExtension(const std::string& name) const {
	Subject subject;
	subject.set(dserver_sandbox_key_extension, name);
	for (const auto& node: _nodes) {
		if (node.raw.type == dserver_sandbox_node_string && node.raw.key == dserver_sandbox_key_extension && _matchesString(node, subject, true)) {
			return true;
		}
	}
	return false;
}

bool SandboxPolicy::isOperation(std::string_view name) {
	for (const auto& operation: operations) {
		if (operation.name == name) {
			return true;
		}
	}
	return false;
}

SandboxPolicy::Subject& SandboxPolicy::Subject::set(int key, std::string value) {
	strings[key] = std::move(value);
	return *this;
}

SandboxPolicy::Subject& SandboxPolicy::Subject::setNumber(int key, uint64_t value) {
	numbers[key - dserver_sandbox_key_vnode_type] = value;
	return *this;
}

SandboxPolicy::SandboxPolicy(const std::vector<char>& data): _data(data) {
	dserver_sandbox_header_t header;
	if (data.size() < sizeof(header) || data.size() > DSERVER_SANDBOX_MAX_SIZE) {
		throw std::invalid_argument("bad size");
	}
	memcpy(&header, data.data(), sizeof(header));
	const uint64_t rulesSize = uint64_t(header.rule_count) * sizeof(dserver_sandbox_rule_t);
	const uint64_t nodesSize = uint64_t(header.node_count) * sizeof(dserver_sandbox_node_t);
	if (header.magic != DSERVER_SANDBOX_MAGIC ||
		sizeof(header) + rulesSize + nodesSize + header.string_size != data.size()) {
		throw std::invalid_argument("bad header");
	}
	const char* rules = data.data() + sizeof(header);
	const char* nodes = rules + rulesSize;
	const char* strings = nodes + nodesSize;
	if (header.string_size > 0 && strings[header.string_size - 1] != '\0') {
		throw std::invalid_argument("bad strings");
	}
	auto string = [&](uint32_t offset) {
		if (offset >= header.string_size) {
			throw std::invalid_argument("bad string");
		}
		return std::string(strings + offset);
	};

	try {
		_nodes.resize(header.node_count);
		for (uint32_t i = 0; i < header.node_count; ++i) {
			auto& node = _nodes[i];
			memcpy(&node.raw, nodes + i * sizeof(node.raw), sizeof(node.raw));
			switch (node.raw.type) {
				case dserver_sandbox_node_all:
				case dserver_sandbox_node_any:
				case dserver_sandbox_node_not:
					// children come later, so there is no cycle
					if (node.raw.b == 0 || node.raw.a <= i || node.raw.a > header.node_count || node.raw.b > header.node_count - node.raw.a) {
						throw std::invalid_argument("bad children");
					}
					break;
				case dserver_sandbox_node_string:
					if (node.raw.key >= dserver_sandbox_string_key_count || node.raw.match > dserver_sandbox_match_regex) {
						throw std::invalid_argument("bad string filter");
					}
					node.text = string(node.raw.a);
					if (node.raw.match == dserver_sandbox_match_regex) {
						const char* error = nullptr;
						node.regex = sandbox_regex_compile(node.text.c_str(), false, &error);
						if (node.regex && node.raw.key == dserver_sandbox_key_path) {
							node.regexIgnoreCase = sandbox_regex_compile(node.text.c_str(), true, &error);
						}
						if (!node.regex || (node.raw.key == dserver_sandbox_key_path && !node.regexIgnoreCase)) {
							throw std::invalid_argument(error);
						}
					}
					break;
				case dserver_sandbox_node_number:
					if (node.raw.key < dserver_sandbox_key_vnode_type || node.raw.key >= dserver_sandbox_number_key_end) {
						throw std::invalid_argument("bad number filter");
					}
					break;
				case dserver_sandbox_node_address:
					if (node.raw.key > dserver_sandbox_local) {
						throw std::invalid_argument("bad address filter");
					}
					break;
				default:
					throw std::invalid_argument("bad filter");
			}
		}

		for (uint32_t i = 0; i < header.rule_count; ++i) {
			dserver_sandbox_rule_t raw;
			memcpy(&raw, rules + i * sizeof(raw), sizeof(raw));
			Rule rule { string(raw.operation), raw.action == dserver_sandbox_allow, raw.signal, raw.node, false };
			if (rule.operation.empty() || raw.action > dserver_sandbox_deny || raw.signal > 31) {
				throw std::invalid_argument("bad rule");
			}
			if (rule.node != DSERVER_SANDBOX_NO_NODE) {
				_validate(rule.node, 1, rule.hasPath);
			}
			_rules.push_back(std::move(rule));
		}
	} catch (...) {
		_free();
		throw;
	}
}

SandboxPolicy::~SandboxPolicy() {
	_free();
}

void SandboxPolicy::_free() {
	for (auto& node: _nodes) {
		sandbox_regex_free(node.regex);
		sandbox_regex_free(node.regexIgnoreCase);
		node.regex = nullptr;
	}
}

void SandboxPolicy::_validate(uint32_t index, int depth, bool& hasPath) const {
	if (index >= _nodes.size() || depth > DSERVER_SANDBOX_MAX_DEPTH) {
		throw std::invalid_argument("bad filter tree");
	}
	const auto& raw = _nodes[index].raw;
	if (raw.type <= dserver_sandbox_node_not) {
		for (uint32_t i = 0; i < raw.b; ++i) {
			_validate(raw.a + i, depth + 1, hasPath);
		}
	} else if (raw.type == dserver_sandbox_node_string && raw.key == dserver_sandbox_key_path) {
		hasPath = true;
	}
}

bool SandboxPolicy::_names(const std::string& pattern, std::string_view operation) {
	if (pattern == "default") {
		return !(operationFlags(operation) & DSERVER_SANDBOX_OP_EXPLICIT);
	}
	if (pattern.back() == '*') {
		return operation.substr(0, pattern.size() - 1) == std::string_view(pattern).substr(0, pattern.size() - 1);
	}
	return operation == pattern;
}

static const std::string HOST_VOLUME = "/Volumes/SystemRoot/";

bool SandboxPolicy::_matchesString(const Node& node, const Subject& subject, bool denies) const {
	if (node.raw.key == dserver_sandbox_key_extension && subject.hasExtension) {
		return subject.hasExtension(node.text);
	}
	const auto& maybeValue = subject.strings[node.raw.key];
	if (!maybeValue) {
		return false;
	}
	const std::string& value = *maybeValue;
	const std::string& text = node.text;

	// The volume of the prefix ignores the case of names, as macOS' own does, and macOS then matches paths the same
	// way, regular expressions included: OpenAI Codex tests a profile for ".../WORKSPACE" and "/\.git" on the folder
	// "workspace" and the name ".GIT" (seatbelt_protects_case_variants_of_metadata in its seatbelt_tests.rs).
	// On the host's file system, names that differ in case can be two files. Darling finds either, so a rule that
	// denies one denies both, and one that allows one allows only that one.
	const bool ignoreCase = node.raw.key == dserver_sandbox_key_path && (denies || value.compare(0, HOST_VOLUME.size(), HOST_VOLUME) != 0);
	// whether the first characters are the same
	auto same = [&](size_t length) {
		return ignoreCase ? strncasecmp(value.data(), text.data(), length) == 0 : memcmp(value.data(), text.data(), length) == 0;
	};

	switch (node.raw.match) {
		case dserver_sandbox_match_literal:
			return value.size() == text.size() && same(text.size());
		case dserver_sandbox_match_prefix:
			return value.size() >= text.size() && same(text.size());
		case dserver_sandbox_match_subpath:
			return text == "/" || (value.size() >= text.size() && same(text.size()) && (value.size() == text.size() || value[text.size()] == '/'));
		case dserver_sandbox_match_ancestor:
			// "/a/b" has the ancestors "/" and "/a"
			return value == "/" ? text != "/" : (value.size() < text.size() && same(value.size()) && text[value.size()] == '/');
		case dserver_sandbox_match_regex:
			return sandbox_regex_match(ignoreCase ? node.regexIgnoreCase : node.regex, value.data(), value.size());
	}
	return false;
}

bool SandboxPolicy::_matches(uint32_t index, const Subject& subject, bool denies) const {
	const auto& node = _nodes[index];
	const auto& raw = node.raw;

	switch (raw.type) {
		case dserver_sandbox_node_all:
			for (uint32_t i = 0; i < raw.b; ++i) {
				if (!_matches(raw.a + i, subject, denies)) {
					return false;
				}
			}
			return true;
		case dserver_sandbox_node_any:
			for (uint32_t i = 0; i < raw.b; ++i) {
				if (_matches(raw.a + i, subject, denies)) {
					return true;
				}
			}
			return false;
		case dserver_sandbox_node_not:
			return !_matches(raw.a, subject, !denies);
		case dserver_sandbox_node_string:
			return _matchesString(node, subject, denies);
		case dserver_sandbox_node_number: {
			const uint64_t value = uint64_t(raw.b) << 32 | raw.a;
			if (raw.key == dserver_sandbox_key_target) {
				return value < 32 && (subject.targets >> value) & 1;
			}
			if (raw.key == dserver_sandbox_key_vnode_type) {
				return value < 32 && (subject.vnodeTypes >> value) & 1;
			}
			const auto& number = subject.numbers[raw.key - dserver_sandbox_key_vnode_type];
			if (!number) {
				return false;
			}
			return raw.key == dserver_sandbox_key_file_mode ? (*number & value) == value : *number == value;
		}
		case dserver_sandbox_node_address: {
			const auto& address = raw.key == dserver_sandbox_remote ? subject.remote : subject.local;
			if (!address) {
				return false;
			}
			const uint8_t protocol = raw.match & 0xf, family = raw.match & 0xf0;
			if ((protocol == dserver_sandbox_unix) != (address->protocol == dserver_sandbox_unix)) {
				return false;
			}
			if (protocol == dserver_sandbox_unix) {
				return true;
			}
			return (protocol == dserver_sandbox_ip || protocol == address->protocol) &&
				(family == 0 || family == address->family) &&
				(raw.a == dserver_sandbox_any_host || address->localhost) &&
				(raw.b == DSERVER_SANDBOX_ANY_PORT || raw.b == address->port);
		}
	}
	return false;
}

// The rules that can decide about an operation, the first one that applies first. Among those with a filter the last one
// of the profile wins. Those without only say what happens to everything else, so it does not matter where they are, and
// "default" comes after the ones that name the operation. Homebrew's profile (extend/os/mac/sandbox.rb) shows it: it
// allows file-write* for some folders, then has (deny file-write*) and (deny file-write-mode), and ends with
// (allow default); what it builds can use chmod in those folders.
//
// Set-user-ID bits are the exception: Nix's profile (sandbox-defaults.sb) has (deny file-write-setugid) to have no such
// file made, and then allows file* in the folders of the build. Only a rule that names the operation undoes that.
template<typename Visit>
void SandboxPolicy::_inOrder(std::string_view operation, Visit visit) const {
	const bool byName = operation == "file-write-setugid" && std::any_of(_rules.begin(), _rules.end(), [&](const Rule& rule) {
		return rule.operation == operation && !rule.allow && rule.node == DSERVER_SANDBOX_NO_NODE;
	});
	for (int rank = 0; rank < 4; ++rank) {
		for (auto rule = _rules.rbegin(); rule != _rules.rend(); ++rule) {
			const int own = rule->operation == "default" ? 3 : byName && rule->operation != operation ? 2 : rule->node == DSERVER_SANDBOX_NO_NODE ? 1 : 0;
			if (own == rank && _names(rule->operation, operation) && !visit(*rule)) {
				return;
			}
		}
	}
}

SandboxPolicy::Verdict SandboxPolicy::check(std::string_view operation, const Subject& subject) const {
	// what no rule mentions is denied, except the operations only a rule by name can deny
	Verdict verdict { (operationFlags(operation) & DSERVER_SANDBOX_OP_EXPLICIT) != 0, 0, false, true };
	_inOrder(operation, [&](const Rule& rule) {
		if (rule.node != DSERVER_SANDBOX_NO_NODE && !_matches(rule.node, subject, !rule.allow)) {
			return true;
		}
		verdict = { rule.allow, rule.signal, rule.hasPath, rule.operation == "default" };
		return false;
	});
	return verdict;
}

SandboxPolicy::Constant SandboxPolicy::constant(std::string_view operation) const {
	bool someAllow = false, someDeny = false, sends = false, decided = false;
	auto add = [&](bool allow) {
		(allow ? someAllow : someDeny) = true;
	};
	_inOrder(operation, [&](const Rule& rule) {
		sends = sends || rule.signal != 0;
		decided = rule.node == DSERVER_SANDBOX_NO_NODE;
		add(rule.allow);
		return !decided;
	});
	if (!decided) {
		add((operationFlags(operation) & DSERVER_SANDBOX_OP_EXPLICIT) != 0);
	}
	return sends || (someAllow && someDeny) ? Constant::Depends : someAllow ? Constant::Allowed : Constant::Denied;
}
