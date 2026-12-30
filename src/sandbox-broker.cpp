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

// The broker of a sandbox: a process outside of it that carries out the system calls its members
// may not make themselves (see sandbox-filter.cpp).
//
// For each call it finds the object that is meant, holds on to it with a descriptor, asks the
// policy about the name the kernel gives that object, and then works on the descriptor. Nothing
// is looked up a second time, so nothing a member does meanwhile can lead to another object.
// Where a call has to be made by the member itself, only values that the kernel has copied
// already decide about it.
//
// When the broker is gone, the kernel fails those calls with ENOSYS.

#include <darlingserver/sandbox-channel.h>
#include <darlingserver/sandbox-policy.hpp>

#include <algorithm>
#include <arpa/inet.h>
#include <atomic>
#include <cerrno>
#include <climits>
#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <fcntl.h>
#include <linux/fs.h>
#include <linux/magic.h>
#include <linux/openat2.h>
#include <linux/seccomp.h>
#include <map>
#include <mutex>
#include <netinet/in.h>
#include <poll.h>
#include <set>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <system_error>
#include <sys/sysmacros.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <sys/un.h>
#include <sys/vfs.h>
#include <sys/xattr.h>
#include <asm/termbits.h>
#include <asm/ioctls.h>
#include <thread>
#include <unistd.h>

using DarlingServer::SandboxPolicy;

#ifndef SYS_fchmodat2
	#define SYS_fchmodat2 452
#endif
#ifndef SECCOMP_USER_NOTIF_FD_SYNC_WAKE_UP
	#define SECCOMP_USER_NOTIF_FD_SYNC_WAKE_UP 1
#endif

namespace {

// A fifth argument that fstatat() ignores: a path is being taken apart, and only the kind of the
// file matters (vchroot_userspace.c in libsystem_kernel)
constexpr uint64_t PATH_WALK = DSERVER_SANDBOX_PATH_WALK;

class FD {
	int _fd;
public:
	explicit FD(int fd = -1): _fd(fd) {}
	~FD() {
		if (_fd >= 0) {
			close(_fd);
		}
	}
	FD(FD&& other): _fd(other.release()) {}
	FD& operator=(FD&& other) {
		if (this != &other) {
			if (_fd >= 0) {
				close(_fd);
			}
			_fd = other.release();
		}
		return *this;
	}
	int get() const { return _fd; }
	explicit operator bool() const { return _fd >= 0; }
	int release() {
		int fd = _fd;
		_fd = -1;
		return fd;
	}
	std::string link() const { return "/proc/self/fd/" + std::to_string(_fd); }
};

// how a call ends when it does not succeed
struct Failure {
	int error;
};

[[noreturn]] void fail(int error) {
	throw Failure { error };
}

int checked(long result) {
	if (result < 0) {
		fail(errno);
	}
	return int(result);
}

std::unique_ptr<SandboxPolicy> policy;
int listener = -1;
int channel = -1;
std::string prefix;
std::string image; // the folder of the files Darling installs
std::string loader; // what execve.c in libsystem_kernel has Linux run, for every Mach-O file
std::set<std::string> linkedFolders; // names in the prefix's root that stand for the host's
pid_t self;
bool privileged;
bool verbose;
struct seccomp_notif_sizes sizes;

std::mutex receiveLock;
std::mutex channelLock;
std::atomic<int> idle { 0 };
std::atomic<int> threads { 0 };

std::mutex terminalLock;
std::map<unsigned, FD> terminals; // of the masters opened in the sandbox: index and slave


// Darling's own way in, which starts programs outside of any sandbox (shellspawn). A socket keeps its
// identity whatever name it gets, so every one that had this name is remembered.
std::mutex waysInLock;
std::set<std::pair<dev_t, ino_t>> waysIn;

bool isWayIn(const struct stat& object) {
	std::lock_guard lock(waysInLock);
	struct stat st;
	if (lstat((prefix + "/private/var/run/shellspawn.sock").c_str(), &st) == 0) {
		waysIn.insert({ st.st_dev, st.st_ino });
	}
	return waysIn.count({ object.st_dev, object.st_ino }) != 0;
}

SandboxPolicy::Address unixAddress() {
	SandboxPolicy::Address address;
	address.protocol = dserver_sandbox_unix;
	return address;
}

void log(const char* format, ...) {
	if (!verbose) {
		return;
	}
	char text[8192];
	va_list list;
	va_start(list, format);
	vsnprintf(text, sizeof(text), format, list);
	va_end(list);
	dprintf(2, "sandbox: %s\n", text);
}

int32_t ask(uint32_t type, pid_t pid) {
	std::lock_guard lock(channelLock);
	dserver_sandbox_request_t request {};
	request.type = type;
	request.pid = pid;
	dserver_sandbox_answer_t answer;
	ssize_t count;
	do {
		count = send(channel, &request, sizeof(request), MSG_NOSIGNAL);
	} while (count < 0 && errno == EINTR);
	if (count != sizeof(request)) {
		return -EPIPE;
	}
	do {
		count = recv(channel, &answer, sizeof(answer), 0);
	} while (count < 0 && errno == EINTR);
	return count == sizeof(answer) ? answer.result : -EPIPE;
}

// The members' process IDs are those of launchd's PID namespace, and so are the ones in the procfs of the
// prefix. The broker is outside of it, as darlingserver is; so are the IDs of the notifications and of /proc.
FD members; // the namespace, or none if it is the broker's own
bool membersProc = false; // whether the prefix' procfs shows it

std::string readFile(const std::string& path) {
	FD fd(open(path.c_str(), O_RDONLY | O_CLOEXEC));
	char buffer[8192];
	const ssize_t count = fd ? read(fd.get(), buffer, sizeof(buffer)) : -1;
	return std::string(buffer, std::max<ssize_t>(count, 0));
}

// The IDs of a process or a thread, from the broker's namespace inwards
pid_t innermost(const std::string& status, const char* name) {
	const auto at = status.find(std::string("\n") + name + ":");
	if (at == std::string::npos) {
		return 0;
	}
	const auto line = status.substr(at + 1, status.find('\n', at + 1) - at - 1);
	return pid_t(strtol(line.c_str() + line.find_last_of("\t "), nullptr, 10));
}

void findMembers(pid_t first) {
	struct stat own, theirs;
	const std::string path = "/proc/" + std::to_string(first) + "/ns/pid";
	if (stat("/proc/self/ns/pid", &own) == 0 && stat(path.c_str(), &theirs) == 0 && own.st_ino != theirs.st_ino) {
		members = FD(open(path.c_str(), O_RDONLY | O_CLOEXEC));
		char target[32];
		membersProc = readlink((prefix + "/proc/self").c_str(), target, sizeof(target)) < 0;
	}
}

// The broker's ID of a process (or a thread) that a member calls `pid`, or -1
pid_t outsidePid(pid_t pid) {
	if (!members || pid <= 0) {
		return pid;
	}
	const int found = ioctl(members.get(), _IOR(0xb7, 0x6, int) /* NS_GET_PID_FROM_PIDNS, Linux 6.11 */, pid);
	if (found > 0 || errno == ESRCH) {
		return found > 0 ? found : -1;
	}

	struct stat ours, theirs;
	fstat(members.get(), &ours);
	pid_t result = -1;
	DIR* folder = opendir("/proc");
	while (struct dirent* entry = folder ? readdir(folder) : nullptr) {
		const std::string process = std::string("/proc/") + entry->d_name;
		if (atoi(entry->d_name) > 0 && innermost(readFile(process + "/status"), "NSpid") == pid &&
			stat((process + "/ns/pid").c_str(), &theirs) == 0 && theirs.st_ino == ours.st_ino) {
			result = atoi(entry->d_name);
			break;
		}
	}
	if (folder) {
		closedir(folder);
	}
	return result;
}

bool isBelow(const std::string& path, const std::string& folder) {
	return path.compare(0, folder.size(), folder) == 0 && (path.size() == folder.size() || path[folder.size()] == '/');
}

// The name of a host path inside Darling, as vchroot_fdpath() gives it. Terminals have the name
// macOS gives them, which is what profiles are written for.
std::string guestPath(const std::string& host) {
	// (the files Darling installs are below the prefix' own, and can be reached without it: "/bin/ls" is that in both)
	for (const std::string& root: { prefix, image }) {
		if (!root.empty() && isBelow(host, root)) {
			return host.size() == root.size() ? "/" : host.substr(root.size());
		}
	}
	unsigned index;
	int length = 0;
	if (sscanf(host.c_str(), "/dev/pts/%u%n", &index, &length) == 1 && size_t(length) == host.size()) {
		char name[32];
		snprintf(name, sizeof(name), "/dev/ttys%03u", index);
		return name;
	}
	if (host == "/dev/pts/ptmx") {
		return "/dev/ptmx";
	}
	const auto end = host.find('/', 1);
	if (linkedFolders.count(host.substr(1, end == host.npos ? end : end - 1))) {
		return host;
	}
	return "/Volumes/SystemRoot" + (host == "/" ? std::string() : host);
}

uint32_t vnodeTypes(mode_t mode, dev_t device = 0) {
	switch (mode & S_IFMT) {
		case S_IFREG: return 1u << dserver_sandbox_vnode_regular;
		case S_IFDIR: return 1u << dserver_sandbox_vnode_directory;
		case S_IFBLK: return 1u << dserver_sandbox_vnode_block_device;
		case S_IFLNK: return 1u << dserver_sandbox_vnode_symlink;
		case S_IFSOCK: return 1u << dserver_sandbox_vnode_socket;
		case S_IFIFO: return 1u << dserver_sandbox_vnode_fifo;
		case S_IFCHR: {
			const unsigned number = major(device);
			const bool terminal = number == 4 || number == 5 || (number >= 136 && number <= 143);
			return 1u << dserver_sandbox_vnode_character_device | (terminal ? 1u << dserver_sandbox_vnode_tty : 0);
		}
	}
	return 0;
}

struct Object {
	FD fd;            // O_PATH; none if there is no such file
	FD parent;        // only when it was asked for
	std::string name; // in the parent
	std::string host;
	std::string guest;
	struct stat st {};

	bool exists() const { return bool(fd); }
};

// A file of procfs: the process it belongs to (0 for the system's) and the rest of the path
struct ProcFile {
	pid_t pid = 0;
	std::string rest;
	bool inner = false; // the numbers in it are the members'
};

class Request {
public:
	struct seccomp_notif* call;
	const __u64* args;
	pid_t tid;
	long number;

	// the answer
	int64_t value = 0;
	bool answered = false;

	explicit Request(struct seccomp_notif* notification):
		call(notification), args(notification->data.args), tid(notification->pid), number(notification->data.nr) {}

	void run();

private:
	pid_t _tgid = 0;
	std::string _status;

	const std::string& status() {
		if (_status.empty()) {
			FD fd(open(("/proc/" + std::to_string(tid) + "/status").c_str(), O_RDONLY | O_CLOEXEC));
			char buffer[8192];
			ssize_t count = fd ? read(fd.get(), buffer, sizeof(buffer)) : -1;
			if (count <= 0) {
				fail(ESRCH);
			}
			_status.assign(buffer, count);
		}
		return _status;
	}

	std::string statusField(const char* name) {
		const auto key = std::string("\n") + name + ":";
		const auto at = status().find(key);
		if (at == std::string::npos) {
			fail(EPERM);
		}
		return status().substr(at + key.size(), status().find('\n', at + 1) - at - key.size());
	}

	pid_t tgid() {
		if (_tgid == 0) {
			_tgid = pid_t(strtol(statusField("Tgid").c_str(), nullptr, 10));
		}
		return _tgid;
	}

	// What /proc/self and /proc/thread-self lead to
	std::string ownName(const ProcFile& link) {
		const pid_t process = link.inner ? innermost(status(), "NStgid") : tgid();
		const pid_t thread = link.inner ? innermost(status(), "NSpid") : tid;
		return std::to_string(process) + (link.rest == "self" ? "" : "/task/" + std::to_string(thread));
	}

	bool isOwnThread(pid_t thread) {
		struct stat st;
		return thread > 0 && stat(proc("task/" + std::to_string(thread)).c_str(), &st) == 0;
	}

