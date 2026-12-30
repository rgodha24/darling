#include <darling/emulation/xnu_syscall/bsd/helper/misc/sysctl_pcblist.h>

#define PRIVATE 1

#include <sys/types.h>
#include <sys/errno.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/mman.h>
#include <sys/socketvar.h>
#include <sys/unpcb.h>
#include <netinet/in.h>
#include <netinet/in_pcb.h>
#include <netinet/tcp_fsm.h>
#include <netinet/tcp_var.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/common/guarded/table.h>
#include <darling/emulation/common/linux_abi.h>
#include <darling/emulation/common/simple.h>
#include <darling/emulation/conversion/dirent/getdirentries.h>
#include <darling/emulation/conversion/duct_errno.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/conversion/fcntl/open.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/linux_premigration/vchroot_expand.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/readline.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/sysctl_proc.h>
#include <darling/emulation/xnu_syscall/bsd/helper/network/duct.h>
#include <darling/emulation/xnu_syscall/bsd/impl/dirent/getdirentries.h>
#include <darling/emulation/xnu_syscall/bsd/impl/fcntl/open.h>
#include <darling/emulation/xnu_syscall/bsd/impl/mman/mman.h>
#include <darling/emulation/xnu_syscall/bsd/impl/unistd/close.h>
#include <darling/emulation/xnu_syscall/bsd/impl/unistd/getpid.h>

extern void* memset(void* destination, int value, size_t length);
extern void* memcpy(void* destination, const void* source, size_t n);
extern int memcmp(const void* a, const void* b, size_t n);
extern int strcmp(const char* a, const char* b);
extern int strncmp(const char* a, const char* b, size_t n);
extern size_t strlen(const char* s);
extern size_t strlcpy(char* destination, const char* source, size_t size);

#ifndef DT_DIR
#define DT_DIR 4
#endif

_Static_assert(sizeof(struct xinpgen) == 24, "xinpgen ABI");
_Static_assert(sizeof(struct xunpgen) == 24, "xunpgen ABI");
_Static_assert(sizeof(struct xinpcb_n) == 104, "xinpcb_n ABI");
_Static_assert(sizeof(struct xsocket_n) == 104, "xsocket_n ABI");
_Static_assert(sizeof(struct xsockbuf_n) == 32, "xsockbuf_n ABI");
_Static_assert(sizeof(struct xsockstat_n) == 136, "xsockstat_n ABI");
_Static_assert(sizeof(struct xtcpcb_n) == 204, "xtcpcb_n ABI");
_Static_assert(sizeof(struct xinpcb64) == 260, "xinpcb64 ABI");
_Static_assert(sizeof(struct xsocket64) == 108, "xsocket64 ABI");
_Static_assert(sizeof(struct xtcpcb64) == 472, "xtcpcb64 ABI");
_Static_assert(sizeof(struct xinpcb) == 320, "xinpcb ABI");
_Static_assert(sizeof(struct xsocket) == 100, "xsocket ABI");
_Static_assert(sizeof(struct xtcpcb) == 524, "xtcpcb ABI");
_Static_assert(sizeof(struct xunpcb_n) == 588, "xunpcb_n ABI");
_Static_assert(sizeof(struct xunpcb64) == 724, "xunpcb64 ABI");
_Static_assert(sizeof(struct xunpcb) == 684, "xunpcb ABI");

#define PCBLIST_ROUNDUP64(value) (((size_t)(value) + 7) & ~(size_t)7)
#define PCBLIST_NEXT(pointer) ((void*)((char*)(pointer) + PCBLIST_ROUNDUP64(sizeof(*(pointer)))))

enum pcblist_form {
	PCBLIST_INET_N,
	PCBLIST_INET_64,
	PCBLIST_INET_32,
	PCBLIST_UNIX_N,
	PCBLIST_UNIX_64,
	PCBLIST_UNIX_32,
};

struct pcblist_request {
	int is_unix;
	int protocol;
	int unix_type;
	enum pcblist_form form;
};

struct pcblist_entry {
	int family;
	int protocol;
	int unix_type;
	int state;
	int v6only;
	int mapped4;
	uint16_t lport;
	uint16_t fport;
	uint8_t laddr[16];
	uint8_t faddr[16];
	uint64_t inode;
	uint64_t rx_queue;
	uint64_t tx_queue;
	int32_t uid;
	int32_t pid;
	char path[104];
};

struct socket_owner {
	uint64_t inode;
	int32_t uid;
	int32_t pid;
};

static void* pcblist_alloc(size_t size) {
	void* p = sys_mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
	if ((uintptr_t)p > (uintptr_t)-4096)
		return NULL;
	return p;
}

static void pcblist_free(void* p, size_t size) {
	if (p != NULL)
		sys_munmap(p, size);
}

static int add_socket_owner(struct socket_owner** owners, size_t* count, size_t* capacity,
		uint64_t inode, int32_t uid, int32_t pid) {
	if (*count == *capacity) {
		size_t new_capacity = *capacity ? *capacity * 2 : 64;
		struct socket_owner* next = pcblist_alloc(new_capacity * sizeof(*next));
		if (next == NULL)
			return -ENOMEM;
		if (*owners != NULL) {
			memcpy(next, *owners, *count * sizeof(*next));
			pcblist_free(*owners, *capacity * sizeof(*next));
		}
		*owners = next;
		*capacity = new_capacity;
	}
	(*owners)[*count].inode = inode;
	(*owners)[*count].uid = uid;
	(*owners)[*count].pid = pid;
	(*count)++;
	return 0;
}

