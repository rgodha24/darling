// clonefile(2), clonefileat(2), fclonefileat(2) and copyfile(3)'s COPYFILE_CLONE on a volume whose host file system
// cannot share blocks, as well as on one that can. Expected results: clonefile(2) and clonefile_internal() in xnu.
// cc clonefile-copy.c -o t && ./t [directory on the volume]; `sudo ./t` also checks ownership.
#include <copyfile.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/acl.h>
#include <sys/attr.h>
#include <sys/clonefile.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <sys/xattr.h>
#include <unistd.h>

static int bad, good;
#define OK(x) do { errno = 0; if (x) good++; else { bad++; printf("FAIL line %d: %s (errno %d)\n", __LINE__, #x, errno); } } while (0)
#define FAILS(x, e) do { errno = 0; long r_ = (x); if (r_ == -1 && errno == (e)) good++; else { bad++; printf("FAIL line %d: %s = %ld, errno %d, want %d\n", __LINE__, #x, r_, errno, e); } } while (0)

static void put(const char *p, const char *text, int mode)
{
	int fd = open(p, O_CREAT | O_WRONLY | O_TRUNC, 0600);
	write(fd, text, strlen(text));
	fchmod(fd, mode);
	close(fd);
}

static int same(const char *a, const char *b)
{
	char cmd[2100];
	snprintf(cmd, sizeof cmd, "cmp -s '%s' '%s'", a, b);
	return system(cmd) == 0;
}

static int same_attributes(const char *a, const char *b)
{
	struct stat x, y;
	if (lstat(a, &x) || lstat(b, &y))
		return 0;
	int ok = x.st_mode == y.st_mode && x.st_size == y.st_size && x.st_flags == y.st_flags && x.st_ino != y.st_ino
		&& x.st_uid == y.st_uid && !memcmp(&x.st_mtimespec, &y.st_mtimespec, sizeof x.st_mtimespec)
		&& !memcmp(&x.st_birthtimespec, &y.st_birthtimespec, sizeof x.st_birthtimespec);
	if (!ok)
		printf("  %s: mode %o %o size %lld %lld flags %x %x mtime %ld.%09ld %ld.%09ld birth %ld.%09ld %ld.%09ld\n", b, x.st_mode, y.st_mode, x.st_size, y.st_size,
			x.st_flags, y.st_flags, x.st_mtimespec.tv_sec, x.st_mtimespec.tv_nsec, y.st_mtimespec.tv_sec, y.st_mtimespec.tv_nsec,
			x.st_birthtimespec.tv_sec, x.st_birthtimespec.tv_nsec, y.st_birthtimespec.tv_sec, y.st_birthtimespec.tv_nsec);
	return ok;
}

static int leftovers(void)
{
	DIR *d = opendir(".");
	int n = 0;
	for (struct dirent *e; (e = readdir(d));)
		n += !strncmp(e->d_name, ".clone-", 7);
	closedir(d);
	return n;
}