	std::string proc(const std::string& rest) {
		return "/proc/" + std::to_string(tid) + "/" + rest;
	}

	// Memory of the caller

	void readMemory(uint64_t address, void* buffer, size_t size) {
		struct iovec local { buffer, size }, remote { reinterpret_cast<void*>(address), size };
		const ssize_t count = process_vm_readv(tid, &local, 1, &remote, 1, 0);
		if (count != ssize_t(size)) {
			fail(count < 0 && errno != EFAULT ? errno : EFAULT);
		}
	}

	void writeMemory(uint64_t address, const void* buffer, size_t size) {
		struct iovec local { const_cast<void*>(buffer), size }, remote { reinterpret_cast<void*>(address), size };
		if (size > 0 && process_vm_writev(tid, &local, 1, &remote, 1, 0) != ssize_t(size)) {
			fail(EFAULT);
		}
	}

	std::string readString(uint64_t address, size_t limit = PATH_MAX) {
		std::string text;
		char buffer[256];
		if (address == 0) {
			fail(EFAULT);
		}
		while (text.size() < limit) {
			// not across a page that may not be there
			const size_t size = std::min<size_t>(sizeof(buffer), 4096 - ((address + text.size()) & 4095));
			readMemory(address + text.size(), buffer, size);
			const size_t length = strnlen(buffer, size);
			text.append(buffer, length);
			if (length < size) {
				return text;
			}
		}
		fail(ENAMETOOLONG);
	}

	FD descriptor(int fd) {
		FD process(int(syscall(SYS_pidfd_open, tgid(), 0)));
		if (!process) {
			fail(ESRCH);
		}
		// (threads that do not share their descriptors are not made by any library here)
		FD copy(int(syscall(SYS_pidfd_getfd, process.get(), fd, 0)));
		if (!copy) {
			fail(errno);
		}
		return copy;
	}

	// Rules

	void enforce(const SandboxPolicy::Verdict& verdict, std::string_view operation, const std::string& what) {
		if (verdict.allowed) {
			return;
		}
		log("%d: deny %.*s %s", tid, int(operation.size()), operation.data(), what.c_str());
		if (verdict.signal != 0) {
			// the numbers of Darwin and Linux differ for the ones above 15
			const int number = verdict.signal == 30 ? SIGUSR1 : verdict.signal == 31 ? SIGUSR2 : verdict.signal <= 15 ? verdict.signal : SIGKILL;
			syscall(SYS_tgkill, tgid(), tid, number);
		}
		fail(EPERM);
	}

	SandboxPolicy::Subject subjectOf(const std::string& guest, uint32_t types, const struct stat* st = nullptr) {
		SandboxPolicy::Subject subject;
		subject.set(dserver_sandbox_key_path, guest);
		subject.vnodeTypes = types;
		if (st) {
			subject.setNumber(dserver_sandbox_key_file_mode, st->st_mode & 07777);
		}
		subject.hasExtension = [guest](const std::string& name) {
			unsigned index;
			// the extension macOS gives out for the slave of a terminal that the process made
			if (name != "com.apple.sandbox.pty" || sscanf(guest.c_str(), "/dev/ttys%u", &index) != 1) {
				return false;
			}
			std::lock_guard lock(terminalLock);
			auto terminal = terminals.find(index);
			struct stat held;
			// once the master is closed the name can be another terminal's
			return terminal != terminals.end() && fstat(terminal->second.get(), &held) == 0 && held.st_nlink > 0;
		};
		return subject;
	}

	SandboxPolicy::Subject subjectOf(const Object& object) {
		return subjectOf(object.guest, vnodeTypes(object.st.st_mode, object.st.st_rdev), object.exists() ? &object.st : nullptr);
	}

	SandboxPolicy::Verdict check(std::string_view operation, const Object& object, SandboxPolicy::Subject subject) {
		auto verdict = policy->check(operation, subject);
		// A folder that may be written to is the one in the prefix, not what other prefixes have there as well
		if (verdict.allowed && !image.empty() && isBelow(object.host, image) && operation.substr(0, 10) == "file-write") {
			subject.set(dserver_sandbox_key_path, "/Volumes/SystemRoot" + object.host);
			verdict = policy->check(operation, subject);
		}
		return verdict;
	}

	bool allows(std::string_view operation, const Object& object) {
		return check(operation, object, subjectOf(object)).allowed;
	}

	void require(std::string_view operation, const Object& object) {
		enforce(check(operation, object, subjectOf(object)), operation, object.guest);
	}

	void requireCreate(const Object& object, mode_t mode, const char* operation = "file-write-create") {
		enforce(check(operation, object, subjectOf(object.guest, vnodeTypes(mode))), operation, object.guest);
	}

	bool isMember(pid_t pid) {
		return pid == tgid() || (pid > 0 && ask(dserver_sandbox_request_member, pid) == 1);
	}

	// Files

	static std::string hostPath(const FD& fd) {
		char buffer[PATH_MAX + 32];
		const ssize_t length = readlink(fd.link().c_str(), buffer, sizeof(buffer));
		if (length < 0) {
			fail(errno);
		}
		if (length == sizeof(buffer)) {
			fail(ENAMETOOLONG);
		}
		return std::string(buffer, length);
	}

	void identify(Object& object) {
		checked(fstat(object.fd.get(), &object.st));
		object.host = hostPath(object.fd);
		static const std::string deleted = " (deleted)";
		if (object.host.size() > deleted.size() && object.host.compare(object.host.size() - deleted.size(), deleted.size(), deleted) == 0) {
			struct stat st;
			// or a file that is really called that
			if (lstat(object.host.c_str(), &st) != 0 || st.st_ino != object.st.st_ino || st.st_dev != object.st.st_dev) {
				object.host.resize(object.host.size() - deleted.size());
			}
		}
		object.guest = object.host[0] == '/' ? guestPath(object.host) : object.host;
	}

	// what the folder and the name of a file that is to be made or removed amount to
	void identifyEntry(Object& object) {
		object.host = hostPath(object.parent);
		if (object.host != "/") {
			object.host += "/";
		}
		object.host += object.name;
		object.guest = guestPath(object.host);
	}

	static bool isProc(int fd) {
		struct statfs st;
		return fstatfs(fd, &st) == 0 && st.f_type == PROC_SUPER_MAGIC;
	}

	static bool parseProc(const std::string& host, ProcFile& file) {
		// procfs is mounted at /proc and in the prefix
		const size_t start = isBelow(host, "/proc") ? 5 : isBelow(host, prefix + "/proc") ? prefix.size() + 5 : 0;
		if (start == 0) {
			return false;
		}
		file.inner = start != 5 && membersProc;
		const char* rest = host.c_str() + start;
		if (*rest == '/') {
			char* end;
			const long pid = strtol(rest + 1, &end, 10);
			if (end != rest + 1 && (*end == '/' || *end == '\0')) {
				file.pid = file.inner ? outsidePid(pid_t(pid)) : pid_t(pid);
				rest = *end == '/' ? end + 1 : end;
			} else {
				rest++;
			}
		}
		file.rest = rest;
		return true;
	}

	FD base(int directory) {
		FD fd(directory == AT_FDCWD ? open(proc("cwd").c_str(), O_PATH | O_CLOEXEC) :
			open(proc("fd/" + std::to_string(directory)).c_str(), O_PATH | O_CLOEXEC));
		if (!fd) {
			fail(directory == AT_FDCWD ? errno : EBADF);
		}
		return fd;
	}

	static FD openBelow(int directory, const char* path, uint64_t flags) {
		struct open_how how {};
		how.flags = O_PATH | O_CLOEXEC | flags;
		how.resolve = RESOLVE_NO_MAGICLINKS;
		return FD(int(syscall(SYS_openat2, directory, path, &how, sizeof(how))));
	}

	enum { Follow = 1, Entry = 2 };

	// Looks a path up as the caller would. With Entry, the last name may be missing, and its folder
	// is held as well.
	Object resolve(int directory, const std::string& path, int flags) {
		if (path.empty()) {
			fail(ENOENT);
		}
		if (path.size() >= PATH_MAX) {
			fail(ENAMETOOLONG);
		}
		Object object;
		FD start = path[0] == '/' ? FD(checked(open("/", O_PATH | O_CLOEXEC))) : base(directory);

		if (!(flags & Entry)) {
			object.fd = openBelow(start.get(), path.c_str(), flags & Follow ? 0 : O_NOFOLLOW);
			if (object.fd) {
				identify(object);
				ProcFile file;
				// "self" was the broker
				if (!parseProc(object.host, file) || (file.pid != self && !S_ISLNK(object.st.st_mode))) {
					return object;
				}
				object = Object();
			} else if (errno != ELOOP && errno != ENOENT) {
				// through /proc/self or /dev/fd the kernel has looked at the broker's own descriptors,
				// where the number may be missing
				fail(errno);
			}
		}
		walk(std::move(start), path, flags, object);
		return object;
	}

	// The same one name at a time, for what the kernel cannot do on behalf of another process: the
	// links of procfs that lead to a process' own files
	void walk(FD at, std::string path, int flags, Object& object) {
		int links = 0;
		FD root(checked(open("/", O_PATH | O_CLOEXEC)));

		for (;;) {
			const size_t start = path.find_first_not_of('/');
			if (start == std::string::npos) {
				// it ends with a folder (or a link that has been followed)
				if (flags & Entry) {
					object.name.clear();
				}
				object.fd = std::move(at);
				identify(object);
				return;
			}
			const size_t end = std::min(path.find('/', start), path.size());
			const std::string name = path.substr(start, end - start);
			const std::string rest = path.substr(end);
			const bool last = rest.find_first_not_of('/') == std::string::npos;
			if (name.size() > NAME_MAX) {
				fail(ENAMETOOLONG);
			}

			if (last && (flags & Entry) && name != "." && name != "..") {
				struct stat st;
				const bool missing = fstatat(at.get(), name.c_str(), &st, AT_SYMLINK_NOFOLLOW) != 0;
				if (missing) {
					if (errno != ENOENT) {
						fail(errno);
					}
				} else if (!(S_ISLNK(st.st_mode) && ((flags & Follow) || !rest.empty()))) {
					object.fd = FD(checked(openat(at.get(), name.c_str(), O_PATH | O_NOFOLLOW | O_CLOEXEC)));
					checked(fstat(object.fd.get(), &object.st));
				}
				if (object.exists() || missing) {
					object.parent = std::move(at);
					object.name = name;
					identifyEntry(object);
					return;
				}
			}

			FD next(openat(at.get(), name.c_str(), O_PATH | O_NOFOLLOW | O_CLOEXEC));
			if (!next) {
				fail(errno);
			}
			struct stat st;
			checked(fstat(next.get(), &st));
			if (!S_ISLNK(st.st_mode)) {
				if (!last && !S_ISDIR(st.st_mode)) {
					fail(ENOTDIR);
				}
				if (last && !rest.empty() && !S_ISDIR(st.st_mode)) {
					fail(ENOTDIR);
				}
				at = std::move(next);
				path = rest;
				continue;
			}
			if (last && rest.empty() && !(flags & Follow)) {
				object.fd = std::move(next);
				identify(object);
				return;
			}
			if (++links > 40) {
				fail(ELOOP);
			}

			if (isProc(next.get())) {
				const std::string host = hostPath(next);
				ProcFile file;
				parseProc(host, file);
				if (file.pid == 0 && (file.rest == "self" || file.rest == "thread-self")) {
					path = ownName(file) + rest;
					continue;
				}
				if (file.pid != 0) {
					if (!isMember(file.pid)) {
						fail(EACCES);
					}
					// follows the link to the file itself
					at = FD(checked(openat(at.get(), name.c_str(), O_PATH | O_CLOEXEC)));
					path = rest;
					if (last && !(flags & Entry)) {
						object.fd = std::move(at);
						identify(object);
						return;
					}
					continue;
				}
			}

			char target[PATH_MAX];
			const ssize_t length = readlinkat(next.get(), "", target, sizeof(target));
			if (length < 0) {
				fail(errno);
			}
			path = std::string(target, length) + rest;
			if (path.size() >= PATH_MAX) {
				fail(ENAMETOOLONG);
			}
			if (target[0] == '/') {
				at = FD(checked(dup(root.get())));
			}
		}
	}

