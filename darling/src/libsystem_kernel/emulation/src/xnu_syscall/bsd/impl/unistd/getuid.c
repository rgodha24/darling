#include <darling/emulation/xnu_syscall/bsd/impl/unistd/getuid.h>

#include <stddef.h>
#include <sys/errno.h>
#include <libsimple/lock.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/common/simple.h>
#include <darling/emulation/conversion/errno.h>

#include <darlingserver/rpc.h>

// the UID and GID related calls are called frequently, so making a server call for them each time is expensive.
// instead, since the server never changes our UID and GID on its own (we're always the ones that tell it to change it),
// we can just cache the UID and GID and only inform the server when we want to change them.

static libsimple_rwlock_t uidgid_rwlock = LIBSIMPLE_RWLOCK_INITIALIZER;
static int32_t stored_uid = -1;
static int32_t stored_gid = -1;

// The two above are the effective ids, which are all the server knows and what a new program starts with. The real and
// saved ones are kept here.
struct id_pair {
	int32_t real;
	int32_t saved;
};
static struct id_pair kept_uid = { -1, -1 };
static struct id_pair kept_gid = { -1, -1 };

void __getuidgid(int32_t* uid, int32_t* gid) {
	int32_t tmp_uid = -1;
	int32_t tmp_gid = -1;

	libsimple_rwlock_lock_read(&uidgid_rwlock);
	tmp_uid = stored_uid;
	tmp_gid = stored_gid;
	libsimple_rwlock_unlock_read(&uidgid_rwlock);

	// if they're uninitialized, initialize them
	if (tmp_uid == -1 && tmp_gid == -1) {
		libsimple_rwlock_lock_write(&uidgid_rwlock);
		// check again if they're still uninitialized
		if (stored_uid == -1 && stored_gid == -1) {
			// fetch them from the server

			// NOTE: there's no possibility of deadlock here. the server needs the task lock to read/write
			//       the UID and GID, but the task lock is only held while in a server call (i.e. it doesn't
			//       remain locked after returning from a syscall). since the server doesn't even know about
			//       the `uidgid_rwlock` here, there's no chance of someone holding the task lock in the
			//       server while wanting the `uidgid_lock`.
			if (dserver_rpc_uidgid(-1, -1, &stored_uid, &stored_gid) < 0) {
				__simple_abort();
			}
			kept_uid = (struct id_pair) { stored_uid, stored_uid };
			kept_gid = (struct id_pair) { stored_gid, stored_gid };
		}
		tmp_uid = stored_uid;
		tmp_gid = stored_gid;
		libsimple_rwlock_unlock_write(&uidgid_rwlock);
	}

	if (uid) {
		*uid = tmp_uid;
	}
	if (gid) {
		*gid = tmp_gid;
	}
};

// Changes the effective ids; -1 leaves one alone. The caller holds the lock for writing.
static long set_effective(int32_t uid, int32_t gid) {
	int ret = 0;

	// see note about impossibility of deadlocks in __getuidgid
	ret = dserver_rpc_uidgid(uid, gid, NULL, NULL);
	if (ret == 0) {
		// only -1 means "unchanged"; other negative values are real ids (e.g. -2 is `nobody`)
		if (uid != -1) {
			stored_uid = uid;
		}
		if (gid != -1) {
			stored_gid = gid;
		}
	} else {
		ret = errno_linux_to_bsd(ret);
	}

	return ret;
};

// The rules of XNU's setuid(), seteuid(), setgid() and setegid() (bsd/kern/kern_prot.c): root may take any id, others
// only their real and saved one, and only root's setuid() and setgid() change those two.
static long change_id(int32_t id, bool group, bool all) {
	__getuidgid(NULL, NULL);

	libsimple_rwlock_lock_write(&uidgid_rwlock);
	struct id_pair* const kept = group ? &kept_gid : &kept_uid;
	const bool root = stored_uid == 0;
	long ret = -EPERM;
	if (root || id == kept->real || id == kept->saved) {
		ret = set_effective(group ? -1 : id, group ? id : -1);
		if (ret == 0 && root && all) {
			kept->real = id;
			kept->saved = id;
		}
	}
	libsimple_rwlock_unlock_write(&uidgid_rwlock);

	return ret;
}

