// Makes the directory of a user below /private/var/folders, where only root can: see ask_dirhelper() in dirhelper.c.

#include <bsm/libbsm.h>
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "dirhelper_msg.h"
#include "dirhelper_priv.h"
#include "user_folder.h"

#define IDLE_SECONDS 30

// Opens the directory, made with this owner if it is not there. One that is there keeps its owner and mode, but it has
// to be a directory of that owner: nobody else can get what a user keeps here.
static int directory(int parent, const char* name, uid_t uid, gid_t gid, mode_t mode)
{
	struct stat st;
	int made = mkdirat(parent, name, mode) == 0;

	if (!made && errno != EEXIST)
		return -1;
	int fd = openat(parent, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
	if (fd < 0)
		return -1;
	if (made ? fchmod(fd, mode) == 0 && fchown(fd, uid, gid) == 0 : fstat(fd, &st) == 0 && (st.st_uid == uid || (errno = EPERM, 0)))
		return fd;

	int error = errno;
	close(fd);
	errno = error;
	return -1;
}

static int create(uid_t uid, gid_t gid)
{
	static const struct { const char* name; mode_t mode; } own[] = { { "0", 0755 }, { "C", 0700 }, { "T", 0700 } };
	char folder[34];
	int error = 0;

	user_folder(uid, folder);
	folder[2] = 0;

	int var = open("/private/var", O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
	int folders = var < 0 ? -1 : directory(var, "folders", 0, 0, 0755);
	int upper = folders < 0 ? -1 : directory(folders, folder, 0, 0, 0755);
	int user = upper < 0 ? -1 : directory(upper, folder + 3, uid, gid, 0755);
	if (user < 0)
		error = errno;
	for (unsigned i = 0; error == 0 && i < sizeof(own) / sizeof(own[0]); i++)
	{
		int fd = directory(user, own[i].name, uid, gid, own[i].mode);
		if (fd < 0)
			error = errno;
		else
			close(fd);
	}
	close(user);
	close(upper);
	close(folders);
	close(var);
	return error;
}

int main(void)
{
	mach_port_t service;

	umask(0);
	if (bootstrap_check_in(bootstrap_port, DIRHELPER_BOOTSTRAP_NAME, &service) != KERN_SUCCESS)
		return 1;

	for (;;)
	{
		struct { struct dirhelper_request request; mach_msg_audit_trailer_t trailer; } message;
		struct dirhelper_reply reply;
		kern_return_t result = mach_msg(&message.request.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT |
			MACH_RCV_TRAILER_TYPE(MACH_MSG_TRAILER_FORMAT_0) | MACH_RCV_TRAILER_ELEMENTS(MACH_RCV_TRAILER_AUDIT),
			0, sizeof(message), service, IDLE_SECONDS * 1000, MACH_PORT_NULL);

		if (result == MACH_RCV_TIMED_OUT)
			return 0;
		if (result != KERN_SUCCESS)
			continue;
		if (message.request.header.msgh_id != DIRHELPER_CREATE || message.request.header.msgh_size != sizeof(message.request) ||
			(message.request.header.msgh_bits & MACH_MSGH_BITS_COMPLEX) || message.request.header.msgh_remote_port == MACH_PORT_NULL)
		{
			mach_msg_destroy(&message.request.header);
			continue;
		}
		memset(&reply, 0, sizeof(reply));
		reply.header.msgh_bits = MACH_MSGH_BITS(MACH_MSGH_BITS_REMOTE(message.request.header.msgh_bits), 0);
		reply.header.msgh_size = sizeof(reply);
		reply.header.msgh_remote_port = message.request.header.msgh_remote_port;
		reply.header.msgh_id = DIRHELPER_CREATE + 100;
		reply.error = create(audit_token_to_euid(message.trailer.msgh_audit), audit_token_to_egid(message.trailer.msgh_audit));
		if (mach_msg(&reply.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(reply), 0, MACH_PORT_NULL, 0, MACH_PORT_NULL) != KERN_SUCCESS)
			mach_msg_destroy(&reply.header);
	}
}