	// What Darling itself has to get at in every process, whatever the profile says; nothing here
	// belongs to the user. False if the policy decides.
	bool isRuntimeFile(const Object& object, bool write) {
		ProcFile file;
		if (parseProc(object.host, file)) {
			if (file.pid != 0) {
				if (file.pid != tgid() && !isMember(file.pid)) {
					SandboxPolicy::Subject other;
					other.targets = 1u << dserver_sandbox_target_others;
					enforce(policy->check("process-info-pidinfo", other), "process-info-pidinfo", object.host);
				}
				if (!write) {
					return true;
				}
				const auto slash = file.rest.rfind('/');
				const auto leaf = slash == std::string::npos ? file.rest : file.rest.substr(slash + 1);
				return isMember(file.pid) && (leaf == "comm" || leaf == "oom_score_adj" || leaf == "timerslack_ns" || leaf == "coredump_filter");
			}
			if (write) {
				return false;
			}
			if (file.rest.empty()) {
				// the list of processes; as a folder on the way to a file it is always there
				return true;
			}
			// what the machine is, which system calls that need no file tell as well
			for (const char* name: { "cpuinfo", "meminfo", "loadavg", "uptime", "stat", "version", "filesystems", "vmstat", "sys", "self", "thread-self", "net" /* a link into self */ }) {
				if (isBelow(file.rest, name)) {
					return true;
				}
			}
			return false;
		}
		if (write) {
			return false;
		}
		for (const char* folder: { "/sys/devices/system", "/sys/fs/cgroup" }) {
			if (isBelow(object.host, folder)) {
				return true;
			}
		}
		// the host's libraries, which the loader of a program needs
		if (object.st.st_uid == 0 && (S_ISREG(object.st.st_mode) || S_ISLNK(object.st.st_mode))) {
			const auto leaf = object.host.substr(object.host.rfind('/') + 1);
			if (isBelow(object.host, "/etc") && (leaf == "ld.so.cache" || leaf == "ld.so.preload")) {
				return true;
			}
			for (const char* folder: { "/lib", "/lib64", "/usr/lib", "/usr/lib64" }) {
				if (isBelow(object.host, folder) && leaf.find(".so") != std::string::npos) {
					return true;
				}
			}
		}
		// The system's own libraries: on macOS they are in the shared cache, which is mapped into
		// every process without opening a file that a profile could name.
		for (const char* folder: { "/usr/lib", "/System/Library/Frameworks", "/System/Library/PrivateFrameworks", "/usr/libexec/darling" }) {
			if (isBelow(object.guest, folder) && (S_ISLNK(object.st.st_mode) || isProgram(object))) {
				return true;
			}
		}
		// a program that may be run: here a loader in the process reads it, on macOS the kernel
		return S_ISREG(object.st.st_mode) && (object.st.st_mode & 0111) && allows("process-exec", object) && isProgram(object);
	}

	static bool isProgram(const Object& object) {
		if (!S_ISREG(object.st.st_mode)) {
			return false;
		}
		FD fd(open(object.fd.link().c_str(), O_RDONLY | O_CLOEXEC | O_NOCTTY));
		uint32_t magic;
		if (!fd || read(fd.get(), &magic, sizeof(magic)) != sizeof(magic)) {
			return false;
		}
		switch (magic) {
			case 0xfeedface: case 0xfeedfacf: case 0xcefaedfe: case 0xcffaedfe: // Mach-O
			case 0xcafebabe: case 0xbebafeca: case 0xcafebabf: case 0xbfbafeca: // fat
			case 0x464c457f: // ELF
				return true;
		}
		return false;
	}

	// POSIX semaphores and shared memory are files in /dev/shm (posix_ipc_name.c in
	// libsystem_kernel says how the names are written). False if the object is something else.
	bool requireShared(const Object& object, std::initializer_list<const char*> memory, std::initializer_list<const char*> semaphore) {
		static const std::string folder = "/dev/shm/";
		if (object.host.compare(0, folder.size(), folder) != 0) {
			return false;
		}
		std::string name = object.host.substr(folder.size());
		const bool isSemaphore = name.compare(0, 4, "sem.") == 0;
		if (isSemaphore) {
			name.erase(0, 4);
		}
		std::string guest = "/";
		if (name.compare(0, 2, "%.") == 0) {
			guest.clear();
			name.erase(0, 2);
		} else if (name == "%-") {
			name.clear();
		}
		for (size_t i = 0; i < name.size(); ++i) {
			if (name[i] == '%' && i + 2 < name.size()) {
				guest += char(strtol(name.substr(i + 1, 2).c_str(), nullptr, 16));
				i += 2;
			} else {
				guest += name[i];
			}
		}
		SandboxPolicy::Subject subject;
		subject.set(dserver_sandbox_key_ipc_posix_name, guest);
		for (const char* operation: isSemaphore ? semaphore : memory) {
			enforce(policy->check(operation, subject), operation, guest);
		}
		return true;
	}

	void requireRead(const Object& object) {
		if (!requireShared(object, { "ipc-posix-shm-read-data" }, { "ipc-posix-sem-open" }) && !isRuntimeFile(object, false)) {
			require("file-read-data", object);
		}
	}

	void requireStat(const Object& object) {
		if (requireShared(object, { "ipc-posix-shm-read-metadata" }, { "ipc-posix-sem-open" }) || isRuntimeFile(object, false)) {
			return;
		}
		require("file-read-metadata", object);
	}

	void requireUnlink(const Object& object) {
		if (!requireShared(object, { "ipc-posix-shm-write-unlink" }, { "ipc-posix-sem-unlink" })) {
			require("file-write-unlink", object);
		}
	}

	void requireMake(const Object& object, mode_t mode) {
		if (!requireShared(object, { "ipc-posix-shm-write-create" }, { "ipc-posix-sem-create" })) {
			requireCreate(object, mode);
		}
	}

	// Answers

	void giveDescriptor(FD fd, bool closeOnExec) {
		struct seccomp_notif_addfd request {};
		request.id = call->id;
		request.flags = SECCOMP_ADDFD_FLAG_SEND;
		request.srcfd = fd.get();
		request.newfd_flags = closeOnExec ? O_CLOEXEC : 0;
		if (ioctl(listener, SECCOMP_IOCTL_NOTIF_ADDFD, &request) < 0) {
			fail(errno);
		}
		answered = true;
	}

	// The member makes the call itself. Only right when what was checked cannot change any more.
	void letThrough() {
		struct seccomp_notif_resp response {};
		response.id = call->id;
		response.flags = SECCOMP_USER_NOTIF_FLAG_CONTINUE;
		ioctl(listener, SECCOMP_IOCTL_NOTIF_SEND, &response);
		answered = true;
	}

	// Runs a call that can wait. A timer interrupts it now and then to see if the caller is gone or
	// has a signal to handle, which would have interrupted the call.
	template<typename Call>
	long interruptible(Call make) {
		timer_t timer;
		struct sigevent event {};
		event.sigev_notify = SIGEV_THREAD_ID;
		event.sigev_signo = SIGUSR2;
		event._sigev_un._tid = int(syscall(SYS_gettid));
		checked(timer_create(CLOCK_MONOTONIC, &event, &timer));
		struct itimerspec interval {};
		interval.it_value.tv_nsec = interval.it_interval.tv_nsec = 20000000;
		timer_settime(timer, 0, &interval, nullptr);
		long result;
		int error;
		for (;;) {
			result = make();
			error = errno;
			if (result >= 0 || error != EINTR) {
				break;
			}
			if (ioctl(listener, SECCOMP_IOCTL_NOTIF_ID_VALID, &call->id) != 0 || hasSignal()) {
				break;
			}
		}
		timer_delete(timer);
		errno = error;
		return result;
	}

	bool hasSignal() {
		_status.clear();
		try {
			const uint64_t blocked = strtoull(statusField("SigBlk").c_str(), nullptr, 16);
			const uint64_t ignored = strtoull(statusField("SigIgn").c_str(), nullptr, 16);
			const uint64_t pending = strtoull(statusField("SigPnd").c_str(), nullptr, 16) | strtoull(statusField("ShdPnd").c_str(), nullptr, 16);
			return (pending & ~blocked & ~ignored) != 0;
		} catch (const Failure&) {
			return true;
		}
	}

	void takeUmask() {
		umask(mode_t(strtoul(statusField("Umask").c_str(), nullptr, 8)));
	}

	// The calls

	void openFile(int directory, uint64_t address, uint64_t flags, mode_t mode, uint64_t resolveFlags);
	void openTerminal(const Object& object, uint64_t flags);
	void statFile(int directory, uint64_t address, uint64_t buffer, int flags);
	void statxFile();
	void readLink();
	void accessFile(int directory, uint64_t address, int mode, int flags);
	void makeEntry();
	void removeEntry(int directory, uint64_t address, int flags);
	void renameEntry(int from, uint64_t fromAddress, int to, uint64_t toAddress, unsigned flags);
	void linkEntry(int from, uint64_t fromAddress, int to, uint64_t toAddress, int flags);
	void truncateFile();
	void changeMode(const Object& object, mode_t mode);
	void changeOwner(const Object& object, uid_t uid, gid_t gid);
	void changeTimes();
	void attributes();
	void watchFile();
	void controlDevice();
	void execute();
	void signalProcess();
	void changeProcess(pid_t pid);
	void connectSocket();
	void bindSocket();
	void listenSocket();
	void acceptConnection();
	void checkDatagramServer(const struct sockaddr_storage& address);
	void sendAddressed();
	void sendMessage();

	// Whether `path` names a descriptor of the caller that is open for `access` already
	bool heldFor(const std::string& path, int access) {
		const auto slash = path.rfind('/');
		char* end;
		const long fd = strtol(path.c_str() + slash + 1, &end, 10);
		if (end == path.c_str() + slash + 1 || *end != '\0') {
			return false;
		}
		FD file(open(proc("fdinfo/" + std::to_string(fd)).c_str(), O_RDONLY | O_CLOEXEC));
		char text[256];
		const ssize_t count = file ? read(file.get(), text, sizeof(text) - 1) : 0;
		text[std::max<ssize_t>(count, 0)] = '\0';
		const char* flags = strstr(text, "flags:");
		if (!flags) {
			return false;
		}
		const unsigned long opened = strtoul(flags + 6, nullptr, 8);
		return !(opened & O_PATH) && ((opened & O_ACCMODE) == O_RDWR || (opened & O_ACCMODE) == unsigned(access));
	}

	// With root's privileges the broker takes on the identity of the caller for the call
	void takeCredentials() {
		uid_t uid[4] {};
		gid_t gid[4] {};
		if (sscanf(statusField("Uid").c_str(), "%u %u %u %u", &uid[0], &uid[1], &uid[2], &uid[3]) != 4 ||
			sscanf(statusField("Gid").c_str(), "%u %u %u %u", &gid[0], &gid[1], &gid[2], &gid[3]) != 4) {
			fail(EPERM);
		}
		std::vector<gid_t> groups;
		const std::string list = statusField("Groups");
		for (const char* p = list.c_str(); ; ) {
			char* end;
			const unsigned long group = strtoul(p, &end, 10);
			if (end == p) {
				break;
			}
			groups.push_back(gid_t(group));
			p = end;
		}
		// the C library would change every thread
		if (syscall(SYS_setgroups, groups.size(), groups.data()) != 0) {
			fail(EPERM);
		}
		syscall(SYS_setfsgid, gid[3]);
		syscall(SYS_setfsuid, uid[3]);
		if (uid_t(syscall(SYS_setfsuid, -1)) != uid[3]) {
			fail(EPERM);
		}
	}

	Object ofDescriptor(int fd) {
		Object object;
		object.fd = FD(open(proc("fd/" + std::to_string(fd)).c_str(), O_PATH | O_CLOEXEC));
		if (!object.fd) {
			fail(EBADF);
		}
		identify(object);
		return object;
	}