static const struct socket_owner* find_socket_owner(const struct socket_owner* owners, size_t count, uint64_t inode) {
	for (size_t i = 0; i < count; i++) {
		if (owners[i].inode == inode)
			return &owners[i];
	}
	return NULL;
}

// The descriptors Darling itself keeps open in a guest process are not the program's; proc_info's
// descriptor list hides the same ones for the calling process.
static int scan_socket_owners(struct socket_owner** out, size_t* out_count, size_t* out_capacity) {
	struct socket_owner* owners = NULL;
	size_t count = 0, capacity = 0;
	int status = 0;
	int32_t self = (int32_t)sys_getpid();
	int fd = sys_open_nocancel("/proc", BSD_O_RDONLY | BSD_O_DIRECTORY, 0);
	if (fd < 0)
		return fd;
	char dirents[4096];
	long base = 0;
	int bytes;
	while (!status && (bytes = sys_getdirentries(fd, dirents, sizeof(dirents), &base)) > 0) {
		for (int pos = 0; pos < bytes && !status;) {
			struct bsd_dirent* dent = (struct bsd_dirent*)(dirents + pos);
			if (dent->d_reclen == 0)
				break;
			pos += dent->d_reclen;
			if (dent->d_type != DT_DIR || dent->d_name[0] < '0' || dent->d_name[0] > '9')
				continue;
			int32_t pid = (int32_t)__simple_atoi(dent->d_name, NULL);
			int32_t uid = 0, gid = 0;
			darling_process_uidgid(pid, &uid, &gid);
			char path[64];
			__simple_sprintf(path, "/proc/%d/fd", pid);
			int dfd = sys_open_nocancel(path, BSD_O_RDONLY | BSD_O_DIRECTORY, 0);
			if (dfd < 0)
				continue;
			char fddirents[4096];
			long fd_base = 0;
			int fd_bytes;
			while (!status && (fd_bytes = sys_getdirentries(dfd, fddirents, sizeof(fddirents), &fd_base)) > 0) {
				for (int fd_pos = 0; fd_pos < fd_bytes && !status;) {
					struct bsd_dirent* fdent = (struct bsd_dirent*)(fddirents + fd_pos);
					if (fdent->d_reclen == 0)
						break;
					fd_pos += fdent->d_reclen;
					if (fdent->d_name[0] < '0' || fdent->d_name[0] > '9')
						continue;
					int descriptor = (int)__simple_atoi(fdent->d_name, NULL);
					if (pid == self && (descriptor == dfd || guard_table_check(descriptor, guard_flag_prevent_close)
							|| vchroot_is_prefix_fd(descriptor)))
						continue;
					char target[128];
					long length = LINUX_SYSCALL(__NR_readlinkat, dfd, fdent->d_name, target, sizeof(target) - 1);
					if (length <= 0)
						continue;
					target[length] = '\0';
					if (strncmp(target, "socket:[", 8) != 0)
						continue;
					uint64_t inode = __simple_atoi(target + 8, NULL);
					if (inode != 0 && find_socket_owner(owners, count, inode) == NULL)
						status = add_socket_owner(&owners, &count, &capacity, inode, uid, pid);
				}
			}
			close_internal(dfd);
		}
	}
	close_internal(fd);
	if (status) {
		pcblist_free(owners, capacity * sizeof(*owners));
		return status;
	}
	*out = owners;
	*out_count = count;
	*out_capacity = capacity;
	return 0;
}

static int add_pcblist_entry(struct pcblist_entry** entries, size_t* count, size_t* capacity,
		const struct pcblist_entry* entry) {
	if (*count == *capacity) {
		size_t new_capacity = *capacity ? *capacity * 2 : 32;
		struct pcblist_entry* next = pcblist_alloc(new_capacity * sizeof(*next));
		if (next == NULL)
			return -ENOMEM;
		if (*entries != NULL) {
			memcpy(next, *entries, *count * sizeof(*next));
			pcblist_free(*entries, *capacity * sizeof(*next));
		}
		*entries = next;
		*capacity = new_capacity;
	}
	(*entries)[(*count)++] = *entry;
	return 0;
}

// Linux sock_diag UAPI structures, <linux/sock_diag.h>, <linux/inet_diag.h>, <linux/netlink.h>.
enum {
	LINUX_AF_NETLINK = 16,
	LINUX_AF_INET = 2,
	LINUX_AF_INET6 = 10,
	LINUX_SOCK_RAW = 3,
	LINUX_NETLINK_SOCK_DIAG = 4,
	LINUX_MSG_TRUNC = 0x20,
	LINUX_NLMSG_ERROR = 2,
	LINUX_NLMSG_DONE = 3,
	LINUX_NLM_F_REQUEST = 0x1,
	LINUX_NLM_F_DUMP = 0x300,
	LINUX_SOCK_DIAG_BY_FAMILY = 20,
	LINUX_INET_DIAG_SKV6ONLY = 11,
};

LINUX_ABI_BEGIN
struct linux_diag_sockid {
	uint16_t idiag_sport;
	uint16_t idiag_dport;
	uint32_t idiag_src[4];
	uint32_t idiag_dst[4];
	uint32_t idiag_if;
	uint32_t idiag_cookie[2];
};

