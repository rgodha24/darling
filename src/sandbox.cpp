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

#include <darlingserver/config.hpp>
#include <darlingserver/logging.hpp>
#include <darlingserver/message.hpp>
#include <darlingserver/monitor.hpp>
#include <darlingserver/sandbox-channel.h>
#include <darlingserver/sandbox.hpp>
#include <darlingserver/server.hpp>

#include <cerrno>
#include <csignal>
#include <climits>
#include <fcntl.h>
#include <fstream>
#include <mutex>
#include <spawn.h>
#include <string>
#include <sys/mman.h>
#include <sys/socket.h>
#include <system_error>
#include <unistd.h>
#include <unordered_map>

static DarlingServer::Log sandboxLog("sandbox");

extern char** environ;

namespace {
	std::mutex membersLock;
	std::unordered_map<pid_t, std::shared_ptr<DarlingServer::Sandbox>> members;

	// how many seccomp filters hold a process (/proc/pid/status, Linux 5.9)
	int filterCount(const std::string& process) {
		static const std::string key = "Seccomp_filters:";
		std::ifstream status("/proc/" + process + "/status");
		std::string line;
		while (std::getline(status, line)) {
			if (line.compare(0, key.size(), key) == 0) {
				return std::stoi(line.substr(key.size()));
			}
		}
		return 0;
	}

	bool isFiltered(pid_t pid) {
		// darlingserver itself can be in a container that has a filter
		static const int own = filterCount("self");
		return filterCount(std::to_string(pid)) > own;
	}
}

std::shared_ptr<DarlingServer::Sandbox> DarlingServer::Sandbox::start(std::shared_ptr<const SandboxPolicy> policy, FD listener, pid_t pid) {
	auto check = [](long result) {
		if (result < 0) {
			throw std::system_error(errno, std::generic_category());
		}
		return int(result);
	};

	int pair[2];
	check(socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, pair));
	FD own(pair[0]), other(pair[1]);

	FD profile(check(memfd_create("sandbox-policy", MFD_CLOEXEC)));
	const auto& data = policy->data();
	if (write(profile.fd(), data.data(), data.size()) != ssize_t(data.size())) {
		throw std::system_error(ENOSPC, std::generic_category());
	}

	char self[PATH_MAX];
	const ssize_t length = check(readlink("/proc/self/exe", self, sizeof(self) - 1));
	std::string path(self, length);
	path = path.substr(0, path.rfind('/') + 1) + "darling-sandbox-broker";

	// posix_spawn() clears close-on-exec of a descriptor that is moved to its own number
	const std::string arguments[] = { path, std::to_string(listener.fd()), std::to_string(profile.fd()), std::to_string(other.fd()), Server::sharedInstance().prefix(),
		Config::defaultMldrPath() };
	char* argv[std::size(arguments) + 1] = {};
	for (size_t i = 0; i < std::size(arguments); ++i) {
		argv[i] = const_cast<char*>(arguments[i].c_str());
	}
	posix_spawn_file_actions_t actions;
	posix_spawn_file_actions_init(&actions);
	for (int fd: { listener.fd(), profile.fd(), other.fd() }) {
		posix_spawn_file_actions_adddup2(&actions, fd, fd);
	}
	posix_spawnattr_t attributes;
	posix_spawnattr_init(&attributes);
	sigset_t none, all;
	sigemptyset(&none);
	sigfillset(&all);
	posix_spawnattr_setsigmask(&attributes, &none);
	posix_spawnattr_setsigdefault(&attributes, &all);
	posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
	pid_t broker;
	const int error = posix_spawn(&broker, path.c_str(), &actions, &attributes, argv, environ);
	posix_spawnattr_destroy(&attributes);
	posix_spawn_file_actions_destroy(&actions);
	if (error != 0) {
		throw std::system_error(error, std::generic_category(), path);
	}

	auto sandbox = std::make_shared<Sandbox>();
	sandbox->_policy = std::move(policy);
	sandbox->_channel = std::make_shared<FD>(std::move(own));
	{
		std::lock_guard lock(membersLock);
		members[pid] = sandbox;
	}
	// the monitor keeps the sandbox for as long as the broker is there
	Server::sharedInstance().addMonitor(std::make_shared<Monitor>(
		sandbox->_channel, Monitor::Event::Readable | Monitor::Event::HangUp, false, false,
		[sandbox](const std::shared_ptr<Monitor>& monitor, Monitor::Event) {
			sandbox->_receive(monitor);
		}));
	sandboxLog.info() << "Process " << pid << " entered a sandbox with broker " << broker << sandboxLog.endLog;
	return sandbox;
}