	Object ofArguments(int directory, uint64_t address, int flags) {
		const std::string path = readString(address);
		if (path.empty() && (flags & AT_EMPTY_PATH)) {
			if (directory == AT_FDCWD) {
				Object object;
				object.fd = base(AT_FDCWD);
				identify(object);
				return object;
			}
			return ofDescriptor(directory);
		}
		return resolve(directory, path, flags & AT_SYMLINK_NOFOLLOW ? 0 : Follow);
	}

	bool isFile(const Object& object) {
		return object.host[0] == '/';
	}

	SandboxPolicy::Address addressOf(const struct sockaddr_storage& address, int protocol);
	void checkNetwork(const char* operation, int fd, const struct sockaddr_storage* remote, const struct sockaddr_storage* local);
	Object checkUnix(const char* operation, const struct sockaddr_un& address, socklen_t length);
	struct sockaddr_storage readAddress(uint64_t address, socklen_t length);
	void forward(const FD& socket, const std::vector<char>& data, const std::vector<FD>& descriptors);
};

void Request::openTerminal(const Object& object, uint64_t flags) {
	std::string path = object.fd.link();
	if (object.st.st_rdev == makedev(5, 0)) {
		// /dev/tty is a different terminal in the broker: open the caller's by its number
		const std::string file = proc("stat");
		FD fd(checked(open(file.c_str(), O_RDONLY | O_CLOEXEC)));
		char text[1024];
		const ssize_t count = read(fd.get(), text, sizeof(text) - 1);
		text[std::max<ssize_t>(count, 0)] = '\0';
		const char* end = strrchr(text, ')');
		int number = 0;
		if (!end || sscanf(end + 1, " %*c %*d %*d %*d %d", &number) != 1 || number == 0) {
			fail(ENXIO);
		}
		const unsigned device = unsigned(number), majorNumber = (device >> 8) & 0xfff, minorNumber = (device & 0xff) | ((device >> 12) & 0xfff00);
		path = majorNumber >= 136 && majorNumber <= 143 ? "/dev/pts/" + std::to_string((majorNumber - 136) * 256 + minorNumber) :
			"/dev/char/" + std::to_string(majorNumber) + ":" + std::to_string(minorNumber);
	}
	FD fd(checked(open(path.c_str(), int(flags & (O_ACCMODE | O_NONBLOCK | O_APPEND)) | O_NOCTTY | O_CLOEXEC)));
	if (object.st.st_rdev == makedev(5, 2)) {
		unsigned index;
		if (ioctl(fd.get(), TIOCGPTN, &index) == 0) {
			FD slave(open(("/dev/pts/" + std::to_string(index)).c_str(), O_PATH | O_CLOEXEC));
			std::lock_guard lock(terminalLock);
			for (auto i = terminals.begin(); i != terminals.end();) {
				struct stat st;
				i = fstat(i->second.get(), &st) != 0 || st.st_nlink == 0 ? terminals.erase(i) : std::next(i);
			}
			terminals[index] = std::move(slave);
		}
	}
	giveDescriptor(std::move(fd), flags & O_CLOEXEC);
}

void Request::openFile(int directory, uint64_t address, uint64_t flags, mode_t mode, uint64_t resolveFlags) {
	const std::string path = readString(address);

	if (flags & O_PATH) {
		Object object = resolve(directory, path, flags & O_NOFOLLOW ? 0 : Follow);
		if (resolveFlags & (RESOLVE_NO_SYMLINKS | RESOLVE_BENEATH | RESOLVE_IN_ROOT | RESOLVE_NO_MAGICLINKS | RESOLVE_NO_XDEV)) {
			// the kernel applies the caller's limits; it has to arrive at the same file
			struct open_how how {};
			how.flags = flags | O_CLOEXEC;
			how.resolve = resolveFlags;
			FD start = path[0] == '/' && !(resolveFlags & RESOLVE_IN_ROOT) ? FD(checked(open("/", O_PATH | O_CLOEXEC))) : base(directory);
			object = Object();
			object.fd = FD(checked(syscall(SYS_openat2, start.get(), path.c_str(), &how, sizeof(how))));
			identify(object);
			ProcFile file;
			if (parseProc(object.host, file) && (file.pid == self || (file.pid != 0 && !isMember(file.pid)))) {
				fail(EPERM);
			}
		}
		if ((flags & O_DIRECTORY) && !S_ISDIR(object.st.st_mode)) {
			fail(ENOTDIR);
		}
		// Such a descriptor reads nothing. Of a folder it says no more than that it is there, which
		// looking up a path in it says as well.
		if (isFile(object) && !S_ISDIR(object.st.st_mode)) {
			requireStat(object);
		}
		giveDescriptor(std::move(object.fd), flags & O_CLOEXEC);
		return;
	}

	const int access = int(flags & O_ACCMODE);
	const bool reads = access != O_WRONLY, writes = access != O_RDONLY || (flags & O_TRUNC);

	if ((flags & O_TMPFILE) == O_TMPFILE) {
		Object folder = resolve(directory, path, Follow);
		Object file;
		file.host = folder.host + "/#";
		file.guest = guestPath(file.host);
		requireMake(file, S_IFREG);
		takeUmask();
		giveDescriptor(FD(checked(open(folder.fd.link().c_str(), int(flags) | O_CLOEXEC, mode))), flags & O_CLOEXEC);
		return;
	}

	for (int attempt = 0; attempt < 16; ++attempt) {
		const bool follow = !(flags & O_NOFOLLOW) && (flags & (O_CREAT | O_EXCL)) != (O_CREAT | O_EXCL);
		Object object = resolve(directory, path, (follow ? Follow : 0) | (flags & O_CREAT ? Entry : 0));

		if (!object.exists()) {
			if (object.name.empty()) {
				fail(ENOENT);
			}
			requireMake(object, S_IFREG);
			takeUmask();
			const int fd = openat(object.parent.get(), object.name.c_str(), int(flags) | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, mode & 07777);
			if (fd < 0 && errno == EEXIST && !(flags & O_EXCL)) {
				continue; // someone was faster
			}
			giveDescriptor(FD(checked(fd)), flags & O_CLOEXEC);
			return;
		}
		if ((flags & O_CREAT) && (flags & O_EXCL)) {
			fail(EEXIST);
		}
		if (S_ISLNK(object.st.st_mode)) {
			fail(ELOOP);
		}
		if ((flags & O_DIRECTORY) && !S_ISDIR(object.st.st_mode)) {
			fail(ENOTDIR);
		}
		if (S_ISDIR(object.st.st_mode) && (writes || (flags & O_CREAT))) {
			fail(EISDIR);
		}

		// A descriptor that the caller has can be opened again for what it was opened for: that is
		// what /dev/fd does. Without a name, only having the descriptor gives access to the file.
		bool held = false;
		if (isBelow(path, "/proc/self/fd") || isBelow(path, "/dev/fd") || !isFile(object)) {
			held = heldFor(path, access) || !isFile(object);
		}
		if (!held) {
			if (S_ISCHR(object.st.st_mode) && object.st.st_rdev == makedev(5, 2)) {
				const auto subject = subjectOf(object);
				enforce(policy->check("pseudo-tty", subject), "pseudo-tty", object.guest);
			}
			// (whoever has a semaphore can post to it and wait for it, so that has to be allowed too)
			if (requireShared(object, {}, { "ipc-posix-sem-open", "ipc-posix-sem-post", "ipc-posix-sem-wait" })) {
				if (reads) {
					requireShared(object, { "ipc-posix-shm-read-data" }, {});
				}
				if (writes) {
					requireShared(object, { "ipc-posix-shm-write-data" }, {});
				}
			} else {
				if (reads && !isRuntimeFile(object, false)) {
					require("file-read-data", object);
				}
				if (writes && !isRuntimeFile(object, true)) {
					require("file-write-data", object);
				}
			}
		}

		if (vnodeTypes(object.st.st_mode, object.st.st_rdev) & (1u << dserver_sandbox_vnode_tty)) {
			openTerminal(object, flags);
			return;
		}
		const int openFlags = int(flags & ~uint64_t(O_CREAT | O_EXCL | O_NOFOLLOW)) | O_CLOEXEC | O_NOCTTY;
		const std::string link = object.fd.link();
		const long fd = S_ISFIFO(object.st.st_mode) ? interruptible([&] { return open(link.c_str(), openFlags); }) : open(link.c_str(), openFlags);
		giveDescriptor(FD(checked(fd)), flags & O_CLOEXEC);
		return;
	}
	fail(EAGAIN);
}

void Request::statFile(int directory, uint64_t address, uint64_t buffer, int flags) {
	if (number == SYS_newfstatat && args[4] == PATH_WALK) {
		// a step of a lookup: a link is read on the way, anything else is only passed through
		Object object = resolve(directory, readString(address), 0);
		struct stat st = object.st;
		if (isFile(object) && !isRuntimeFile(object, false) && !allows("file-read-metadata", object)) {
			if (S_ISLNK(st.st_mode)) {
				require("file-read-metadata", object);
			}
			struct stat known {};
			known.st_mode = st.st_mode & S_IFMT;
			known.st_dev = st.st_dev;
			known.st_ino = st.st_ino;
			if (S_ISDIR(st.st_mode)) {
				known.st_mtim = st.st_mtim;
				known.st_ctim = st.st_ctim;
				known.st_nlink = st.st_nlink;
			}
			st = known;
		}
		writeMemory(buffer, &st, sizeof(st));
		return;
	}
	Object object = ofArguments(directory, address, flags);
	if (isFile(object) && !(flags & AT_EMPTY_PATH)) {
		requireStat(object);
	}
	writeMemory(buffer, &object.st, sizeof(object.st));
}

void Request::statxFile() {
	Object object = ofArguments(int(args[0]), args[1], int(args[2]));
	if (isFile(object) && !(args[2] & AT_EMPTY_PATH)) {
		requireStat(object);
	}
	struct statx result;
	checked(syscall(SYS_statx, object.fd.get(), "", AT_EMPTY_PATH | (args[2] & AT_STATX_SYNC_TYPE), unsigned(args[3]), &result));
	writeMemory(args[4], &result, sizeof(result));
}

void Request::readLink() {
	const std::string path = readString(args[1]);
	Object object = path.empty() ? ofDescriptor(int(args[0])) : resolve(int(args[0]), path, 0);
	const size_t size = size_t(args[3]);
	if (size == 0 || size > INT_MAX) {
		fail(EINVAL);
	}
	if (!S_ISLNK(object.st.st_mode)) {
		fail(EINVAL);
	}
	requireStat(object);
	ProcFile file;
	std::string target;
	if (parseProc(object.host, file) && file.pid == 0 && (file.rest == "self" || file.rest == "thread-self")) {
		target = ownName(file);
	} else {
		char buffer[PATH_MAX + 32];
		target.assign(buffer, checked(readlinkat(object.fd.get(), "", buffer, sizeof(buffer))));
	}
	target.resize(std::min(target.size(), size));
	writeMemory(args[2], target.data(), target.size());
	value = int64_t(target.size());
}

void Request::accessFile(int directory, uint64_t address, int mode, int flags) {
	Object object = ofArguments(directory, address, flags);
	if (isFile(object)) {
		if (mode & R_OK) {
			requireRead(object);
		}
		if ((mode & W_OK) && !isRuntimeFile(object, true)) {
			// a folder is written to by making files in it; which ones, only their names can tell
			require(S_ISDIR(object.st.st_mode) ? "file-write-create" : "file-write-data", object);
		}
		if (!(mode & (R_OK | W_OK)) && !allows("file-test-existence", object) && !((mode & X_OK) && allows("process-exec", object))) {
			requireStat(object);
		}
	}
	if (S_ISLNK(object.st.st_mode)) {
		return; // the link itself, which has no permissions
	}
	checked(syscall(SYS_faccessat2, object.fd.get(), "", mode, AT_EMPTY_PATH | (flags & AT_EACCESS)));
}

void Request::makeEntry() {
	const bool symlink = number == SYS_symlinkat;
	const int directory = int(symlink ? args[1] : args[0]);
	const std::string path = readString(symlink ? args[2] : args[1]);
	Object object = resolve(directory, path, Entry);
	if (object.exists()) {
		fail(EEXIST);
	}
	// "missing/" is a folder that can be made, but not a file
	if (number != SYS_mkdirat && path.back() == '/') {
		fail(ENOENT);
	}

	const mode_t mode = mode_t(args[2]);
	if (symlink) {
		const std::string target = readString(args[0]);
		requireMake(object, S_IFLNK);
		checked(symlinkat(target.c_str(), object.parent.get(), object.name.c_str()));
		return;
	}
	takeUmask();
	if (number == SYS_mkdirat) {
		requireMake(object, S_IFDIR);
		checked(mkdirat(object.parent.get(), object.name.c_str(), mode));
		return;
	}
	const mode_t type = mode & S_IFMT ? mode & S_IFMT : S_IFREG;
	requireMake(object, type);
	if (type == S_IFCHR || type == S_IFBLK) {
		requireCreate(object, type, "file-mknod");
	}
	checked(mknodat(object.parent.get(), object.name.c_str(), mode, dev_t(args[3])));
}

void Request::removeEntry(int directory, uint64_t address, int flags) {
	if (flags & ~AT_REMOVEDIR) {
		fail(EINVAL);
	}
	const std::string path = readString(address);
	Object object = resolve(directory, path, Entry);
	if (object.name.empty()) {
		fail(path.back() == '.' && flags ? EINVAL : flags ? EBUSY : EISDIR);
	}
	if (!object.exists()) {
		fail(ENOENT);
	}
	if (flags && !S_ISDIR(object.st.st_mode)) {
		fail(ENOTDIR);
	}
	if (!flags && S_ISDIR(object.st.st_mode)) {
		fail(EISDIR);
	}
	requireUnlink(object);
	// (it fails if the name has become a file of the other kind since)
	checked(unlinkat(object.parent.get(), object.name.c_str(), flags));
}

void Request::renameEntry(int from, uint64_t fromAddress, int to, uint64_t toAddress, unsigned flags) {
	const std::string fromPath = readString(fromAddress), toPath = readString(toAddress);
	Object source = resolve(from, fromPath, Entry), target = resolve(to, toPath, Entry);
	if (source.name.empty() || target.name.empty()) {
		fail(EBUSY);
	}
	if (!source.exists()) {
		fail(ENOENT);
	}
	if (!S_ISDIR(source.st.st_mode) && (fromPath.back() == '/' || toPath.back() == '/')) {
		fail(ENOTDIR);
	}
	isWayIn(source.st); // before it goes
	requireUnlink(source);
	requireMake(target, source.st.st_mode);
	if (target.exists() && !(flags & RENAME_NOREPLACE)) {
		requireUnlink(target);
		if (flags & RENAME_EXCHANGE) {
			requireMake(source, target.st.st_mode);
		}
	}
	if (flags & RENAME_WHITEOUT) {
		fail(EINVAL);
	}
	checked(syscall(SYS_renameat2, source.parent.get(), source.name.c_str(), target.parent.get(), target.name.c_str(), flags));

	// The rules may tell folders from files: if another thread put something else in its place
	// since, that is moved back.
	struct stat moved;
	if (fstatat(target.parent.get(), target.name.c_str(), &moved, AT_SYMLINK_NOFOLLOW) == 0 &&
		(moved.st_mode & S_IFMT) != (source.st.st_mode & S_IFMT)) {
		syscall(SYS_renameat2, target.parent.get(), target.name.c_str(), source.parent.get(), source.name.c_str(), RENAME_NOREPLACE);
		fail(EPERM);
	}
}

void Request::linkEntry(int from, uint64_t fromAddress, int to, uint64_t toAddress, int flags) {
	Object source = resolve(from, readString(fromAddress), flags & AT_SYMLINK_FOLLOW ? Follow : 0);
	Object target = resolve(to, readString(toAddress), Entry);
	if (target.exists()) {
		fail(EEXIST);
	}
	if (S_ISDIR(source.st.st_mode)) {
		fail(EPERM);
	}
	if (!isFile(source)) {
		fail(EXDEV);
	}
	requireMake(target, source.st.st_mode);
	// The new name must not give more access to the file than the old one does. (A file that never
	// had a name, or a new semaphore, has only the maker's.)
	if (source.st.st_nlink > 0 && !requireShared(source, {}, {})) {
		require("file-link", source);
		for (const char* operation: { "file-read-data", "file-write-data", "file-write-mode", "file-write-owner", "file-write-times", "file-write-xattr",
				"file-write-flags", "network-outbound" }) {
			if (strcmp(operation, "network-outbound") == 0 && !S_ISSOCK(source.st.st_mode)) {
				continue;
			}
			auto oldName = subjectOf(source), newName = subjectOf(target.guest, vnodeTypes(source.st.st_mode), &source.st);
			if (S_ISSOCK(source.st.st_mode)) {
				oldName.remote = newName.remote = unixAddress();
			}
			if (policy->check(operation, newName).allowed) {
				enforce(policy->check(operation, oldName), operation, source.guest);
			}
		}
	}
	checked(linkat(AT_FDCWD, source.fd.link().c_str(), target.parent.get(), target.name.c_str(), AT_SYMLINK_FOLLOW));
}

void Request::truncateFile() {
	Object object = resolve(AT_FDCWD, readString(args[0]), Follow);
	if (S_ISDIR(object.st.st_mode)) {
		fail(EISDIR);
	}
	if (!S_ISREG(object.st.st_mode)) {
		fail(EINVAL);
	}
	if (isFile(object) && !requireShared(object, { "ipc-posix-shm-write-data" }, { "ipc-posix-sem-open" })) {
		require("file-write-data", object);
	}
	checked(truncate(object.fd.link().c_str(), off_t(args[1])));
}

void Request::changeMode(const Object& object, mode_t mode) {
	if (isFile(object) && !requireShared(object, { "ipc-posix-shm-write-data" }, { "ipc-posix-sem-open" })) {
		require("file-write-mode", object);
		if (mode & (S_ISUID | S_ISGID)) {
			require("file-write-setugid", object);
		}
	}
	if (S_ISLNK(object.st.st_mode)) {
		fail(EOPNOTSUPP);
	}
	checked(chmod(object.fd.link().c_str(), mode));
}

void Request::changeOwner(const Object& object, uid_t uid, gid_t gid) {
	if (isFile(object) && !requireShared(object, { "ipc-posix-shm-write-data" }, { "ipc-posix-sem-open" })) {
		require("file-write-owner", object);
	}
	checked(fchownat(object.fd.get(), "", uid, gid, AT_EMPTY_PATH));
}

void Request::changeTimes() {
	Object object = args[1] == 0 ? ofDescriptor(int(args[0])) : ofArguments(int(args[0]), args[1], int(args[3]));
	struct timespec times[2];
	if (args[2] != 0) {
		readMemory(args[2], times, sizeof(times));
	}
	if (isFile(object) && !requireShared(object, { "ipc-posix-shm-write-data" }, { "ipc-posix-sem-open" })) {
		require("file-write-times", object);
	}
	checked(utimensat(object.fd.get(), "", args[2] ? times : nullptr, AT_EMPTY_PATH));
}

void Request::attributes() {
	const bool ofFD = number == SYS_fsetxattr || number == SYS_fremovexattr;
	const bool follow = number == SYS_getxattr || number == SYS_listxattr || number == SYS_setxattr || number == SYS_removexattr;
	const bool list = number == SYS_listxattr || number == SYS_llistxattr;
	const bool get = number == SYS_getxattr || number == SYS_lgetxattr;
	const bool set = number == SYS_setxattr || number == SYS_lsetxattr || number == SYS_fsetxattr;
	Object object = ofFD ? ofDescriptor(int(args[0])) : resolve(AT_FDCWD, readString(args[0]), follow ? Follow : 0);
	const std::string name = list ? std::string() : readString(args[1], XATTR_NAME_MAX + 1);
	const std::string link = object.fd.link();

	if (isFile(object) && !(!get && !list ? false : isRuntimeFile(object, false))) {
		// st_flags is kept in an attribute (bsdflags.h in libsystem_kernel), and stat() reads it
		const bool flagsAttribute = name == "user.darling.bsdflags";
		if (get || list) {
			require(flagsAttribute ? "file-read-metadata" : "file-read-xattr", object);
		} else {
			require(flagsAttribute ? "file-write-flags" : name == "user.com.apple.system.Security" ? "file-write-acl" : "file-write-xattr", object);
		}
	}
	if (S_ISLNK(object.st.st_mode)) {
		// the host has no user attributes on links
		if (list) {
			return;
		}
		fail(get ? ENODATA : EPERM);
	}
	if (get || list) {
		const size_t size = std::min<size_t>(size_t(args[list ? 2 : 3]), XATTR_SIZE_MAX);
		std::vector<char> buffer(size);
		value = list ? checked(listxattr(link.c_str(), buffer.data(), size)) : checked(getxattr(link.c_str(), name.c_str(), buffer.data(), size));
		if (size > 0) {
			writeMemory(args[list ? 1 : 2], buffer.data(), size_t(value));
		}
	} else if (set) {
		if (args[3] > XATTR_SIZE_MAX) {
			fail(E2BIG);
		}
		std::vector<char> buffer(args[3]);
		if (!buffer.empty()) {
			readMemory(args[2], buffer.data(), buffer.size());
		}
		checked(setxattr(link.c_str(), name.c_str(), buffer.data(), buffer.size(), int(args[4])));
	} else {
		checked(removexattr(link.c_str(), name.c_str()));
	}
}

void Request::watchFile() {
	Object object = resolve(AT_FDCWD, readString(args[1]), args[2] & IN_DONT_FOLLOW ? 0 : Follow);
	if (isFile(object)) {
		// what happens in a folder is what reading it would show
		if (S_ISDIR(object.st.st_mode)) {
			requireRead(object);
		} else {
			requireStat(object);
		}
	}
	FD watcher = descriptor(int(args[0]));
	if ((args[2] & IN_ONLYDIR) && !S_ISDIR(object.st.st_mode)) {
		fail(ENOTDIR);
	}
	if (S_ISLNK(object.st.st_mode)) {
		fail(EACCES);
	}
	value = checked(inotify_add_watch(watcher.get(), object.fd.link().c_str(), uint32_t(args[2]) & ~uint32_t(IN_DONT_FOLLOW)));
}

void Request::controlDevice() {
	const uint32_t command = uint32_t(args[1]);
	if (command == FICLONE || command == FICLONERANGE) {
		struct file_clone_range range {};
		range.src_fd = int(args[2]);
		if (command == FICLONERANGE) {
			readMemory(args[2], &range, sizeof(range));
		}
		FD target = descriptor(int(args[0])), source = descriptor(int(range.src_fd));
		Object object = ofDescriptor(int(range.src_fd));
		struct stat pinned;
		checked(fstat(source.get(), &pinned));
		if (pinned.st_ino != object.st.st_ino || pinned.st_dev != object.st.st_dev) {
			fail(EBADF);
		}
		if (isFile(object)) {
			require("file-clone", object);
		}
		range.src_fd = source.get();
		checked(ioctl(target.get(), FICLONERANGE, &range));
		return;
	}
	Object object = ofDescriptor(int(args[0]));
	if (!isFile(object)) {
		letThrough();
		return;
	}

	if (S_ISREG(object.st.st_mode) || S_ISDIR(object.st.st_mode)) {
		switch (command) {
			case uint32_t(FS_IOC_GETFLAGS):
			case uint32_t(FS_IOC_FSGETXATTR):
			case uint32_t(FS_IOC_GETVERSION):
			case uint32_t(FIGETBSZ):
			case 0xc020660b: // FS_IOC_FIEMAP
				letThrough();
				return;
			case uint32_t(FS_IOC_SETFLAGS): {
				int flags;
				require("file-write-flags", object);
				readMemory(args[2], &flags, sizeof(flags));
				FD fd = descriptor(int(args[0]));
				checked(ioctl(fd.get(), FS_IOC_SETFLAGS, &flags));
				return;
			}
		}
		// Terminal calls are how a program finds out that a file is no terminal.
		fail((command >> 8 & 0xff) == 'T' || command == 0x540b ? ENOTTY : EPERM);
	}

	// The commands of Darwin that libsystem_kernel turns into these (termios.c there)
	static const std::map<uint32_t, uint64_t> commands = {
		{ uint32_t(TCGETS), 0x40487413 }, { uint32_t(TCSETS), 0x80487414 }, { uint32_t(TCSETSW), 0x80487415 }, { uint32_t(TCSETSF), 0x80487416 },
		{ uint32_t(TCGETS2), 0x40487413 }, { uint32_t(TCSETS2), 0x80487414 }, { uint32_t(TCSETSW2), 0x80487415 }, { uint32_t(TCSETSF2), 0x80487416 },
		{ uint32_t(TIOCGWINSZ), 0x40087468 }, { uint32_t(TIOCSWINSZ), 0x80087467 }, { uint32_t(TIOCSTI), 0x80017472 },
		{ uint32_t(TIOCGPGRP), 0x40047477 }, { uint32_t(TIOCSPGRP), 0x80047476 }, { uint32_t(TIOCSCTTY), 0x20007461 },
		{ uint32_t(TIOCNOTTY), 0x20007471 }, { uint32_t(TIOCOUTQ), 0x40047473 }, { uint32_t(TIOCGSID), 0x40047463 },
		{ uint32_t(TIOCGPTN), 0x40807453 }, { uint32_t(TIOCSPTLCK), 0x20007452 }, { uint32_t(TIOCGPTPEER), 0x20007454 },
	};
	auto subject = subjectOf(object);
	auto known = commands.find(command);
	if (known != commands.end()) {
		subject.setNumber(dserver_sandbox_key_ioctl_command, known->second);
	}
	enforce(policy->check("file-ioctl", subject), "file-ioctl", object.guest);
	// Most of these act on the caller's session, so nobody else can make them. Another thread can
	// only put another of the process' own descriptors in place.
	letThrough();
}

void Request::execute() {
	Object program = resolve(AT_FDCWD, readString(args[0]), Follow);
	std::string path;
	const char* operation = "process-exec";

	// (the same file has another device number when the prefix shows it)
	auto isLoader = [&](const std::string& name) {
		struct stat st;
		return stat(name.c_str(), &st) == 0 && st.st_ino == program.st.st_ino && st.st_dev == program.st.st_dev;
	};
	if (isLoader(loader) || isLoader(prefix + "/usr/libexec/darling/mldr")) {
		// "loader!program", or the loader and the interpreter of a script (execve.c)
		uint64_t arguments[2];
		readMemory(args[1], arguments, sizeof(arguments));
		const std::string first = readString(arguments[0]);
		const auto mark = first.find('!');
		if (mark != std::string::npos) {
			path = first.substr(mark + 1);
		} else {
			path = readString(arguments[1]);
			operation = "process-exec-interpreter";
		}
		program = resolve(AT_FDCWD, path, Follow);
	}
	if (!allows(operation, program)) {
		// A script's interpreter arrives as "loader!interpreter", after libsystem_kernel checked the script
		// with process-exec. A program without a script needs process-exec itself.
		if (strcmp(operation, "process-exec") != 0 || !allows("process-exec-interpreter", program)) {
			require("process-exec", program);
		}
	}
	letThrough();
}

void Request::signalProcess() {
	const pid_t pid = pid_t(args[0]);
	auto check = [&](pid_t target) {
		SandboxPolicy::Subject subject;
		if (target == tgid()) {
			subject.targets = 1u << dserver_sandbox_target_self | 1u << dserver_sandbox_target_same_sandbox;
		} else {
			subject.targets = 1u << (isMember(target) ? dserver_sandbox_target_same_sandbox : dserver_sandbox_target_others);
			FD fd(open(("/proc/" + std::to_string(target) + "/stat").c_str(), O_RDONLY | O_CLOEXEC));
			char text[1024];
			const ssize_t count = fd ? read(fd.get(), text, sizeof(text) - 1) : 0;
			text[std::max<ssize_t>(count, 0)] = '\0';
			const char* end = strrchr(text, ')');
			int parent;
			if (end && sscanf(end + 1, " %*c %d", &parent) == 1 && parent == tgid()) {
				subject.targets |= 1u << dserver_sandbox_target_children;
			}
		}
		enforce(policy->check("signal", subject), "signal", std::to_string(target));
	};

	if (number == SYS_tkill) {
		// (nobody has a number that is not found, and the kernel says so)
		const pid_t thread = outsidePid(pid);
		if (thread > 0) {
			check(isOwnThread(thread) ? tgid() : thread);
		}
	} else if (pid > 0) {
		const pid_t target = outsidePid(pid);
		if (target > 0) {
			check(target);
		}
	} else {
		// a group: all of it has to be allowed
		const pid_t group = pid == 0 ? innermost(status(), "NSpgid") : pid == -1 ? 0 : -pid;
		DIR* folder = opendir("/proc");
		if (!folder) {
			fail(EPERM);
		}
		std::vector<pid_t> targets;
		while (struct dirent* entry = readdir(folder)) {
			const pid_t candidate = pid_t(strtol(entry->d_name, nullptr, 10));
			if (candidate <= 0 || candidate == self) {
				continue;
			}
			// (a process of another namespace with the same number only makes this stricter)
			if (group == 0 || innermost(readFile(std::string("/proc/") + entry->d_name + "/status"), "NSpgid") == group) {
				targets.push_back(candidate);
			}
		}
		closedir(folder);
		for (pid_t target: targets) {
			check(target);
		}
	}
	letThrough();
}

void Request::changeProcess(pid_t pid) {
	pid = outsidePid(pid);
	if (!isOwnThread(pid) && !isMember(pid)) {
		SandboxPolicy::Subject other;
		other.targets = 1u << dserver_sandbox_target_others;
		// reading another process' limits is harmless
		if (!(number == SYS_prlimit64 && args[2] == 0)) {
			// (a limit can kill, as a signal does)
			const char* operation = number == SYS_prlimit64 ? "signal" : "system-sched";
			enforce(policy->check(operation, other), operation, std::to_string(pid));
		}
	}
	letThrough();
}

struct sockaddr_storage Request::readAddress(uint64_t address, socklen_t length) {
	struct sockaddr_storage result {};
	if (length > sizeof(result)) {
		fail(EINVAL);
	}
	if (length > 0) {
		readMemory(address, &result, length);
	}
	return result;
}

SandboxPolicy::Address Request::addressOf(const struct sockaddr_storage& address, int protocol) {
	SandboxPolicy::Address result;
	result.protocol = protocol == IPPROTO_TCP ? dserver_sandbox_tcp : protocol == IPPROTO_UDP ? dserver_sandbox_udp : dserver_sandbox_ip;
	if (address.ss_family == AF_INET6) {
		const auto& in6 = reinterpret_cast<const struct sockaddr_in6&>(address);
		result.family = dserver_sandbox_ip6;
		result.port = ntohs(in6.sin6_port);
		result.localhost = IN6_IS_ADDR_LOOPBACK(&in6.sin6_addr) || (IN6_IS_ADDR_V4MAPPED(&in6.sin6_addr) && in6.sin6_addr.s6_addr[12] == 127);
	} else {
		const auto& in = reinterpret_cast<const struct sockaddr_in&>(address);
		result.family = dserver_sandbox_ip4;
		result.port = ntohs(in.sin_port);
		result.localhost = ntohl(in.sin_addr.s_addr) >> 24 == 127;
	}
	return result;
}

static bool isUnspecified(const struct sockaddr_storage& address) {
	if (address.ss_family == AF_INET6) {
		const auto& in6 = reinterpret_cast<const struct sockaddr_in6&>(address);
		return IN6_IS_ADDR_UNSPECIFIED(&in6.sin6_addr) || (IN6_IS_ADDR_V4MAPPED(&in6.sin6_addr) && in6.sin6_addr.s6_addr32[3] == 0);
	}
	return reinterpret_cast<const struct sockaddr_in&>(address).sin_addr.s_addr == INADDR_ANY;
}

// Taking an address and waiting for connections go together. OpenAI Codex allows network-inbound alone for servers when
// a program may use the network, and network-bind alone for the unix sockets that it may make (seatbelt.rs), and tests
// that a program can bind, listen and accept (seatbelt_daemon_socket_tests.rs). So where only "default" denies one of
// them, a rule that allows the other one is enough.
static SandboxPolicy::Verdict checkServer(const char* operation, const SandboxPolicy::Subject& subject, bool isUnix) {
	const auto verdict = policy->check(operation, subject);
	const bool binds = strcmp(operation, "network-bind") == 0;
	if (!verdict.allowed && verdict.byDefault && (binds || (isUnix && strcmp(operation, "network-inbound") == 0))) {
		const auto other = policy->check(binds ? "network-inbound" : "network-bind", subject);
		if (other.allowed) {
			return other;
		}
	}
	return verdict;
}

void Request::checkNetwork(const char* operation, int fd, const struct sockaddr_storage* remote, const struct sockaddr_storage* local) {
	int domain = 0, type = 0, protocol = 0;
	socklen_t size = sizeof(int);
	getsockopt(fd, SOL_SOCKET, SO_DOMAIN, &domain, &size);
	getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &size);
	getsockopt(fd, SOL_SOCKET, SO_PROTOCOL, &protocol, &size);
	if (domain != AF_INET && domain != AF_INET6) {
		fail(EPERM);
	}

