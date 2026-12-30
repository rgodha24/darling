#ifndef NETWORK_DUCT_H
#define NETWORK_DUCT_H

#include <stdbool.h>
#include <stddef.h>

/* Linux's struct sockaddr_un is { sa_family_t sun_family; char
 * sun_path[108]; } and Darwin's is { sa_len_t sun_len; sa_family_t
 * sun_family; char sun_path[104]; }. Both put a 2-byte family in the first two
 * bytes and the path at offset 2, so a single buffer can carry either view and
 * only the path capacity differs.
 *
 * sockaddr_fixup_from_bsd() hands its result straight to connect(), bind() and
 * sendto(), so the Linux view has to match the host's struct sockaddr_un byte
 * for byte. The assertions below pin that down so a future edit cannot quietly
 * reintroduce a layout the host kernel would misread. */
#define SOCKADDR_FIXUP_LINUX_PATH_MAX 108
#define SOCKADDR_FIXUP_BSD_PATH_MAX 104

struct sockaddr_fixup
{
	union
	{
		/* Darwin view: struct sockaddr_un. */
		struct
		{
			unsigned char bsd_length;
			unsigned char bsd_family;
			char bsd_sun_path[SOCKADDR_FIXUP_BSD_PATH_MAX];
		};
		/* Linux view: struct sockaddr_un. */
		struct
		{
			unsigned short linux_family;
			char sun_path[SOCKADDR_FIXUP_LINUX_PATH_MAX];
		};
	};
};

_Static_assert(sizeof(((struct sockaddr_fixup*) 0)->bsd_length) == 1, "Darwin sa_len is one byte");
_Static_assert(sizeof(((struct sockaddr_fixup*) 0)->bsd_family) == 1, "Darwin sa_family is one byte");
_Static_assert(offsetof(struct sockaddr_fixup, bsd_length) == 0, "Darwin sa_len must sit at offset 0");
_Static_assert(offsetof(struct sockaddr_fixup, bsd_family) == 1, "Darwin sa_family must sit at offset 1");
_Static_assert(offsetof(struct sockaddr_fixup, bsd_sun_path) == 2, "Darwin sun_path must sit at offset 2");

_Static_assert(sizeof(((struct sockaddr_fixup*) 0)->linux_family) == 2, "Linux sa_family_t is two bytes");
_Static_assert(offsetof(struct sockaddr_fixup, linux_family) == 0, "Linux sa_family must sit at offset 0");
_Static_assert(offsetof(struct sockaddr_fixup, sun_path) == 2, "Linux sun_path must sit at offset 2");
_Static_assert(sizeof(((struct sockaddr_fixup*) 0)->sun_path) == SOCKADDR_FIXUP_LINUX_PATH_MAX,
	"Linux sun_path is 108 bytes");
_Static_assert(sizeof(struct sockaddr_fixup) == SOCKADDR_FIXUP_LINUX_PATH_MAX + 2,
	"sockaddr_fixup must be exactly as large as the host's struct sockaddr_un");

// Local datagram sends fail on queue overflow on Darwin.
bool socket_is_local_datagram(int fd);

/* Whether a read has to be repeated after the Linux error `ret`. When the other end of a local stream socket is closed
 * with data it has not read, or while the connection is still in a listener's queue, Linux reports ECONNRESET once and
 * the end of the file after that. XNU has only the end of the file (unp_disconnect() in bsd/kern/uipc_usrreq.c). */
bool local_stream_was_reset(int fd, long ret);

/* Whether a read that Linux refused with `ret` is at the end instead: nothing more is received by a datagram socket after
 * shutdown(SHUT_RD). XNU returns 0 then, also without blocking (SS_CANTRCVMORE in soreceive(), bsd/kern/uipc_socket.c);
 * Linux does so only for a read that may block. */
bool datagram_read_side_is_shut(int fd, long ret);

unsigned long sockaddr_fixup_size_from_bsd(const void* bsd_sockaddr, int bsd_sockaddr_len);
int sockaddr_fixup_from_bsd(struct sockaddr_fixup* out, const void* bsd_sockaddr, int bsd_sockaddr_len);

/* As sockaddr_fixup_from_bsd(), for an address used by one call (bind, connect, sendto, sendmsg). A local
 * (AF_UNIX) path is a guest path, and its host path can be longer than sun_path where the guest's is not
 * (a program binds by a name relative to a directory whose host path is long). Such a path is reached
 * through a descriptor of its directory instead, as "/proc/self/fd/<n>/<name>"; *dir_fd is that
 * descriptor, or -1, and the caller gives it to sockaddr_fixup_release() after the call. */
int sockaddr_fixup_from_bsd_for_call(struct sockaddr_fixup* out, const void* bsd_sockaddr, int bsd_sockaddr_len, int* dir_fd);
void sockaddr_fixup_release(int dir_fd);
// out_capacity is the size of the caller's buffer at out; nothing is
// written past it.
int sockaddr_fixup_from_linux(struct sockaddr_fixup* out, const void* linux_sockaddr, int linux_sockaddr_len, int out_capacity);

/* The name of a local socket belongs to the host's kernel: it keeps the string bind() was given, and tells it to
 * everyone who has the socket, is connected to it or gets a datagram from it. So that string is the guest's own name, not
 * the host path it stands for. It is written as a relative path, which bind() looks up in a directory made for the
 * occasion (see bind.c):
 *
 *     <1> <length> <separator> <directory of the name, "/" replaced by the separator> "/" <last component>
 *
 * <length> is 16 plus the number of NULs the program counted after its path, plus 1 from '/' on. <separator> is a byte
 * the name does not have, or '.' for a name without a directory. It takes at most 4 bytes more than the name, which is
 * what Linux's sun_path has over Darwin's. */
#define SOCKADDR_FIXUP_LOCAL_NAME_MAX 104
void sockaddr_fixup_encode_local_name(char out[SOCKADDR_FIXUP_LINUX_PATH_MAX + 1], const char* name, int length, int zeros);
/* The guest's name for a NUL-terminated name from the host's kernel. Returns the length that belongs to the address: all
 * of the name and the NULs after it. A name the guest did not bind is a host path. */
int sockaddr_fixup_decode_local_name(char out[SOCKADDR_FIXUP_BSD_PATH_MAX], const char* linux_name);

/* The largest address Linux returns (struct sockaddr_storage). An address in the kernel's form can be longer than in the
 * guest's, so a call that returns one writes to `local` if the guest's buffer is too small for every kind. */
#define SOCKADDR_FIXUP_LINUX_MAX 128
static inline void* sockaddr_fixup_receive_buffer(void* guest, int guest_capacity, void* local)
{
	return guest == NULL || guest_capacity >= SOCKADDR_FIXUP_LINUX_MAX ? guest : local;
}

#endif // NETWORK_DUCT_H