static void files(void)
{
	struct stat st;
	char buf[64] = "";
	const struct timeval old[2] = { { 1000000000, 123456 }, { 1100000000, 654321 } };

	put("a", "hello\n", 0640);
	OK(!setxattr("a", "com.example.one", "value", 5, 0, 0));
	OK(!chflags("a", UF_HIDDEN));
	OK(!utimes("a", old));
	sleep(1);
	OK(!clonefile("a", "b", 0));
	OK(same("a", "b"));
	OK(same_attributes("a", "b"));
	OK(getxattr("b", "com.example.one", buf, sizeof buf, 0, 0) == 5 && !memcmp(buf, "value", 5));
	OK(!stat("b", &st) && st.st_nlink == 1);

	// independent of each other
	put("b", "changed\n", 0640);
	OK(!same("a", "b"));
	int fd = open("a", O_RDONLY);
	OK(read(fd, buf, sizeof buf) == 6);

	// from a descriptor, whose position does not move and which may have no name any more
	int dir = open(".", O_RDONLY);
	OK(!fclonefileat(fd, dir, "c", 0));
	OK(lseek(fd, 0, SEEK_CUR) == 6);
	OK(same("a", "c") && same_attributes("a", "c"));
	put("gone", "still here\n", 0600);
	int gone = open("gone", O_RDONLY);
	unlink("gone");
	OK(!fclonefileat(gone, dir, "back", 0));
	put("want", "still here\n", 0600);
	OK(same("back", "want"));
	close(gone);
	int w = open("a", O_WRONLY);
	FAILS(fclonefileat(w, dir, "d", 0), EBADF);
	close(w);
	OK(!clonefileat(dir, "a", dir, "e", CLONE_NOOWNERCOPY));

	put("ro", "read only\n", 0444);
	OK(!clonefile("ro", "ro2", 0) && same("ro", "ro2") && same_attributes("ro", "ro2"));
	put("empty", "", 0600);
	OK(!clonefile("empty", "empty2", 0) && same_attributes("empty", "empty2"));
	put("suid", "x", 0600);
	OK(!chmod("suid", 06755) && !clonefile("suid", "suid2", 0));
	OK(!stat("suid2", &st) && (st.st_mode & 07777) == 0755);

	// a hole stays one
	int s = open("sparse", O_CREAT | O_RDWR, 0600);
	OK(ftruncate(s, 64 << 20) == 0 && pwrite(s, "middle", 6, 32 << 20) == 6);
	close(s);
	OK(!clonefile("sparse", "sparse2", 0) && same("sparse", "sparse2"));
	OK(!stat("sparse2", &st) && st.st_size == 64 << 20 && st.st_blocks < 4096);

	// attributes too large for the host's inode
	char *big = malloc(300000);
	memset(big, 'r', 300000);
	OK(!setxattr("a", "com.apple.ResourceFork", big, 300000, 0, 0));
	OK(!clonefile("a", "fork", 0));
	OK(getxattr("fork", "com.apple.ResourceFork", NULL, 0, 0, 0) == 300000);

	FAILS(clonefile("a", "b", 0), EEXIST);
	FAILS(clonefile("a", "nodir/x", 0), ENOENT);
	FAILS(clonefile("a", "a/x", 0), ENOTDIR);
	FAILS(clonefile("none", "x", 0), ENOENT);
	FAILS(clonefile("a", "x", 0x8000), EINVAL);
	FAILS(clonefile("a", "", 0), ENOENT);
	OK(!mkfifo("fifo", 0600));
	FAILS(clonefile("fifo", "x", 0), EINVAL);
	FAILS(clonefile("fifo", "b", 0), EINVAL);
	FAILS(clonefile("/", "x", 0), EINVAL);
	if (geteuid())
	{
		put("secret", "x", 0);
		FAILS(clonefile("secret", "x", 0), EACCES);
		OK(!mkdir("locked", 0500));
		FAILS(clonefile("a", "locked/x", 0), EACCES);
	}
	OK(!symlink("a", "l"));
	OK(!clonefile("l", "l2", CLONE_NOFOLLOW) && !lstat("l2", &st) && S_ISLNK(st.st_mode));
	OK(!clonefile("l", "l3", 0) && !lstat("l3", &st) && S_ISREG(st.st_mode));
	FAILS(clonefile("l", "x", CLONE_NOFOLLOW_ANY), ELOOP);
	OK(access("x", F_OK) == -1);
	// another volume
	FAILS(clonefile("a", "/Volumes/SystemRoot/tmp/clonefile-copy-x", 0), EXDEV);
	close(fd);
	close(dir);
}

static void directories(void)
{
	const struct timeval old[2] = { { 1000000000, 0 }, { 1100000000, 0 } };
	char p[64];
	struct stat st;

	OK(!mkdir("t", 0755) && !mkdir("t/sub", 0700) && !mkdir("t/sub/deep", 0555 | 0200) && !mkdir("t/none", 0755));
	for (int i = 0; i < 300; i++)
	{
		snprintf(p, sizeof p, "t/sub/file-%d", i);
		put(p, p, i & 1 ? 0644 : 0755);
	}
	put("t/sub/deep/x", "deep\n", 0400);
	OK(!symlink("sub/deep/x", "t/link") && !symlink("nowhere", "t/dangling") && !mkfifo("t/pipe", 0610));
	OK(!setxattr("t/sub", "com.example.dir", "d", 1, 0, 0));
	OK(!utimes("t/sub/deep/x", old) && !chmod("t/sub/deep", 0555) && !utimes("t/sub/deep", old) && !utimes("t/sub", old) && !utimes("t", old));
	OK(!clonefile("t", "u", 0));
	OK(system("diff -r t/sub u/sub") == 0);
	OK(same_attributes("t", "u") || (!stat("u", &st) && S_ISDIR(st.st_mode) && st.st_mtime == 1100000000));
	OK(!stat("u/sub", &st) && (st.st_mode & 07777) == 0700 && st.st_mtime == 1100000000);
	OK(!stat("u/sub/deep", &st) && (st.st_mode & 07777) == 0555 && st.st_mtime == 1100000000);
	OK(same_attributes("t/sub/deep/x", "u/sub/deep/x") && same_attributes("t/sub/file-3", "u/sub/file-3"));
	OK(!lstat("u/dangling", &st) && S_ISLNK(st.st_mode) && !lstat("u/pipe", &st) && S_ISFIFO(st.st_mode));
	OK(getxattr("u/sub", "com.example.dir", p, sizeof p, 0, 0) == 1);
	FAILS(clonefile("t", "u", 0), EEXIST);

	// into itself: what was there before
	OK(!mkdir("self", 0755));
	put("self/f", "f", 0644);
	OK(!clonefile("self", "self/copy", 0) && same("self/f", "self/copy/f") && access("self/copy/copy", F_OK) == -1);

	// all or nothing
	if (geteuid())
	{
		put("t/sub/deep-secret", "x", 0);
		FAILS(clonefile("t", "v", 0), EACCES);
		OK(access("v", F_OK) == -1);
	}

	// eight processes make the same clone: one wins, nobody sees a part
	int won = 0;
	for (int i = 0; i < 8; i++)
		if (!fork())
		{
			int r = clonefile("u", "race", 0);
			int e = errno;
			OK(access("race/sub/deep/x", F_OK) == 0 && access("race/sub/file-299", F_OK) == 0);
			_exit(bad ? 2 : r == 0 ? 0 : e == EEXIST ? 1 : 2);
		}
	for (int i = 0, status; i < 8; i++)
	{
		wait(&status);
		won += WEXITSTATUS(status) == 0;
		OK(WEXITSTATUS(status) != 2);
	}
	OK(won == 1);
	OK(leftovers() == 0);
}