struct linux_inet_diag_req_v2 {
	uint8_t sdiag_family;
	uint8_t sdiag_protocol;
	uint8_t idiag_ext;
	uint8_t pad;
	uint32_t idiag_states;
	struct linux_diag_sockid id;
};

struct linux_inet_diag_msg {
	uint8_t idiag_family;
	uint8_t idiag_state;
	uint8_t idiag_timer;
	uint8_t idiag_retrans;
	struct linux_diag_sockid id;
	uint32_t idiag_expires;
	uint32_t idiag_rqueue;
	uint32_t idiag_wqueue;
	uint32_t idiag_uid;
	uint32_t idiag_inode;
};

struct linux_nlmsghdr {
	uint32_t nlmsg_len;
	uint16_t nlmsg_type;
	uint16_t nlmsg_flags;
	uint32_t nlmsg_seq;
	uint32_t nlmsg_pid;
};

struct linux_rtattr {
	uint16_t rta_len;
	uint16_t rta_type;
};
LINUX_ABI_END

_Static_assert(sizeof(struct linux_diag_sockid) == 48, "linux_diag_sockid ABI");
_Static_assert(sizeof(struct linux_inet_diag_req_v2) == 56, "inet_diag_req_v2 ABI");
_Static_assert(sizeof(struct linux_inet_diag_msg) == 72, "inet_diag_msg ABI");
_Static_assert(sizeof(struct linux_nlmsghdr) == 16, "nlmsghdr ABI");

static size_t align4(size_t value) {
	return (value + 3) & ~(size_t)3;
}

static int address_is_v4mapped(const uint8_t address[16]) {
	static const uint8_t prefix[12] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff };
	return memcmp(address, prefix, sizeof(prefix)) == 0;
}

static int collect_sock_diag(int protocol, int linux_family, const struct socket_owner* owners,
		size_t owner_count, struct pcblist_entry** entries, size_t* count, size_t* capacity) {
	long ret = LINUX_SYSCALL(__NR_socket, LINUX_AF_NETLINK, LINUX_SOCK_RAW | LINUX_O_CLOEXEC, LINUX_NETLINK_SOCK_DIAG);
	if (ret < 0)
		return errno_linux_to_bsd(ret);
	int fd = (int)ret;
	int status = 0;
	size_t buffer_size = 65536;
	unsigned char* buffer = pcblist_alloc(buffer_size);
	if (buffer == NULL) {
		close_internal(fd);
		return -ENOMEM;
	}
	memset(buffer, 0, sizeof(struct linux_nlmsghdr) + sizeof(struct linux_inet_diag_req_v2));
	struct linux_nlmsghdr* nlh = (struct linux_nlmsghdr*)buffer;
	struct linux_inet_diag_req_v2* request = (struct linux_inet_diag_req_v2*)(buffer + sizeof(struct linux_nlmsghdr));
	nlh->nlmsg_len = (uint32_t)(sizeof(*nlh) + sizeof(*request));
	nlh->nlmsg_type = LINUX_SOCK_DIAG_BY_FAMILY;
	nlh->nlmsg_flags = LINUX_NLM_F_REQUEST | LINUX_NLM_F_DUMP;
	nlh->nlmsg_seq = 1;
	request->sdiag_family = (uint8_t)linux_family;
	request->sdiag_protocol = (uint8_t)protocol;
	request->idiag_states = ~0U;
	ret = LINUX_SYSCALL(__NR_sendto, fd, nlh, nlh->nlmsg_len, 0, NULL, 0);
	if (ret < 0) {
		status = errno_linux_to_bsd(ret);
		goto done;
	}
	for (;;) {
		do {
			ret = LINUX_SYSCALL(__NR_recvfrom, fd, buffer, buffer_size, LINUX_MSG_TRUNC, NULL, NULL);
		} while (ret == -LINUX_EINTR);
		if (ret < 0) {
			status = errno_linux_to_bsd(ret);
			break;
		}
		if (ret == 0)
			break;
		if ((size_t)ret > buffer_size) {
			status = -EOVERFLOW;
			break;
		}
		int done = 0;
		size_t bytes = (size_t)ret;
		for (size_t at = 0; at + sizeof(struct linux_nlmsghdr) <= bytes && !status;) {
			struct linux_nlmsghdr* header = (struct linux_nlmsghdr*)(buffer + at);
			if (header->nlmsg_len < sizeof(*header) || at + header->nlmsg_len > bytes) {
				status = -EIO;
				break;
			}
			if (header->nlmsg_type == LINUX_NLMSG_DONE) {
				done = 1;
				break;
			}
			if (header->nlmsg_type == LINUX_NLMSG_ERROR) {
				if (header->nlmsg_len >= sizeof(*header) + sizeof(int32_t)) {
					int32_t error;
					memcpy(&error, buffer + at + sizeof(*header), sizeof(error));
					if (error != 0) {
						status = errno_linux_to_bsd(error < 0 ? error : -error);
						break;
					}
				}
			} else if (header->nlmsg_type == LINUX_SOCK_DIAG_BY_FAMILY
					&& header->nlmsg_len >= sizeof(*header) + sizeof(struct linux_inet_diag_msg)) {
				const struct linux_inet_diag_msg* diag =
					(const struct linux_inet_diag_msg*)(buffer + at + sizeof(*header));
				int v6only = -1;
				size_t attr_offset = sizeof(*header) + sizeof(*diag);
				while (attr_offset + sizeof(struct linux_rtattr) <= header->nlmsg_len) {
					const struct linux_rtattr* attr =
						(const struct linux_rtattr*)(buffer + at + attr_offset);
					if (attr->rta_len < sizeof(*attr) || attr_offset + attr->rta_len > header->nlmsg_len)
						break;
					if (attr->rta_type == LINUX_INET_DIAG_SKV6ONLY && attr->rta_len >= sizeof(*attr) + 1) {
						v6only = *(const uint8_t*)(buffer + at + attr_offset + sizeof(*attr));
					}
					attr_offset += align4(attr->rta_len);
				}
				if (diag->idiag_inode != 0) {
					const struct socket_owner* owner = find_socket_owner(owners, owner_count, diag->idiag_inode);
					if (owner != NULL) {
						struct pcblist_entry entry;
						memset(&entry, 0, sizeof(entry));
						int is6 = linux_family == LINUX_AF_INET6;
						entry.family = is6 ? AF_INET6 : AF_INET;
						entry.protocol = protocol;
						entry.state = diag->idiag_state;
						entry.inode = diag->idiag_inode;
						entry.lport = diag->id.idiag_sport;
						entry.fport = diag->id.idiag_dport;
						entry.rx_queue = diag->idiag_rqueue;
						entry.tx_queue = diag->idiag_wqueue;
						entry.uid = owner->uid;
						entry.pid = owner->pid;
						entry.v6only = is6 ? v6only : -1;
						memcpy(entry.laddr, diag->id.idiag_src, is6 ? 16 : 4);
						memcpy(entry.faddr, diag->id.idiag_dst, is6 ? 16 : 4);
						if (is6 && (address_is_v4mapped(entry.laddr) || address_is_v4mapped(entry.faddr)))
							entry.mapped4 = 1;
						status = add_pcblist_entry(entries, count, capacity, &entry);
						if (status)
							break;
					}
				}
			}
			at += align4(header->nlmsg_len);
		}
		if (done || status)
			break;
	}
done:
	pcblist_free(buffer, buffer_size);
	close_internal(fd);
	return status;
}