long __setid(int32_t uid) {
	return change_id(uid, false, true);
}

long __seteid(int32_t uid) {
	return change_id(uid, false, false);
}

long __setgroupid(int32_t gid) {
	return change_id(gid, true, true);
}

long __setegroupid(int32_t gid) {
	return change_id(gid, true, false);
}

// setreuid() and setregid() of the same file; -1 leaves an id alone
static long change_real_effective(int32_t real, int32_t effective, bool group) {
	__getuidgid(NULL, NULL);

	libsimple_rwlock_lock_write(&uidgid_rwlock);
	struct id_pair* const kept = group ? &kept_gid : &kept_uid;
	const int32_t current = group ? stored_gid : stored_uid;
	const bool real_allowed = real == -1 || real == kept->real || real == current || real == kept->saved;
	const bool effective_allowed =
		effective == -1 || effective == current || effective == kept->real || effective == kept->saved;
	long ret = -EPERM;
	if (stored_uid == 0 || (real_allowed && effective_allowed)) {
		ret = effective == -1 ? 0 : set_effective(group ? -1 : effective, group ? effective : -1);
		if (ret == 0) {
			if (real != -1)
				kept->real = real;
			if (kept->saved != real && kept->saved != effective)
				kept->saved = effective == -1 ? current : effective;
		}
	}
	libsimple_rwlock_unlock_write(&uidgid_rwlock);

	return ret;
}

long __setreid(int32_t real, int32_t effective) {
	return change_real_effective(real, effective, false);
}

long __setregroupid(int32_t real, int32_t effective) {
	return change_real_effective(real, effective, true);
}

// settid(): only a root process may take another identity, and it goes back to its own with KAUTH_UID_NONE.
long __setassumedid(int32_t uid, int32_t gid, bool give_up) {
	__getuidgid(NULL, NULL);

	libsimple_rwlock_lock_write(&uidgid_rwlock);
	long ret = -EPERM;
	if (give_up)
		ret = set_effective(kept_uid.saved, kept_gid.saved);
	else if (stored_uid == 0 || kept_uid.saved == 0)
		ret = set_effective(uid, gid);
	libsimple_rwlock_unlock_write(&uidgid_rwlock);

	return ret;
}

// For Darling's own sudo, which has no set-user-ID bit to rely on: takes ids whatever the caller's are. They are what
// the program is told; its rights on the host stay those of the user.
__attribute__((visibility("default")))
int __darling_assume_ids(unsigned int uid, unsigned int gid) {
	__getuidgid(NULL, NULL);

	libsimple_rwlock_lock_write(&uidgid_rwlock);
	const long ret = set_effective((int32_t) uid, (int32_t) gid);
	if (ret == 0) {
		kept_uid = (struct id_pair) { stored_uid, stored_uid };
		kept_gid = (struct id_pair) { stored_gid, stored_gid };
	}
	libsimple_rwlock_unlock_write(&uidgid_rwlock);

	return ret == 0 ? 0 : -1;
}

int32_t __getrealid(bool group) {
	__getuidgid(NULL, NULL);
	libsimple_rwlock_lock_read(&uidgid_rwlock);
	const int32_t id = group ? kept_gid.real : kept_uid.real;
	libsimple_rwlock_unlock_read(&uidgid_rwlock);
	return id;
}

long sys_getuid(void)
{
	// uid_t/gid_t are unsigned: return the value zero-extended, so that
	// ids such as -2 (nobody) are not taken for -errno.
	return (uint32_t) __getrealid(false);
}