	SandboxPolicy::Subject subject;
	subject.setNumber(dserver_sandbox_key_socket_domain, domain == AF_INET ? 2 : 30);
	subject.setNumber(dserver_sandbox_key_socket_type, type);
	subject.setNumber(dserver_sandbox_key_socket_protocol, protocol);
	struct sockaddr_storage own {};
	if (!local) {
		size = sizeof(own);
		getsockname(fd, reinterpret_cast<struct sockaddr*>(&own), &size);
		local = &own;
	}
	subject.local = addressOf(*local, protocol);
	std::string what = "local port " + std::to_string(subject.local->port);
	if (remote) {
		subject.remote = addressOf(*remote, protocol);
		// the host sends to itself what is sent to no address
		subject.remote->localhost |= isUnspecified(*remote);
		what = (subject.remote->localhost ? "localhost:" : "port ") + std::to_string(subject.remote->port);
	}
	auto verdict = checkServer(operation, subject, false);
	if (!verdict.allowed && !remote && strcmp(operation, "network-inbound") == 0 && isUnspecified(*local)) {
		// Waiting on every address for what a rule only allows from some: acceptConnection() sees who comes.
		subject.local->localhost = true;
		verdict = checkServer(operation, subject, false);
	}
	enforce(verdict, operation, what);
}