static int collect_inet_sockets(const struct pcblist_request* request, const struct socket_owner* owners,
		size_t owner_count, struct pcblist_entry** entries, size_t* count, size_t* capacity) {
	int status = collect_sock_diag(request->protocol, LINUX_AF_INET, owners, owner_count, entries, count, capacity);
	if (status == 0)
		status = collect_sock_diag(request->protocol, LINUX_AF_INET6, owners, owner_count, entries, count, capacity);
	return status;
}

static int collect_unix_sockets(const struct pcblist_request* request, const struct socket_owner* owners,
		size_t owner_count, struct pcblist_entry** entries, size_t* count, size_t* capacity) {
	int fd = sys_open_nocancel("/proc/net/unix", BSD_O_RDONLY, 0);
	if (fd < 0)
		return fd == -ENOENT ? 0 : fd;
	struct rdline_buffer line_buffer;
	_readline_init(&line_buffer);
	const char* line;
	int status = 0;
	while (!status && (line = _readline(fd, &line_buffer)) != NULL) {
		const char* cursor = line;
		char tokens[7][128];
		int token_count = 0;
		while (token_count < 7) {
			while (*cursor == ' ' || *cursor == '\t')
				cursor++;
			if (!*cursor || *cursor == '\n' || *cursor == '\r')
				break;
			size_t length = 0;
			while (*cursor && *cursor != ' ' && *cursor != '\t' && *cursor != '\n' && *cursor != '\r') {
				if (length + 1 < sizeof(tokens[token_count]))
					tokens[token_count][length++] = *cursor;
				cursor++;
			}
			tokens[token_count][length] = '\0';
			token_count++;
		}
		if (token_count < 7)
			continue;
		const char* cursor_hex = tokens[4];
		unsigned int type = 0;
		int valid = 1;
		for (; *cursor_hex; cursor_hex++) {
			int digit = (*cursor_hex >= '0' && *cursor_hex <= '9') ? *cursor_hex - '0'
				: (*cursor_hex >= 'a' && *cursor_hex <= 'f') ? *cursor_hex - 'a' + 10
				: (*cursor_hex >= 'A' && *cursor_hex <= 'F') ? *cursor_hex - 'A' + 10 : -1;
			if (digit < 0) { valid = 0; break; }
			type = (type << 4) | (unsigned int)digit;
		}
		if (!valid || (int)type != request->unix_type)
			continue;
		uint64_t inode = __simple_atoi(tokens[6], NULL);
		if (inode == 0)
			continue;
		const struct socket_owner* owner = find_socket_owner(owners, owner_count, inode);
		if (owner == NULL)
			continue;
		struct pcblist_entry entry;
		memset(&entry, 0, sizeof(entry));
		entry.family = AF_UNIX;
		entry.unix_type = request->unix_type;
		entry.inode = inode;
		entry.uid = owner->uid;
		entry.pid = owner->pid;
		while (*cursor == ' ' || *cursor == '\t')
			cursor++;
		char raw_path[256];
		size_t path_length = 0;
		while (*cursor && *cursor != '\n' && *cursor != '\r' && path_length + 1 < sizeof(raw_path))
			raw_path[path_length++] = *cursor++;
		raw_path[path_length] = '\0';
		if (raw_path[0] != '@')
			sockaddr_fixup_decode_local_name(entry.path, raw_path);
		else
			strlcpy(entry.path, raw_path, sizeof(entry.path));
		status = add_pcblist_entry(entries, count, capacity, &entry);
	}
	close_internal(fd);
	return status;
}