static void lists(void)
{
	put("acl", "x", 0600);
	OK(system("chmod +a 'everyone deny delete' acl") == 0);
	OK(!clonefile("acl", "acl-no", 0) && !clonefile("acl", "acl-yes", CLONE_ACL));
	acl_t no = acl_get_file("acl-no", ACL_TYPE_EXTENDED), yes = acl_get_file("acl-yes", ACL_TYPE_EXTENDED);
	OK(no == NULL);
	OK(yes != NULL);
	OK(!mkdir("heir", 0755) && system("chmod +a 'everyone allow read,file_inherit,directory_inherit' heir") == 0);
	OK(!mkdir("tree", 0755) && !mkdir("tree/d", 0755));
	put("tree/d/f", "x", 0600);
	OK(!clonefile("acl", "heir/f", 0) && !clonefile("tree", "heir/tree", 0));
	OK(acl_get_file("heir/f", ACL_TYPE_EXTENDED) != NULL);
	OK(acl_get_file("heir/tree/d/f", ACL_TYPE_EXTENDED) != NULL);
}

static void library(void)
{
	struct attrlist want = { .bitmapcount = ATTR_BIT_MAP_COUNT, .volattr = ATTR_VOL_INFO | ATTR_VOL_CAPABILITIES };
	struct { unsigned size; vol_capabilities_attr_t caps; } __attribute__((packed, aligned(4))) got;

	OK(!getattrlist(".", &want, &got, sizeof got, 0));
	OK(got.caps.capabilities[VOL_CAPABILITIES_INTERFACES] & VOL_CAP_INT_CLONE);
	put("cf", "copyfile\n", 0644);
	OK(!copyfile("cf", "cf1", NULL, COPYFILE_CLONE) && same("cf", "cf1"));
	OK(!copyfile("cf", "cf2", NULL, COPYFILE_CLONE_FORCE) && same("cf", "cf2"));
	// copyfile() has one error for every clone that fails (copyfile_internal() in Apple's copyfile.c)
	FAILS(copyfile("cf", "cf2", NULL, COPYFILE_CLONE_FORCE), ENOTSUP);
	// nor does it copy a FIFO, or fill a directory that is read-only: with COPYFILE_CLONE it sets the mode first
	OK(!unlink("u/pipe") && !chmod("u/sub/deep", 0755));
	OK(!copyfile("u", "cf-tree", NULL, COPYFILE_CLONE | COPYFILE_RECURSIVE) && system("diff -r u/sub cf-tree/sub") == 0);
	OK(system("/bin/cp -c cf cf3") == 0 && same("cf", "cf3"));
	OK(system("/bin/cp -Rc u cf-cp") == 0 && access("cf-cp/sub/deep/x", F_OK) == 0);
}

static void owners(void)
{
	struct stat st;
	put("owned", "x", 0644);
	OK(!chown("owned", 1, 1) && !stat("owned", &st));
	if (st.st_uid != 1)
	{
		printf("SKIP owners: chown has no effect here\n");
		return;
	}
	OK(!clonefile("owned", "owned2", 0) && !stat("owned2", &st) && st.st_uid == 1);
	OK(!clonefile("owned", "owned3", CLONE_NOOWNERCOPY) && !stat("owned3", &st) && st.st_uid == 0);
}

int main(int argc, char **argv)
{
	char dir[1024], cmd[1100];
	snprintf(dir, sizeof dir, "%s/clonefile-copy-XXXXXX", argc > 1 ? argv[1] : "/tmp");
	if (!mkdtemp(dir) || chdir(dir))
		return perror(dir), 1;
	umask(022);
	files();
	directories();
	lists();
	library();
	if (geteuid() == 0)
		owners();
	chdir("/");
	snprintf(cmd, sizeof cmd, "chmod -R u+rwx '%s'; rm -rf '%s'", dir, dir);
	system(cmd);
	printf("%s: %d ok, %d failed\n", bad ? "FAIL" : "PASS", good, bad);
	return bad != 0;
}