std::shared_ptr<DarlingServer::Sandbox> DarlingServer::Sandbox::ofProcess(pid_t pid) {
	const bool filtered = isFiltered(pid);
	std::lock_guard lock(membersLock);
	auto member = members.find(pid);
	if (!filtered) {
		if (member != members.end()) {
			members.erase(member); // of an earlier process with this number
		}
		return nullptr;
	}
	if (member == members.end()) {
		throw std::system_error(EPERM, std::generic_category(), "Process " + std::to_string(pid) + " is in an unknown sandbox");
	}
	return member->second;
}

void DarlingServer::Sandbox::forget(pid_t pid) {
	std::lock_guard lock(membersLock);
	members.erase(pid);
}

void DarlingServer::Sandbox::_receive(const std::shared_ptr<Monitor>& monitor) {
	for (;;) {
		dserver_sandbox_request_t request;
		std::vector<uint8_t> data(65536);
		struct iovec parts[2] = { { &request, sizeof(request) }, { data.data(), data.size() } };
		alignas(struct cmsghdr) char control[CMSG_SPACE(sizeof(int) * 64)];
		struct msghdr message {};
		message.msg_iov = parts;
		message.msg_iovlen = 2;
		message.msg_control = control;
		message.msg_controllen = sizeof(control);

		ssize_t count;
		do {
			count = recvmsg(_channel->fd(), &message, MSG_DONTWAIT | MSG_CMSG_CLOEXEC);
		} while (count < 0 && errno == EINTR);
		if (count < 0 && errno == EAGAIN) {
			return;
		}
		if (count < ssize_t(sizeof(request))) {
			// the broker is gone, with the last member or because of an error; then the kernel
			// fails what it would have been asked
			Server::sharedInstance().removeMonitor(monitor);
			return;
		}

		std::vector<int> descriptors;
		for (auto header = CMSG_FIRSTHDR(&message); header; header = CMSG_NXTHDR(&message, header)) {
			if (header->cmsg_level == SOL_SOCKET && header->cmsg_type == SCM_RIGHTS) {
				const int* fds = reinterpret_cast<const int*>(CMSG_DATA(header));
				descriptors.insert(descriptors.end(), fds, fds + (header->cmsg_len - CMSG_LEN(0)) / sizeof(int));
			}
		}

		dserver_sandbox_answer_t answer { 0 };
		switch (request.type) {
			case dserver_sandbox_request_enter: {
				std::lock_guard lock(membersLock);
				members[request.pid] = shared_from_this();
				break;
			}
			case dserver_sandbox_request_member: {
				std::lock_guard lock(membersLock);
				auto member = members.find(request.pid);
				answer.result = member != members.end() && member->second.get() == this && isFiltered(request.pid);
				break;
			}
			case dserver_sandbox_request_forward: {
				Message call(0, 0);
				data.resize(count - sizeof(request));
				call.data() = std::move(data);
				call.replaceDescriptors(descriptors);
				call.setAddress(Address(request.address, request.address_length));
				struct ucred credentials { request.pid, request.uid, request.gid };
				call.copyCredentialsIn(credentials);
				Server::sharedInstance().receiveCall(std::move(call));
				continue;
			}
			default:
				answer.result = -EINVAL;
				break;
		}
		for (int fd: descriptors) {
			close(fd);
		}
		if (send(_channel->fd(), &answer, sizeof(answer), MSG_NOSIGNAL | MSG_DONTWAIT) != sizeof(answer)) {
			sandboxLog.error() << "Failed to answer a broker: " << errno << sandboxLog.endLog;
		}
	}
}