static int tcp_state_from_linux(int state) {
	switch (state) {
		case 1: return TCPS_ESTABLISHED;
		case 2: return TCPS_SYN_SENT;
		case 3: return TCPS_SYN_RECEIVED;
		case 4: return TCPS_FIN_WAIT_1;
		case 5: return TCPS_FIN_WAIT_2;
		case 6: return TCPS_TIME_WAIT;
		case 7: return TCPS_CLOSED;
		case 8: return TCPS_CLOSE_WAIT;
		case 9: return TCPS_LAST_ACK;
		case 10: return TCPS_LISTEN;
		case 11: return TCPS_CLOSING;
		default: return TCPS_CLOSED;
	}
}

static void fill_inpcb_addresses(const struct pcblist_entry* entry, u_char* vflag,
		struct in_addr_4in6* foreign_v4, struct in6_addr* foreign_v6,
		struct in_addr_4in6* local_v4, struct in6_addr* local_v6) {
	if (entry->family == AF_INET) {
		*vflag = INP_IPV4;
		memcpy(&foreign_v4->ia46_addr4, entry->faddr, sizeof(struct in_addr));
		memcpy(&local_v4->ia46_addr4, entry->laddr, sizeof(struct in_addr));
	} else if (entry->mapped4) {
		*vflag = INP_IPV4;
		memcpy(&foreign_v4->ia46_addr4, entry->faddr + 12, sizeof(struct in_addr));
		memcpy(&local_v4->ia46_addr4, entry->laddr + 12, sizeof(struct in_addr));
	} else {
		*vflag = INP_IPV6;
		if (entry->v6only == 0)
			*vflag |= INP_IPV4;
		memcpy(foreign_v6, entry->faddr, sizeof(*foreign_v6));
		memcpy(local_v6, entry->laddr, sizeof(*local_v6));
	}
}

static void fill_xinpcb_n(struct xinpcb_n* inp, const struct pcblist_entry* entry) {
	memset(inp, 0, sizeof(*inp));
	inp->xi_len = sizeof(*inp);
	inp->xi_kind = XSO_INPCB;
	inp->xi_inpp = entry->inode;
	inp->inp_fport = entry->fport;
	inp->inp_lport = entry->lport;
	inp->inp_ppcb = entry->inode;
	inp->inp_gencnt = 1;
	inp->inp_ip_p = (u_char)entry->protocol;
	fill_inpcb_addresses(entry, &inp->inp_vflag,
		&inp->inp_dependfaddr.inp46_foreign, &inp->inp_dependfaddr.inp6_foreign,
		&inp->inp_dependladdr.inp46_local, &inp->inp_dependladdr.inp6_local);
}

static void fill_xsocket_n(struct xsocket_n* so, const struct pcblist_entry* entry) {
	memset(so, 0, sizeof(*so));
	so->xso_len = sizeof(*so);
	so->xso_kind = XSO_SOCKET;
	so->xso_so = entry->inode;
	so->so_type = (short)(entry->family == AF_UNIX ? entry->unix_type
		: (entry->protocol == IPPROTO_TCP ? SOCK_STREAM : SOCK_DGRAM));
	so->so_pcb = entry->inode;
	so->xso_protocol = (entry->family == AF_UNIX) ? 0 : entry->protocol;
	so->xso_family = entry->family;
	so->so_uid = (uid_t)entry->uid;
	so->so_last_pid = entry->pid;
	so->so_e_pid = entry->pid;
	so->so_gencnt = 1;
}

static void fill_xsockbuf_n(struct xsockbuf_n* buf, u_int32_t kind, uint64_t bytes) {
	memset(buf, 0, sizeof(*buf));
	buf->xsb_len = sizeof(*buf);
	buf->xsb_kind = kind;
	buf->sb_cc = (u_int32_t)bytes;
}

static void fill_xsockstat_n(struct xsockstat_n* stats) {
	memset(stats, 0, sizeof(*stats));
	stats->xst_len = sizeof(*stats);
	stats->xst_kind = XSO_STATS;
}

static void fill_xtcpcb_n(struct xtcpcb_n* tcp, const struct pcblist_entry* entry) {
	memset(tcp, 0, sizeof(*tcp));
	tcp->xt_len = sizeof(*tcp);
	tcp->xt_kind = XSO_TCPCB;
	tcp->t_state = tcp_state_from_linux(entry->state);
}

static void fill_xsocket_legacy(struct xsocket* so, const struct pcblist_entry* entry) {
	memset(so, 0, sizeof(*so));
	so->xso_len = sizeof(*so);
	so->xso_so = (_XSOCKET_PTR(struct socket*))entry->inode;
	so->so_type = (short)(entry->family == AF_UNIX ? entry->unix_type
		: (entry->protocol == IPPROTO_TCP ? SOCK_STREAM : SOCK_DGRAM));
	so->so_pcb = (_XSOCKET_PTR(caddr_t))entry->inode;
	so->xso_protocol = (entry->family == AF_UNIX) ? 0 : entry->protocol;
	so->xso_family = entry->family;
	so->so_rcv.sb_cc = (u_int32_t)entry->rx_queue;
	so->so_snd.sb_cc = (u_int32_t)entry->tx_queue;
	so->so_uid = (uid_t)entry->uid;
}