Object Request::checkUnix(const char* operation, const struct sockaddr_un& address, socklen_t length) {
	const size_t offset = offsetof(struct sockaddr_un, sun_path);
	const std::string path(address.sun_path, length > offset ? strnlen(address.sun_path, length - offset) : 0);
	if (path.empty()) {
		// the host's abstract names do not exist on macOS, so no profile can speak of them
		log("%d: deny %s abstract socket", tid, operation);
		fail(EPERM);
	}
	const bool binds = strcmp(operation, "network-bind") == 0;
	Object object = resolve(AT_FDCWD, path, binds ? Entry : Follow);
	if (binds ? object.exists() : !S_ISSOCK(object.st.st_mode)) {
		fail(binds ? EADDRINUSE : ECONNREFUSED);
	}
	if (object.exists() && isWayIn(object.st)) {
		log("%d: deny %s shellspawn", tid, operation);
		fail(EPERM);
	}

	auto subject = subjectOf(object.guest, 1u << dserver_sandbox_vnode_socket);
	subject.setNumber(dserver_sandbox_key_socket_domain, 1);
	(binds ? subject.local : subject.remote) = unixAddress();
	const auto verdict = checkServer(operation, subject, true);
	enforce(verdict, operation, object.guest);
	if (!verdict.byPath && isBelow(object.guest, "/Volumes/SystemRoot")) {
		// A service of the host (its session bus, a container engine) starts programs outside of the
		// sandbox and has no counterpart on macOS that would refuse to. A profile that means it has
		// to name it.
		log("%d: deny %s %s: not named by a rule", tid, operation, object.guest.c_str());
		fail(EPERM);
	}
	return object;
}

