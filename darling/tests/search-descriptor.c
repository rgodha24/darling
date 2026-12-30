// What an O_SEARCH (directory) or O_EXEC (file) descriptor can do. XNU asks for the vnode only (file_vnode(),
// fp_getfvp()) in all of these but read, getdirentries, ftruncate and mmap.
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/attr.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/param.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/xattr.h>
#include <unistd.h>

static int bad;
static const char* kind;
static void ok(const char* what, int good) { int e = errno; if (!good) { bad++; printf("FAIL %s %s: %s\n", kind, what, strerror(e)); } }
#define ZERO(call) ok(#call, (call) == 0)

static int set(int fd, attrgroup_t what, void* value, size_t size) {
	struct attrlist list = { .bitmapcount = ATTR_BIT_MAP_COUNT, .commonattr = what };
	return fsetattrlist(fd, &list, value, size, 0);
}

static void common(int fd, const char* path) {
	struct stat st;
	struct statfs fs;
	char buf[1024];

	ZERO(fstat(fd, &st));
	ZERO(fstatfs(fd, &fs));
	ok("F_GETPATH", fcntl(fd, F_GETPATH, buf) == 0 && strstr(buf, "search-"));
	ok("F_GETFL", (fcntl(fd, F_GETFL) & O_ACCMODE) == O_RDONLY);

	struct attrlist name = { .bitmapcount = ATTR_BIT_MAP_COUNT, .commonattr = ATTR_CMN_NAME | ATTR_CMN_MODTIME };
	ZERO(fgetattrlist(fd, &name, buf, sizeof(buf), 0));

	struct timespec t = { 1000000001, 123456000 };
	ZERO(set(fd, ATTR_CMN_MODTIME, &t, sizeof(t)));
	ok("mtime by fsetattrlist", stat(path, &st) == 0 && st.st_mtimespec.tv_sec == t.tv_sec && st.st_mtimespec.tv_nsec == t.tv_nsec);
	t.tv_sec++;
	ZERO(set(fd, ATTR_CMN_ACCTIME, &t, sizeof(t)));
	ok("atime by fsetattrlist", stat(path, &st) == 0 && st.st_atimespec.tv_sec == t.tv_sec);
	uint32_t mode = 0711;
	ZERO(set(fd, ATTR_CMN_ACCESSMASK, &mode, sizeof(mode)));
	ok("mode by fsetattrlist", stat(path, &st) == 0 && (st.st_mode & 07777) == 0711);
	uint32_t flags = UF_HIDDEN;
	ZERO(set(fd, ATTR_CMN_FLAGS, &flags, sizeof(flags)));
	ok("flags by fsetattrlist", stat(path, &st) == 0 && st.st_flags == UF_HIDDEN);
	ZERO(fchflags(fd, 0));
	ok("flags by fchflags", stat(path, &st) == 0 && st.st_flags == 0);
	ZERO(fchmod(fd, 0755));
	ok("mode by fchmod", stat(path, &st) == 0 && (st.st_mode & 07777) == 0755);
	ZERO(fchown(fd, -1, getgid()));

	struct timespec ts[2] = { { 0, UTIME_OMIT }, { 1000000010, 0 } };
	ZERO(futimens(fd, ts));
	ok("only mtime by futimens", stat(path, &st) == 0 && st.st_mtimespec.tv_sec == 1000000010 && st.st_atimespec.tv_sec == t.tv_sec);
	struct timespec both[2] = { { 1000000020, 0 }, { 1000000021, 0 } };
	ZERO(futimens(fd, both));
	ok("both by futimens", stat(path, &st) == 0 && st.st_atimespec.tv_sec == 1000000020 && st.st_mtimespec.tv_sec == 1000000021);
	struct timeval tv[2] = { { 1000000030, 0 }, { 1000000031, 0 } };
	ZERO(futimes(fd, tv));
	ok("both by futimes", stat(path, &st) == 0 && st.st_atimespec.tv_sec == 1000000030 && st.st_mtimespec.tv_sec == 1000000031);
	ZERO(futimens(fd, NULL));

	ZERO(fsetxattr(fd, "test.wide", "value", 5, 0, 0));
	ok("fgetxattr", fgetxattr(fd, "test.wide", buf, sizeof(buf), 0, 0) == 5 && memcmp(buf, "value", 5) == 0);
	ssize_t n = flistxattr(fd, buf, sizeof(buf), 0);
	ok("flistxattr", n >= 10 && memmem(buf, n, "test.wide", 10));
	ZERO(fremovexattr(fd, "test.wide", 0));
	ok("the attribute is gone", getxattr(path, "test.wide", buf, sizeof(buf), 0, 0) == -1 && errno == ENOATTR);

	ZERO(fsync(fd));
	ZERO(fcntl(fd, F_FULLFSYNC));
	ZERO(fcntl(fd, F_BARRIERFSYNC));

	ok("read gives EBADF", read(fd, buf, 1) == -1 && errno == EBADF);
	ok("pread gives EBADF", pread(fd, buf, 1, 0) == -1 && errno == EBADF);
	ok("ftruncate gives EINVAL", ftruncate(fd, 0) == -1 && errno == EINVAL);

	int other = open(path, O_RDONLY);
	ZERO(flock(fd, LOCK_EX | LOCK_NB));
	ok("the lock is held", flock(other, LOCK_EX | LOCK_NB) == -1 && errno == EWOULDBLOCK);
	ZERO(flock(fd, LOCK_UN));
	ok("the lock is released", flock(other, LOCK_EX | LOCK_NB) == 0);
	close(other);
}

int main(void) {
	char dir[] = "/tmp/search-XXXXXX", file[64], in[64];
	if (!mkdtemp(dir))
		return perror("mkdtemp"), 2;
	snprintf(file, sizeof(file), "%s/f", dir);
	snprintf(in, sizeof(in), "%s/d", dir);
	mkdir(in, 0755);
	close(open(file, O_CREAT | O_WRONLY, 0755));
	chmod(file, 0755);
	truncate(file, 100);

	// the descriptors under test get numbers that no other process on the way (a sandbox's broker) has open
	for (int i = 0; i < 100; i++)
		open("/dev/null", O_RDONLY);

	kind = "directory";
	int fd = open(in, O_SEARCH);
	ok("open", fd >= 0);
	if (fd >= 0) {
		DIR* d = fdopendir(dup(fd));
		errno = 0;
		ok("no entries can be read", !d || (!readdir(d) && errno == EBADF));
		if (d)
			closedir(d);
		ok("openat below", close(openat(fd, "x", O_CREAT | O_WRONLY, 0644)) == 0);
		ZERO(unlinkat(fd, "x", 0));
		common(fd, in);
		ZERO(fchdir(fd));
		close(fd);
	}
	kind = "file";
	fd = open(file, O_EXEC);
	ok("open", fd >= 0);
	if (fd >= 0) {
		ok("mmap gives EACCES", mmap(0, 100, PROT_READ, MAP_PRIVATE, fd, 0) == MAP_FAILED && errno == EACCES);
		ok("fchdir gives ENOTDIR", fchdir(fd) == -1 && errno == ENOTDIR);
		common(fd, file);
		close(fd);
	}
	chdir("/");
	unlink(file);
	rmdir(in);
	rmdir(dir);
	if (bad)
		return printf("FAILED %d\n", bad), 1;
	puts("ok search descriptors");
	return 0;
}