static void fill_xsocket64(struct xsocket64* so, const struct pcblist_entry* entry) {
	memset(so, 0, sizeof(*so));
	so->xso_len = sizeof(*so);
	so->xso_so = entry->inode;
	so->so_type = (short)(entry->family == AF_UNIX ? entry->unix_type
		: (entry->protocol == IPPROTO_TCP ? SOCK_STREAM : SOCK_DGRAM));
	so->so_pcb = entry->inode;
	so->xso_protocol = (entry->family == AF_UNIX) ? 0 : entry->protocol;
	so->xso_family = entry->family;
	so->so_rcv.sb_cc = (u_int32_t)entry->rx_queue;
	so->so_snd.sb_cc = (u_int32_t)entry->tx_queue;
	so->so_uid = (uid_t)entry->uid;
}

static void fill_inpcb_fields(struct inpcb* inp, const struct pcblist_entry* entry) {
	inp->inp_fport = entry->fport;
	inp->inp_lport = entry->lport;
	inp->inp_gencnt = 1;
	inp->inp_ip_p = (u_char)entry->protocol;
	fill_inpcb_addresses(entry, &inp->inp_vflag,
		&inp->inp_dependfaddr.inp46_foreign, &inp->inp_dependfaddr.inp6_foreign,
		&inp->inp_dependladdr.inp46_local, &inp->inp_dependladdr.inp6_local);
}

static void fill_xinpcb(struct xinpcb* xi, const struct pcblist_entry* entry) {
	memset(xi, 0, sizeof(*xi));
	xi->xi_len = sizeof(*xi);
	fill_inpcb_fields(&xi->xi_inp, entry);
	fill_xsocket_legacy(&xi->xi_socket, entry);
}

static void fill_xtcpcb(struct xtcpcb* tcp, const struct pcblist_entry* entry) {
	memset(tcp, 0, sizeof(*tcp));
	tcp->xt_len = sizeof(*tcp);
	fill_inpcb_fields(&tcp->xt_inp, entry);
	tcp->xt_tp.t_state = tcp_state_from_linux(entry->state);
	fill_xsocket_legacy(&tcp->xt_socket, entry);
}

static void fill_xinpcb64(struct xinpcb64* xi, const struct pcblist_entry* entry) {
	memset(xi, 0, sizeof(*xi));
	xi->xi_len = sizeof(*xi);
	xi->xi_inpp = entry->inode;
	xi->inp_fport = entry->fport;
	xi->inp_lport = entry->lport;
	xi->inp_gencnt = 1;
	xi->inp_ip_p = (u_char)entry->protocol;
	fill_inpcb_addresses(entry, &xi->inp_vflag,
		&xi->inp_dependfaddr.inp46_foreign, &xi->inp_dependfaddr.inp6_foreign,
		&xi->inp_dependladdr.inp46_local, &xi->inp_dependladdr.inp6_local);
	fill_xsocket64(&xi->xi_socket, entry);
}

static void fill_xtcpcb64(struct xtcpcb64* tcp, const struct pcblist_entry* entry) {
	memset(tcp, 0, sizeof(*tcp));
	tcp->xt_len = sizeof(*tcp);
	fill_xinpcb64(&tcp->xt_inpcb, entry);
	tcp->t_state = tcp_state_from_linux(entry->state);
}

static void fill_sockaddr_un(struct sockaddr_un* address, const char* path) {
	size_t length = strlen(path);
	if (length == 0)
		return;
	if (length >= sizeof(address->sun_path))
		length = sizeof(address->sun_path) - 1;
	memcpy(address->sun_path, path, length);
	address->sun_path[length] = '\0';
	address->sun_family = AF_UNIX;
	address->sun_len = (u_char)(offsetof(struct sockaddr_un, sun_path) + length + 1);
}

static void fill_xunpcb_n(struct xunpcb_n* unp, const struct pcblist_entry* entry) {
	memset(unp, 0, sizeof(*unp));
	unp->xunp_len = sizeof(*unp);
	unp->xunp_kind = XSO_UNPCB;
	unp->xunp_unpp = entry->inode;
	unp->xunp_vnode = entry->inode;
	unp->xunp_ino = entry->inode;
	unp->xunp_gencnt = 1;
	fill_sockaddr_un(&unp->xu_au.xuu_addr, entry->path);
}

static void fill_xunpcb64(struct xunpcb64* unp, const struct pcblist_entry* entry) {
	memset(unp, 0, sizeof(*unp));
	unp->xu_len = sizeof(*unp);
	unp->xu_unpp = entry->inode;
	unp->xunp_vnode = entry->inode;
	unp->xunp_ino = entry->inode;
	unp->xunp_gencnt = 1;
	fill_sockaddr_un(&unp->xu_au.xuu_addr, entry->path);
	fill_xsocket64(&unp->xu_socket, entry);
}

static void fill_xunpcb(struct xunpcb* unp, const struct pcblist_entry* entry) {
	memset(unp, 0, sizeof(*unp));
	unp->xu_len = sizeof(*unp);
	unp->xu_unpp = (_UNPCB_PTR(struct unpcb_compat*))entry->inode;
	unp->xu_unp.unp_ino = entry->inode;
	unp->xu_unp.unp_gencnt = 1;
	fill_sockaddr_un(&unp->xu_au.xuu_addr, entry->path);
	fill_xsocket_legacy(&unp->xu_socket, entry);
}