void Request::connectSocket() {
	struct sockaddr_storage address = readAddress(args[1], socklen_t(args[2]));
	socklen_t length = socklen_t(args[2]);
	FD socket = descriptor(int(args[0]));

	if (length >= sizeof(sa_family_t) && address.ss_family == AF_UNIX) {
		struct sockaddr_un& local = reinterpret_cast<struct sockaddr_un&>(address);
		if (std::string(local.sun_path, strnlen(local.sun_path, sizeof(local.sun_path))) == prefix + "/.darlingserver.sock") {
			int type = 0;
			socklen_t size = sizeof(type);
			getsockopt(socket.get(), SOL_SOCKET, SO_TYPE, &type, &size);
			// a new process calls darlingserver: say who it is before it can
			if (type != SOCK_DGRAM || ask(dserver_sandbox_request_enter, tgid()) != 0) {
				fail(EPERM);
			}
			checked(connect(socket.get(), reinterpret_cast<struct sockaddr*>(&address), length));
			return;
		}
		Object object = checkUnix("network-outbound", local, length);
		struct sockaddr_un held {};
		held.sun_family = AF_UNIX;
		snprintf(held.sun_path, sizeof(held.sun_path), "%s", object.fd.link().c_str());
		checked(interruptible([&] { return connect(socket.get(), reinterpret_cast<struct sockaddr*>(&held), sizeof(held)); }));
		return;
	}
	if (length >= sizeof(sa_family_t) && address.ss_family != AF_UNSPEC) {
		checkNetwork("network-outbound", socket.get(), &address, nullptr);
	}
	checked(interruptible([&] { return connect(socket.get(), reinterpret_cast<struct sockaddr*>(&address), length); }));
}

void Request::checkDatagramServer(const struct sockaddr_storage& address) {
	SandboxPolicy::Subject subject;
	subject.setNumber(dserver_sandbox_key_socket_domain, address.ss_family == AF_INET ? 2 : 30);
	subject.setNumber(dserver_sandbox_key_socket_type, SOCK_DGRAM);
	subject.setNumber(dserver_sandbox_key_socket_protocol, IPPROTO_UDP);
	subject.local = addressOf(address, IPPROTO_UDP);
	enforce(policy->check("network-inbound", subject), "network-inbound", "local port " + std::to_string(subject.local->port));
}

void Request::bindSocket() {
	struct sockaddr_storage address = readAddress(args[1], socklen_t(args[2]));
	const socklen_t length = socklen_t(args[2]);
	FD socket = descriptor(int(args[0]));

	if (address.ss_family == AF_UNIX) {
		if (length > sizeof(sa_family_t)) {
			Object object = checkUnix("network-bind", reinterpret_cast<const struct sockaddr_un&>(address), length);
			requireMake(object, S_IFSOCK);
			takeUmask();
			// The name is what getsockname() reports, so the caller's own is used, from its folder
			// if it is relative. If something else was put on the way since, it is taken back.
			struct sockaddr_un& local = reinterpret_cast<struct sockaddr_un&>(address);
			if (local.sun_path[0] != '/') {
				checked(fchdir(base(AT_FDCWD).get()));
			}
			const int result = bind(socket.get(), reinterpret_cast<struct sockaddr*>(&address), length);
			const int error = errno;
			checked(chdir("/"));
			errno = error;
			checked(result);
			struct stat st;
			if (fstatat(object.parent.get(), object.name.c_str(), &st, AT_SYMLINK_NOFOLLOW) != 0 || !S_ISSOCK(st.st_mode)) {
				unlink(local.sun_path);
				fail(EPERM);
			}
			return;
		}
	} else if (address.ss_family != AF_NETLINK) {
		checkNetwork("network-bind", socket.get(), nullptr, &address);
		int type = 0;
		socklen_t size = sizeof(type);
		getsockopt(socket.get(), SOL_SOCKET, SO_TYPE, &type, &size);
		const auto port = address.ss_family == AF_INET6 ? reinterpret_cast<const struct sockaddr_in6&>(address).sin6_port : reinterpret_cast<const struct sockaddr_in&>(address).sin_port;
		if (type == SOCK_DGRAM && port != 0) {
			// a server that waits for datagrams: nothing else asks whether it may
			checkDatagramServer(address);
		}
	}
	checked(bind(socket.get(), reinterpret_cast<struct sockaddr*>(&address), length));
}

void Request::listenSocket() {
	FD socket = descriptor(int(args[0]));
	int domain = 0;
	socklen_t size = sizeof(domain);
	getsockopt(socket.get(), SOL_SOCKET, SO_DOMAIN, &domain, &size);
	if (domain == AF_UNIX) {
		SandboxPolicy::Subject subject;
		struct sockaddr_un address {};
		size = sizeof(address);
		getsockname(socket.get(), reinterpret_cast<struct sockaddr*>(&address), &size);
		if (address.sun_path[0] != '\0') {
			// binding it was allowed; the name of the listening end is its local one
			subject = subjectOf(guestPath(address.sun_path), 1u << dserver_sandbox_vnode_socket);
		}
		subject.local = unixAddress();
		subject.setNumber(dserver_sandbox_key_socket_domain, 1);
		enforce(checkServer("network-inbound", subject, true), "network-inbound", "unix socket");
	} else {
		checkNetwork("network-inbound", socket.get(), nullptr, nullptr);
	}
	checked(listen(socket.get(), int(args[1])));
}

void Request::acceptConnection() {
	FD socket = descriptor(int(args[0]));
	struct sockaddr_storage peer;
	socklen_t length;

	for (;;) {
		length = sizeof(peer);
		peer = {};
		FD connection(int(checked(interruptible([&] { return accept4(socket.get(), reinterpret_cast<struct sockaddr*>(&peer), &length, SOCK_CLOEXEC); }))));
		if (peer.ss_family == AF_INET || peer.ss_family == AF_INET6) {
			try {
				checkNetwork("network-inbound", connection.get(), &peer, nullptr);
			} catch (const Failure&) {
				continue; // hung up on; it was never there for the caller
			}
		}
		const int flags = number == SYS_accept4 ? int(args[3]) : 0;
		if (flags & ~(SOCK_CLOEXEC | SOCK_NONBLOCK)) {
			fail(EINVAL);
		}
		if (flags & SOCK_NONBLOCK) {
			checked(fcntl(connection.get(), F_SETFL, fcntl(connection.get(), F_GETFL) | O_NONBLOCK));
		}
		if (args[1] != 0) {
			socklen_t room;
			readMemory(args[2], &room, sizeof(room));
			writeMemory(args[1], &peer, std::min(room, length));
			writeMemory(args[2], &length, sizeof(length));
		}
		giveDescriptor(std::move(connection), flags & SOCK_CLOEXEC);
		return;
	}
}

void Request::sendAddressed() {
	struct sockaddr_storage address = readAddress(args[4], socklen_t(args[5]));
	socklen_t length = socklen_t(args[5]);
	FD socket = descriptor(int(args[0]));
	Object object;
	if (address.ss_family == AF_UNIX && prefix + "/.darlingserver.sock" == std::string(reinterpret_cast<const struct sockaddr_un&>(address).sun_path)) {
		// a call to darlingserver, which names it although the socket is connected
		std::vector<char> call(std::min<size_t>(args[2], 1 << 20));
		if (!call.empty()) {
			readMemory(args[1], call.data(), call.size());
		}
		forward(socket, call, {});
		return;
	}
	if (address.ss_family == AF_UNIX) {
		object = checkUnix("network-outbound", reinterpret_cast<const struct sockaddr_un&>(address), length);
		struct sockaddr_un& held = reinterpret_cast<struct sockaddr_un&>(address);
		snprintf(held.sun_path, sizeof(held.sun_path), "%s", object.fd.link().c_str());
		length = sizeof(held);
	} else {
		checkNetwork("network-outbound", socket.get(), &address, nullptr);
	}
	// (a datagram; a stream takes part of it, which send() may do)
	std::vector<char> data(std::min<size_t>(args[2], 1 << 20));
	if (!data.empty()) {
		readMemory(args[1], data.data(), data.size());
	}
	value = checked(interruptible([&] {
		return sendto(socket.get(), data.data(), data.size(), int(args[3]) | MSG_NOSIGNAL, reinterpret_cast<struct sockaddr*>(&address), length);
	}));
}

void Request::forward(const FD& socket, const std::vector<char>& data, const std::vector<FD>& descriptors) {
	dserver_sandbox_request_t request {};
	request.type = dserver_sandbox_request_forward;
	request.pid = tgid();
	request.uid = getuid();
	request.gid = getgid();
	socklen_t size = sizeof(request.address);
	checked(getsockname(socket.get(), reinterpret_cast<struct sockaddr*>(&request.address), &size));
	request.address_length = size;

	struct iovec parts[2] = { { &request, sizeof(request) }, { const_cast<char*>(data.data()), data.size() } };
	struct msghdr message {};
	message.msg_iov = parts;
	message.msg_iovlen = 2;
	std::vector<char> control(CMSG_SPACE(descriptors.size() * sizeof(int)));
	if (!descriptors.empty()) {
		message.msg_control = control.data();
		message.msg_controllen = control.size();
		struct cmsghdr* header = CMSG_FIRSTHDR(&message);
		header->cmsg_level = SOL_SOCKET;
		header->cmsg_type = SCM_RIGHTS;
		header->cmsg_len = CMSG_LEN(descriptors.size() * sizeof(int));
		for (size_t i = 0; i < descriptors.size(); ++i) {
			const int fd = descriptors[i].get();
			memcpy(CMSG_DATA(header) + i * sizeof(int), &fd, sizeof(fd));
		}
	}
	std::lock_guard lock(channelLock);
	checked(sendmsg(channel, &message, MSG_NOSIGNAL));
	value = int64_t(data.size());
}

void Request::sendMessage() {
	struct msghdr message;
	readMemory(args[1], &message, sizeof(message));
	FD socket = descriptor(int(args[0]));

	if (message.msg_iovlen > IOV_MAX) {
		fail(EMSGSIZE);
	}
	std::vector<struct iovec> parts(message.msg_iovlen);
	if (!parts.empty()) {
		readMemory(reinterpret_cast<uint64_t>(message.msg_iov), parts.data(), parts.size() * sizeof(parts[0]));
	}
	std::vector<char> data;
	for (const auto& part: parts) {
		const size_t at = data.size(), size = std::min<size_t>(part.iov_len, (4u << 20) - at);
		data.resize(at + size);
		if (size > 0) {
			readMemory(reinterpret_cast<uint64_t>(part.iov_base), data.data() + at, size);
		}
	}

	// ancillary data, with the caller's descriptors turned into the broker's
	if (message.msg_controllen > 65536) {
		fail(EINVAL);
	}
	std::vector<char> control(message.msg_controllen);
	std::vector<FD> descriptors;
	if (!control.empty()) {
		readMemory(reinterpret_cast<uint64_t>(message.msg_control), control.data(), control.size());
	}
	struct msghdr copy {};
	copy.msg_control = control.empty() ? nullptr : control.data();
	copy.msg_controllen = control.size();
	for (struct cmsghdr* header = CMSG_FIRSTHDR(&copy); header; header = CMSG_NXTHDR(&copy, header)) {
		if (header->cmsg_level != SOL_SOCKET) {
			continue;
		}
		if (header->cmsg_type != SCM_RIGHTS || header->cmsg_len < CMSG_LEN(0) ||
			reinterpret_cast<char*>(header) + header->cmsg_len > control.data() + control.size()) {
			fail(EPERM); // credentials would be the broker's
		}
		for (size_t at = 0; at + sizeof(int) <= header->cmsg_len - CMSG_LEN(0); at += sizeof(int)) {
			int fd;
			memcpy(&fd, CMSG_DATA(header) + at, sizeof(fd));
			descriptors.push_back(descriptor(fd));
			fd = descriptors.back().get();
			memcpy(CMSG_DATA(header) + at, &fd, sizeof(fd));
		}
	}

	struct sockaddr_storage address {};
	socklen_t length = 0;
	Object object;
	int domain = 0;
	socklen_t size = sizeof(domain);
	getsockopt(socket.get(), SOL_SOCKET, SO_DOMAIN, &domain, &size);
	const bool named = message.msg_name != nullptr && message.msg_namelen > 0;
	if (named) {
		address = readAddress(reinterpret_cast<uint64_t>(message.msg_name), message.msg_namelen);
		length = message.msg_namelen;
	}
	if (domain == AF_UNIX) {
		struct sockaddr_un peer {};
		size = sizeof(peer);
		static const std::string server = prefix + "/.darlingserver.sock";
		if (getpeername(socket.get(), reinterpret_cast<struct sockaddr*>(&peer), &size) == 0 && server == peer.sun_path &&
			(!named || server == reinterpret_cast<struct sockaddr_un&>(address).sun_path)) {
			forward(socket, data, descriptors);
			return;
		}
	}
	if (named) {
		if (address.ss_family == AF_UNIX) {
			object = checkUnix("network-outbound", reinterpret_cast<const struct sockaddr_un&>(address), length);
			struct sockaddr_un& held = reinterpret_cast<struct sockaddr_un&>(address);
			snprintf(held.sun_path, sizeof(held.sun_path), "%s", object.fd.link().c_str());
			length = sizeof(held);
		} else if (address.ss_family != AF_NETLINK) {
			checkNetwork("network-outbound", socket.get(), &address, nullptr);
		}
		copy.msg_name = &address;
		copy.msg_namelen = length;
	}
	struct iovec whole { data.data(), data.size() };
	copy.msg_iov = &whole;
	copy.msg_iovlen = 1;
	value = checked(interruptible([&] { return sendmsg(socket.get(), &copy, int(args[2]) | MSG_NOSIGNAL); }));
}

