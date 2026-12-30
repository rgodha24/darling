#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <stdio.h>
#include <pthread.h>
#include <unistd.h>
#include "dirhelper_priv.h"
#include "dirhelper_msg.h"
#include "user_folder.h"

static const char* dir_suffix = NULL;
static pthread_mutex_t dir_suffix_lock = PTHREAD_MUTEX_INITIALIZER;

void _dirhelper_fork_child(void)
{
}

void _libcoreservices_fork_child(void)
{
	/**
	 * my god, threading is *incredibly* tricky when mixed with `fork()`!
	 * and the POSIX spec is so unclear about the behavior of mutexes when `fork()`ing
	 * and the macOS docs are no help
	 *
	 * the *only* viable resources i found was this commit in jemalloc:
	 * https://github.com/jemalloc/jemalloc/commit/0a4f5a7eea5e42292cea95fd30a88201c8d4a1ca
	 *
	 * basically, it *seems* that it's fine to reinitialize mutexes in the child---on macOS at least
	 * but i really wish the POSIX spec or macOS docs mentioned this kind of stuff!
	 *
	 * undefined behavior is really the **worst** behavior
	 */
	dir_suffix_lock = (pthread_mutex_t) PTHREAD_MUTEX_INITIALIZER;

	/**
	 * i checked on a real macOS system and confirmed this behavior:
	 * `fork()` does NOT reset the directory suffix
	 */
	//dir_suffix = NULL;
}

// Creates the directories of the path that do not exist yet, each with the mode given. The mode
// is set explicitly, so the umask doesn't narrow it: on macOS 26.7.3, the user directory that
// confstr() creates is 0755 even with a umask of 077 (test: tests/confstr-user-directories.c).
// Directories that already exist are left alone.
static bool create_directories(const char* path, mode_t mode)
{
	char partial[PATH_MAX];
	size_t length = strlen(path);

	if (length == 0 || length >= sizeof(partial))
		return false;

	for (size_t i = 1; i <= length; i++)
	{
		if (path[i] != '/' && path[i] != '\0')
			continue;

		memcpy(partial, path, i);
		partial[i] = '\0';

		struct stat st;
		if (stat(partial, &st) == 0)
		{
			if (!S_ISDIR(st.st_mode))
				return false;
			continue;
		}
		if (errno != ENOENT)
			return false;
		if (mkdir(partial, mode) != 0)
		{
			if (errno != EEXIST)
				return false;
			continue;
		}
		chmod(partial, mode);
	}
	return true;
}

// Only root can make a directory in /var/folders. dirhelper, which launchd starts for the first message, makes
// the one of the sender with 0, T and C in it.
static bool ask_dirhelper(void)
{
	mach_port_t server;
	mach_port_t reply_port = mig_get_reply_port();
	union {
		struct dirhelper_request request;
		struct { struct dirhelper_reply reply; mach_msg_trailer_t trailer; } answer;
	} message;

	if (bootstrap_look_up2(bootstrap_port, DIRHELPER_BOOTSTRAP_NAME, &server, 0, BOOTSTRAP_PRIVILEGED_SERVER) != KERN_SUCCESS)
		return false;
	memset(&message, 0, sizeof(message));
	message.request.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
	message.request.header.msgh_size = sizeof(message.request);
	message.request.header.msgh_remote_port = server;
	message.request.header.msgh_local_port = reply_port;
	message.request.header.msgh_id = DIRHELPER_CREATE;

	kern_return_t result = mach_msg(&message.request.header, MACH_SEND_MSG | MACH_RCV_MSG, sizeof(message.request),
		sizeof(message.answer), reply_port, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	mach_port_deallocate(mach_task_self(), server);
	if (result != KERN_SUCCESS)
	{
		mig_dealloc_reply_port(reply_port);
		return false;
	}
	return message.answer.reply.header.msgh_id == DIRHELPER_CREATE + 100 && message.answer.reply.error == 0;
}

// The suffix set with _set_user_dir_suffix(), or else the one in the environment. An empty
// suffix is no suffix.
static const char* current_suffix(void)
{
	const char* suffix = dir_suffix;

	if (suffix == NULL)
		suffix = getenv(DIRHELPER_ENV_USER_DIR_SUFFIX);
	if (suffix != NULL && suffix[0] == '\0')
		suffix = NULL;
	return suffix;
}

// The per-user directories that confstr() gives for _CS_DARWIN_USER_DIR, _CS_DARWIN_USER_TEMP_DIR
// and _CS_DARWIN_USER_CACHE_DIR. As documented in confstr(3), each is created when it does not
// exist, the user directory with mode 0755 and the others with 0700. A suffix, set with
// _set_user_dir_suffix() or DIRHELPER_USER_DIR_SUFFIX, names a subdirectory of each.
char* _dirhelper(int which, char* p, size_t limit)
{
	static const char* const names[] = { DIRHELPER_TOP_STR, DIRHELPER_TEMP_STR, DIRHELPER_CACHE_STR };
	char folder[34];
	const char* suffix;
	int length;

	if (which < DIRHELPER_USER_LOCAL || which > DIRHELPER_USER_LOCAL_LAST)
	{
		errno = EINVAL;
		return NULL;
	}
	user_folder(geteuid(), folder);

	pthread_mutex_lock(&dir_suffix_lock);
	suffix = current_suffix();

	// QUIRK: a suffix of more than one path component gives no directory, so confstr() fails
	// with EIO for the user and cache directories, and for the temporary directory falls back
	// to TMPDIR. Not documented. Evidence: black-box observation on macOS 26.7.3 (tier 2).
	// Test: tests/confstr-user-directories.c, "quirk: suffix with a slash".
	if (suffix != NULL && strchr(suffix, '/') != NULL)
	{
		pthread_mutex_unlock(&dir_suffix_lock);
		errno = EIO;
		return NULL;
	}

	length = snprintf(p, limit, "%s%s/%s%s%s", VAR_FOLDERS_PATH, folder, names[which], suffix ? suffix : "", suffix ? "/" : "");
	pthread_mutex_unlock(&dir_suffix_lock);

	if (length < 0 || (size_t)length >= limit)
	{
		errno = ENAMETOOLONG;
		return NULL;
	}

	// the ones above it are open to everybody
	char parent[sizeof(VAR_FOLDERS_PATH) + sizeof(folder)];
	snprintf(parent, sizeof(parent), "%s%s", VAR_FOLDERS_PATH, folder);
	if ((!create_directories(parent, 0755) && !ask_dirhelper()) || !create_directories(p, which == DIRHELPER_USER_LOCAL ? 0755 : 0700))
	{
		errno = EIO;
		return NULL;
	}
	return p;
}

int _set_user_dir_suffix(const char* suffix) {
	pthread_mutex_lock(&dir_suffix_lock);
	dir_suffix = suffix;
	pthread_mutex_unlock(&dir_suffix_lock);
	return 1; // weird, it's supposed to return non-zero on success (maybe it's actually a bool?)
};