static size_t pcblist_header_size(const struct pcblist_request* request) {
	return request->is_unix ? sizeof(struct xunpgen) : sizeof(struct xinpgen);
}

static void fill_header(const struct pcblist_request* request, void* buffer, uint32_t count) {
	if (request->is_unix) {
		struct xunpgen* header = (struct xunpgen*)buffer;
		memset(header, 0, sizeof(*header));
		header->xug_len = sizeof(*header);
		header->xug_count = count;
		header->xug_gen = 1;
		header->xug_sogen = 1;
	} else {
		struct xinpgen* header = (struct xinpgen*)buffer;
		memset(header, 0, sizeof(*header));
		header->xig_len = sizeof(*header);
		header->xig_count = count;
		header->xig_gen = 1;
		header->xig_sogen = 1;
	}
}

static size_t pcblist_item_size(const struct pcblist_request* request) {
	int tcp = request->protocol == IPPROTO_TCP;
	switch (request->form) {
		case PCBLIST_INET_N: {
			size_t size = PCBLIST_ROUNDUP64(sizeof(struct xinpcb_n))
				+ PCBLIST_ROUNDUP64(sizeof(struct xsocket_n))
				+ 2 * PCBLIST_ROUNDUP64(sizeof(struct xsockbuf_n))
				+ PCBLIST_ROUNDUP64(sizeof(struct xsockstat_n));
			if (tcp)
				size += PCBLIST_ROUNDUP64(sizeof(struct xtcpcb_n));
			return size;
		}
		case PCBLIST_INET_64:
			return tcp ? sizeof(struct xtcpcb64) : sizeof(struct xinpcb64);
		case PCBLIST_INET_32:
			return tcp ? sizeof(struct xtcpcb) : sizeof(struct xinpcb);
		case PCBLIST_UNIX_N:
			return PCBLIST_ROUNDUP64(sizeof(struct xunpcb_n))
				+ PCBLIST_ROUNDUP64(sizeof(struct xsocket_n))
				+ 2 * PCBLIST_ROUNDUP64(sizeof(struct xsockbuf_n))
				+ PCBLIST_ROUNDUP64(sizeof(struct xsockstat_n));
		case PCBLIST_UNIX_64:
			return sizeof(struct xunpcb64);
		case PCBLIST_UNIX_32:
			return sizeof(struct xunpcb);
	}
	return 0;
}

static void fill_record(const struct pcblist_request* request, const struct pcblist_entry* entry, void* buffer) {
	int tcp = request->protocol == IPPROTO_TCP;
	switch (request->form) {
		case PCBLIST_INET_N: {
			struct xinpcb_n* inp = (struct xinpcb_n*)buffer;
			fill_xinpcb_n(inp, entry);
			struct xsocket_n* so = PCBLIST_NEXT(inp);
			fill_xsocket_n(so, entry);
			struct xsockbuf_n* rcv = PCBLIST_NEXT(so);
			fill_xsockbuf_n(rcv, XSO_RCVBUF, entry->rx_queue);
			struct xsockbuf_n* snd = PCBLIST_NEXT(rcv);
			fill_xsockbuf_n(snd, XSO_SNDBUF, entry->tx_queue);
			struct xsockstat_n* stats = PCBLIST_NEXT(snd);
			fill_xsockstat_n(stats);
			if (tcp) {
				struct xtcpcb_n* tcp_record = PCBLIST_NEXT(stats);
				fill_xtcpcb_n(tcp_record, entry);
			}
			break;
		}
		case PCBLIST_INET_64:
			if (tcp)
				fill_xtcpcb64((struct xtcpcb64*)buffer, entry);
			else
				fill_xinpcb64((struct xinpcb64*)buffer, entry);
			break;
		case PCBLIST_INET_32:
			if (tcp)
				fill_xtcpcb((struct xtcpcb*)buffer, entry);
			else
				fill_xinpcb((struct xinpcb*)buffer, entry);
			break;
		case PCBLIST_UNIX_N: {
			struct xunpcb_n* unp = (struct xunpcb_n*)buffer;
			fill_xunpcb_n(unp, entry);
			struct xsocket_n* so = PCBLIST_NEXT(unp);
			fill_xsocket_n(so, entry);
			struct xsockbuf_n* rcv = PCBLIST_NEXT(so);
			fill_xsockbuf_n(rcv, XSO_RCVBUF, entry->rx_queue);
			struct xsockbuf_n* snd = PCBLIST_NEXT(rcv);
			fill_xsockbuf_n(snd, XSO_SNDBUF, entry->tx_queue);
			struct xsockstat_n* stats = PCBLIST_NEXT(snd);
			fill_xsockstat_n(stats);
			break;
		}
		case PCBLIST_UNIX_64:
			fill_xunpcb64((struct xunpcb64*)buffer, entry);
			break;
		case PCBLIST_UNIX_32:
			fill_xunpcb((struct xunpcb*)buffer, entry);
			break;
	}
}

static int output_chunk(void* old, unsigned long capacity, size_t* offset, const void* data, size_t size) {
	if (capacity - *offset < size)
		return -ENOMEM;
	memcpy((char*)old + *offset, data, size);
	*offset += size;
	return 0;
}