void Request::run() {
	try {
		if (privileged) {
			takeCredentials();
		}
		switch (number) {
			case SYS_openat:
				openFile(int(args[0]), args[1], uint32_t(args[2]), mode_t(args[3]), 0);
				break;
			case SYS_openat2: {
				struct open_how how {};
				if (args[3] < sizeof(how)) {
					fail(EINVAL);
				}
				readMemory(args[2], &how, sizeof(how));
				if (how.resolve != 0 && !(how.flags & O_PATH)) {
					// callers have a way without it
					fail(ENOSYS);
				}
				openFile(int(args[0]), args[1], how.flags, mode_t(how.mode), how.resolve);
				break;
			}
			case SYS_newfstatat:
				statFile(int(args[0]), args[1], args[2], int(args[3]));
				break;
			case SYS_statx:
				statxFile();
				break;
			case SYS_statfs: {
				Object object = resolve(AT_FDCWD, readString(args[0]), Follow);
				struct statfs result;
				if (!S_ISDIR(object.st.st_mode)) {
					requireStat(object);
				}
				checked(fstatfs(object.fd.get(), &result));
				writeMemory(args[1], &result, sizeof(result));
				break;
			}
			case SYS_readlinkat:
				readLink();
				break;
			case SYS_faccessat:
				accessFile(int(args[0]), args[1], int(args[2]), 0);
				break;
			case SYS_faccessat2:
				accessFile(int(args[0]), args[1], int(args[2]), int(args[3]));
				break;
			case SYS_mkdirat:
			case SYS_symlinkat:
			case SYS_mknodat:
				makeEntry();
				break;
			case SYS_unlinkat:
				removeEntry(int(args[0]), args[1], int(args[2]));
				break;
#ifdef SYS_renameat
			case SYS_renameat:
				renameEntry(int(args[0]), args[1], int(args[2]), args[3], 0);
				break;
#endif
			case SYS_renameat2:
				renameEntry(int(args[0]), args[1], int(args[2]), args[3], unsigned(args[4]));
				break;
			case SYS_linkat:
				linkEntry(int(args[0]), args[1], int(args[2]), args[3], int(args[4]));
				break;
			case SYS_truncate:
				truncateFile();
				break;
			case SYS_fchmod:
				changeMode(ofDescriptor(int(args[0])), mode_t(args[1]));
				break;
			case SYS_fchmodat:
				changeMode(ofArguments(int(args[0]), args[1], 0), mode_t(args[2]));
				break;
			case SYS_fchmodat2:
				changeMode(ofArguments(int(args[0]), args[1], int(args[3])), mode_t(args[2]));
				break;
			case SYS_fchown:
				changeOwner(ofDescriptor(int(args[0])), uid_t(args[1]), gid_t(args[2]));
				break;
			case SYS_fchownat:
				changeOwner(ofArguments(int(args[0]), args[1], int(args[4])), uid_t(args[2]), gid_t(args[3]));
				break;
			case SYS_utimensat:
				changeTimes();
				break;
			case SYS_getxattr:
			case SYS_lgetxattr:
			case SYS_listxattr:
			case SYS_llistxattr:
			case SYS_setxattr:
			case SYS_lsetxattr:
			case SYS_fsetxattr:
			case SYS_removexattr:
			case SYS_lremovexattr:
			case SYS_fremovexattr:
				attributes();
				break;
			case SYS_inotify_add_watch:
				watchFile();
				break;
			case SYS_ioctl:
				controlDevice();
				break;
			case SYS_execve:
				execute();
				break;
			case SYS_kill:
			case SYS_tkill:
			case SYS_tgkill:
			case SYS_rt_sigqueueinfo:
			case SYS_rt_tgsigqueueinfo:
				signalProcess();
				break;
			case SYS_prlimit64:
			case SYS_sched_setaffinity:
			case SYS_sched_setscheduler:
			case SYS_sched_setparam:
			case SYS_sched_setattr:
				changeProcess(pid_t(args[0]));
				break;
			case SYS_setpriority:
			case SYS_ioprio_set:
				changeProcess(pid_t(args[1]));
				break;
			case SYS_connect:
				connectSocket();
				break;
			case SYS_bind:
				bindSocket();
				break;
			case SYS_listen:
				listenSocket();
				break;
			case SYS_accept:
			case SYS_accept4:
				acceptConnection();
				break;
			case SYS_sendto:
				sendAddressed();
				break;
			case SYS_sendmsg:
				sendMessage();
				break;
#if __x86_64__
			case SYS_open:
				openFile(AT_FDCWD, args[0], uint32_t(args[1]), mode_t(args[2]), 0);
				break;
			case SYS_stat:
				statFile(AT_FDCWD, args[0], args[1], 0);
				break;
			case SYS_lstat:
				statFile(AT_FDCWD, args[0], args[1], AT_SYMLINK_NOFOLLOW);
				break;
			case SYS_access:
				accessFile(AT_FDCWD, args[0], int(args[1]), 0);
				break;
			case SYS_unlink:
				removeEntry(AT_FDCWD, args[0], 0);
				break;
			case SYS_rmdir:
				removeEntry(AT_FDCWD, args[0], AT_REMOVEDIR);
				break;
			case SYS_rename:
				renameEntry(AT_FDCWD, args[0], AT_FDCWD, args[1], 0);
				break;
			case SYS_link:
				linkEntry(AT_FDCWD, args[0], AT_FDCWD, args[1], 0);
				break;
			case SYS_chmod:
				changeMode(ofArguments(AT_FDCWD, args[0], 0), mode_t(args[1]));
				break;
			case SYS_chown:
				changeOwner(ofArguments(AT_FDCWD, args[0], 0), uid_t(args[1]), gid_t(args[2]));
				break;
			case SYS_lchown:
				changeOwner(ofArguments(AT_FDCWD, args[0], AT_SYMLINK_NOFOLLOW), uid_t(args[1]), gid_t(args[2]));
				break;
#endif
			default:
				fail(ENOSYS);
		}
		if (answered) {
			return;
		}
	} catch (const Failure& failure) {
		value = -failure.error;
	} catch (const std::exception& error) {
		log("%d: call %ld: %s", tid, number, error.what());
		value = -ENOMEM;
	}
	if (verbose && value < 0 && value != -ENOENT) {
		log("%d: call %ld: %s", tid, number, strerror(int(-value)));
	}
	struct seccomp_notif_resp response {};
	response.id = call->id;
	response.val = value < 0 ? 0 : value;
	response.error = value < 0 ? int32_t(value) : 0;
	ioctl(listener, SECCOMP_IOCTL_NOTIF_SEND, &response);
}

void serve() {
	// a working directory and a umask of its own
	unshare(CLONE_FS);
	if (chdir("/") != 0) {
		_exit(1);
	}
	auto* notification = static_cast<struct seccomp_notif*>(calloc(1, std::max<size_t>(sizes.seccomp_notif, sizeof(struct seccomp_notif))));

	++idle;
	for (;;) {
		{
			std::lock_guard lock(receiveLock);
			struct pollfd event { listener, POLLIN, 0 };
			const int ready = poll(&event, 1, -1);
			if (ready < 0) {
				continue;
			}
			if (!(event.revents & POLLIN)) {
				// the last member is gone
				_exit(0);
			}
			memset(notification, 0, sizes.seccomp_notif);
			if (ioctl(listener, SECCOMP_IOCTL_NOTIF_RECV, notification) != 0) {
				continue; // a member that died while it waited
			}
		}
		// a call may wait for what another one does
		if (--idle == 0 && threads < 512) {
			++threads;
			try {
				std::thread(serve).detach();
			} catch (const std::system_error&) {
				--threads;
			}
		}
		static std::once_flag found;
		std::call_once(found, findMembers, pid_t(notification->pid));
		Request(notification).run();
		++idle;
	}
}

void findLinkedFolders() {
	DIR* folder = opendir(prefix.c_str());
	if (!folder) {
		return;
	}
	while (struct dirent* entry = readdir(folder)) {
		char target[PATH_MAX];
		const ssize_t length = readlinkat(dirfd(folder), entry->d_name, target, sizeof(target));
		if (length > 0 && std::string(target, length) == std::string("/Volumes/SystemRoot/") + entry->d_name) {
			linkedFolders.insert(entry->d_name);
		}
	}
	closedir(folder);
}

}

// darling-sandbox-broker LISTENER POLICY CHANNEL PREFIX LOADER
int main(int argc, char** argv) {
	if (argc != 6) {
		fprintf(stderr, "darling-sandbox-broker is started by darlingserver\n");
		return 2;
	}
	listener = atoi(argv[1]);
	const int profile = atoi(argv[2]);
	channel = atoi(argv[3]);
	prefix = argv[4];
	loader = argv[5];
	static const std::string loaderInImage = "/usr/libexec/darling/mldr";
	if (loader.size() > loaderInImage.size() && loader.compare(loader.size() - loaderInImage.size(), loaderInImage.size(), loaderInImage) == 0) {
		image = loader.substr(0, loader.size() - loaderInImage.size());
	}
	self = getpid();
	privileged = geteuid() == 0;
	// Denials go to darlingserver's log for whoever creates this file in the prefix; macOS has them in the system log.
	verbose = getenv("DARLING_SANDBOX_LOG") != nullptr || access((prefix + "/.sandbox-log").c_str(), F_OK) == 0;

	prctl(PR_SET_NAME, "sandbox-broker");
	setsid();
	signal(SIGPIPE, SIG_IGN);
	struct sigaction wake {};
	wake.sa_handler = [](int) {};
	sigaction(SIGUSR2, &wake, nullptr);

	try {
		std::vector<char> data(size_t(lseek(profile, 0, SEEK_END)));
		if (pread(profile, data.data(), data.size(), 0) != ssize_t(data.size())) {
			return 1;
		}
		policy = std::make_unique<SandboxPolicy>(data);
	} catch (const std::exception& error) {
		fprintf(stderr, "darling-sandbox-broker: %s\n", error.what());
		return 1;
	}
	close(profile);
	findLinkedFolders();
	isWayIn({});
	struct rlimit files;
	if (getrlimit(RLIMIT_NOFILE, &files) == 0) {
		files.rlim_cur = files.rlim_max;
		setrlimit(RLIMIT_NOFILE, &files);
	}
	if (syscall(SYS_seccomp, SECCOMP_GET_NOTIF_SIZES, 0, &sizes) != 0) {
		return 1;
	}
	ioctl(listener, SECCOMP_IOCTL_NOTIF_SET_FLAGS, SECCOMP_USER_NOTIF_FD_SYNC_WAKE_UP);

	threads = 1;
	serve();
}