static int pcblist_sysctl(const struct pcblist_request* request, void* old, unsigned long* oldlen,
		void* newp, unsigned long newlen) {
	if (newp != NULL || newlen != 0)
		return -EPERM;
	if (oldlen == NULL)
		return -EINVAL;

	struct socket_owner* owners = NULL;
	size_t owner_count = 0, owner_capacity = 0;
	int status = scan_socket_owners(&owners, &owner_count, &owner_capacity);
	if (status)
		return status;
	struct pcblist_entry* entries = NULL;
	size_t count = 0, capacity = 0;
	if (request->is_unix)
		status = collect_unix_sockets(request, owners, owner_count, &entries, &count, &capacity);
	else
		status = collect_inet_sockets(request, owners, owner_count, &entries, &count, &capacity);
	pcblist_free(owners, owner_capacity * sizeof(*owners));
	if (status) {
		pcblist_free(entries, capacity * sizeof(*entries));
		return status;
	}

	size_t item_size = pcblist_item_size(request);
	size_t header_size = pcblist_header_size(request);
	size_t query_size = 2 * header_size + (count + count / 8 + (request->form == PCBLIST_INET_N ? 1 : 0)) * item_size;
	if (old == NULL) {
		*oldlen = (unsigned long)query_size;
		pcblist_free(entries, capacity * sizeof(*entries));
		return 0;
	}

	unsigned char record[PCBLIST_ROUNDUP64(sizeof(struct xunpcb_n)) + PCBLIST_ROUNDUP64(sizeof(struct xsocket_n))
		+ 2 * PCBLIST_ROUNDUP64(sizeof(struct xsockbuf_n)) + PCBLIST_ROUNDUP64(sizeof(struct xsockstat_n))];
	unsigned char header[sizeof(struct xunpgen) > sizeof(struct xinpgen) ? sizeof(struct xunpgen) : sizeof(struct xinpgen)];

	fill_header(request, header, (uint32_t)count);
	size_t offset = 0;
	status = output_chunk(old, *oldlen, &offset, header, header_size);
	if (status) {
		*oldlen = (unsigned long)offset;
		pcblist_free(entries, capacity * sizeof(*entries));
		return status;
	}
	if (count == 0) {
		*oldlen = (unsigned long)offset;
		pcblist_free(entries, capacity * sizeof(*entries));
		return 0;
	}
	for (size_t i = 0; i < count; i++) {
		memset(record, 0, item_size);
		fill_record(request, &entries[i], record);
		status = output_chunk(old, *oldlen, &offset, record, item_size);
		if (status)
			break;
	}
	if (status == 0) {
		unsigned char trailer[sizeof(header)];
		fill_header(request, trailer, (uint32_t)count);
		status = output_chunk(old, *oldlen, &offset, trailer, header_size);
	}
	pcblist_free(entries, capacity * sizeof(*entries));
	*oldlen = (unsigned long)offset;
	return status;
}

#define DEFINE_PCBLIST_HANDLER(name, is_unix_value, protocol_value, unix_type_value, form_value) \
	long name(const int* name_arg, int nlen, void* old, unsigned long* oldlen, void* newp, unsigned long newlen) { \
		(void)name_arg; (void)nlen; \
		static const struct pcblist_request request = { \
			.is_unix = is_unix_value, .protocol = protocol_value, \
			.unix_type = unix_type_value, .form = form_value \
		}; \
		return pcblist_sysctl(&request, old, oldlen, newp, newlen); \
	}

DEFINE_PCBLIST_HANDLER(pcblist_tcp, 0, IPPROTO_TCP, 0, PCBLIST_INET_32)
DEFINE_PCBLIST_HANDLER(pcblist_tcp64, 0, IPPROTO_TCP, 0, PCBLIST_INET_64)
DEFINE_PCBLIST_HANDLER(pcblist_tcp_n, 0, IPPROTO_TCP, 0, PCBLIST_INET_N)
DEFINE_PCBLIST_HANDLER(pcblist_udp, 0, IPPROTO_UDP, 0, PCBLIST_INET_32)
DEFINE_PCBLIST_HANDLER(pcblist_udp64, 0, IPPROTO_UDP, 0, PCBLIST_INET_64)
DEFINE_PCBLIST_HANDLER(pcblist_udp_n, 0, IPPROTO_UDP, 0, PCBLIST_INET_N)
DEFINE_PCBLIST_HANDLER(pcblist_unix_stream, 1, 0, SOCK_STREAM, PCBLIST_UNIX_32)
DEFINE_PCBLIST_HANDLER(pcblist_unix_stream64, 1, 0, SOCK_STREAM, PCBLIST_UNIX_64)
DEFINE_PCBLIST_HANDLER(pcblist_unix_stream_n, 1, 0, SOCK_STREAM, PCBLIST_UNIX_N)
DEFINE_PCBLIST_HANDLER(pcblist_unix_dgram, 1, 0, SOCK_DGRAM, PCBLIST_UNIX_32)
DEFINE_PCBLIST_HANDLER(pcblist_unix_dgram64, 1, 0, SOCK_DGRAM, PCBLIST_UNIX_64)
DEFINE_PCBLIST_HANDLER(pcblist_unix_dgram_n, 1, 0, SOCK_DGRAM, PCBLIST_UNIX_N)
