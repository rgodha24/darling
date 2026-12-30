// A Unix socket's name is what bind() got: for every length of sun_path, for everybody who can ask for it.
// cc -o t unix-socket-names.c -lpthread && ./t
#include <errno.h>
#include <libproc.h>
#include <pthread.h>
#include <signal.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/proc_info.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#define OFF ((int) offsetof(struct sockaddr_un, sun_path))
static int bad, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { bad++; printf("not ok %s:%d ", __func__, __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)

typedef struct { struct sockaddr_un un; socklen_t len; } name_t;

// extra: how many NULs the program counts after the path; -1 for all of sun_path
static name_t name_of(const char* path, int extra) {
	name_t n; memset(&n, 0, sizeof n);
	int l = strlen(path);
	n.un.sun_family = AF_UNIX;
	memcpy(n.un.sun_path, path, l);
	n.len = extra < 0 ? sizeof n.un : OFF + l + extra;
	n.un.sun_len = n.len;
	return n;
}

static int same(const name_t* want, const void* got, socklen_t len) {
	const struct sockaddr_un* un = got;
	return len == want->len && un->sun_family == AF_UNIX && un->sun_len == want->len && !memcmp(un->sun_path, want->un.sun_path, len - OFF);
}

typedef int (*ask_t)(int, struct sockaddr*, socklen_t*);
static int is_named(int fd, ask_t ask, const name_t* want) {
	struct sockaddr_storage s; socklen_t l = sizeof s;
	memset(&s, 0xee, sizeof s);
	return ask(fd, (void*) &s, &l) == 0 && same(want, &s, l);
}

static int bound(int type, const name_t* n) {
	int fd = socket(AF_UNIX, type, 0);
	return bind(fd, (const void*) &n->un, n->len) ? (close(fd), -1) : fd;
}

static int wait_status(pid_t p) { int st = -1; waitpid(p, &st, 0); return st; }

static void send_fd(int via, int fd) {
	char c = 'x', ctl[CMSG_SPACE(sizeof(int))]; struct iovec v = { &c, 1 };
	struct msghdr m = { .msg_iov = &v, .msg_iovlen = 1, .msg_control = ctl, .msg_controllen = sizeof ctl };
	struct cmsghdr* h = CMSG_FIRSTHDR(&m);
	h->cmsg_level = SOL_SOCKET; h->cmsg_type = SCM_RIGHTS; h->cmsg_len = CMSG_LEN(sizeof(int));
	memcpy(CMSG_DATA(h), &fd, sizeof fd); m.msg_controllen = h->cmsg_len;
	sendmsg(via, &m, 0);
}
static int get_fd(int via) {
	char c, ctl[CMSG_SPACE(sizeof(int))]; struct iovec v = { &c, 1 }; int fd = -1;
	struct msghdr m = { .msg_iov = &v, .msg_iovlen = 1, .msg_control = ctl, .msg_controllen = sizeof ctl };
	if (recvmsg(via, &m, 0) == 1 && CMSG_FIRSTHDR(&m)) memcpy(&fd, CMSG_DATA(CMSG_FIRSTHDR(&m)), sizeof fd);
	return fd;
}

// the server and the client are each bound by a process that is not the one that asks
static void one(const char* self, const char* server, const char* client, int extra, int with_exec) {
	name_t s = name_of(server, extra), c = name_of(client, extra);
	unlink(server); unlink(client);
	int pass[2]; socketpair(AF_UNIX, SOCK_STREAM, 0, pass);
	pid_t p = fork();
	if (!p) { int fd = bound(SOCK_STREAM, &s); listen(fd, 5); if (fd >= 0) send_fd(pass[1], fd); _exit(fd < 0 ? errno : 0); }
	int st = wait_status(p);
	CHECK(st == 0, "bind %zu bytes: %s", strlen(server), strerror(WEXITSTATUS(st)));
	if (st) { close(pass[0]); close(pass[1]); return; }
	int l = get_fd(pass[0]), d = dup(l);
	CHECK(is_named(l, getsockname, &s), "getsockname, SCM_RIGHTS from another process, %s", server);
	CHECK(is_named(d, getsockname, &s), "getsockname, dup, %s", server);
	struct stat sb; CHECK(!lstat(server, &sb) && S_ISSOCK(sb.st_mode) && (sb.st_mode & 0777) == 0755, "mode %o", sb.st_mode);

	p = fork();
	if (!p) {
		int fd = bound(SOCK_STREAM, &c), r = fd < 0 ? 1 : connect(fd, (void*) &s.un, s.len) ? 2 : !is_named(fd, getpeername, &s) ? 3 : !is_named(fd, getsockname, &c) ? 4 : 0;
		send_fd(pass[1], fd); _exit(r);
	}
	st = wait_status(p);
	CHECK(st == 0, "client step %d", WEXITSTATUS(st));
	struct sockaddr_storage from; socklen_t fl = sizeof from;
	int a = accept(l, (void*) &from, &fl);
	CHECK(a >= 0 && same(&c, &from, fl), "accept, %s", client);
	CHECK(is_named(a, getpeername, &c), "getpeername of accepted, the client's process is gone");
	CHECK(is_named(a, getsockname, &s), "getsockname of accepted");
	int cf = get_fd(pass[0]);
	CHECK(is_named(cf, getpeername, &s), "getpeername, passed");

	if (with_exec) {
		char fd1[8], len[8], fam[2] = ""; snprintf(fd1, 8, "%d", l); snprintf(len, 8, "%d", (int) s.len); (void) fam;
		if (!(p = fork())) { execl(self, self, "exec", fd1, server, len, (char*) 0); _exit(99); }
		CHECK((st = wait_status(p)) == 0, "after exec: %d", st);
	}
	unlink(server); unlink(client);
	CHECK(is_named(l, getsockname, &s), "after unlink");
	close(l); close(d); close(a); close(cf);

	// datagrams
	int ds = bound(SOCK_DGRAM, &s); CHECK(ds >= 0, "bind again after unlink: %s", strerror(errno));
	if (!(p = fork())) {
		int fd = bound(SOCK_DGRAM, &c); char b[4];
		for (int i = 0; i < 4; i++) sendto(fd, "hey", 3, 0, (void*) &s.un, s.len);
		alarm(20); _exit(recv(fd, b, 4, 0) == 2 ? 0 : 1);
	}
	char b[8]; fl = sizeof from; memset(&from, 0xee, sizeof from);
	CHECK(recvfrom(ds, b, 8, 0, (void*) &from, &fl) == 3 && same(&c, &from, fl), "recvfrom, %s", client);
	struct iovec v = { b, 8 }; struct msghdr m = { .msg_name = &from, .msg_namelen = sizeof from, .msg_iov = &v, .msg_iovlen = 1 };
	CHECK(recvmsg(ds, &m, 0) == 3 && same(&c, &from, m.msg_namelen), "recvmsg, %s", client);
	// a buffer with just the room, and one that is too small
	char room[256]; memset(room, 0x55, sizeof room); fl = c.len;
	CHECK(recvfrom(ds, b, 8, 0, (void*) room, &fl) == 3 && same(&c, room, fl) && room[c.len] == 0x55, "recvfrom, exact room, %u", fl);
	memset(room, 0x55, sizeof room); fl = 3;
	CHECK(recvfrom(ds, b, 8, 0, (void*) room, &fl) == 3 && fl == c.len && !memcmp(room + OFF, c.un.sun_path, 3 - OFF) && room[3] == 0x55, "recvfrom, short room, %u", fl);
	CHECK(sendto(ds, "ok", 2, 0, (void*) &from, m.msg_namelen) == 2, "reply to the address: %s", strerror(errno));
	CHECK(wait_status(p) == 0, "the reply arrived");
	unlink(server); unlink(client); close(ds); close(pass[0]); close(pass[1]);
}

static void fill(char* out, const char* dir, int total, char c) {
	int n = snprintf(out, 105, "%s", dir);
	memset(out + n, c, total - n); out[total] = 0;
}

static name_t race_name; static int go, wins, clashes, others;
static void* racer(void* x) {
	int fd = socket(AF_UNIX, SOCK_STREAM, 0);
	__sync_fetch_and_add(&go, 1); while (go < 8) ;
	if (!bind(fd, (void*) &race_name.un, race_name.len)) __sync_fetch_and_add(&wins, 1);
	else {
		if (errno == EADDRINUSE) __sync_fetch_and_add(&clashes, 1);
		// a bind() that failed leaves the socket free for another name
		char p[64]; snprintf(p, 64, "/tmp/un.other.%d", (int) (long) x); unlink(p); name_t n = name_of(p, 1);
		if (!bind(fd, (void*) &n.un, n.len) && is_named(fd, getsockname, &n)) __sync_fetch_and_add(&others, 1);
		unlink(p);
	}
	close(fd); return 0;
}
static volatile int ticks; static void tick(int s) { ticks++; }

int main(int argc, char** argv) {
	setvbuf(stdout, 0, _IOLBF, 0); umask(022);
	if (argc == 5 && !strcmp(argv[1], "exec")) {
		name_t n = name_of(argv[3], 0); n.len = n.un.sun_len = atoi(argv[4]);
		return !is_named(atoi(argv[2]), getsockname, &n);
	}
	char self[1024], dir[200], s[120], c[120]; realpath(argv[0], self);
	snprintf(dir, sizeof dir, "/var/folders/ab/abcdefghijklmnopqrstuvwxyz0123/T/un.%d", getpid() % 1000);
	mkdir("/var/folders", 0755); mkdir("/var/folders/ab", 0755); mkdir("/var/folders/ab/abcdefghijklmnopqrstuvwxyz0123", 0755); mkdir("/var/folders/ab/abcdefghijklmnopqrstuvwxyz0123/T", 0755);
	mkdir(dir, 0755); if (chdir(dir)) { perror(dir); return 1; }
	mkdir("sub", 0755); mkdir("sub/deep", 0755); mkdir("a b", 0755); symlink("sub/deep", "link");
	char here[1024]; getcwd(here, sizeof here);

	const char* lead[] = { "", "./", "/tmp/", "/private/tmp/", "sub//deep/", "link/../", "a b/ ", "../../T/../T/", dir };
	int part = argc > 1 ? atoi(argv[1]) : 0, parts = argc > 2 ? atoi(argv[2]) : 1, turn = 0;
	for (int k = 0; k < (int) (sizeof lead / sizeof *lead); k++) {
		char base[128]; snprintf(base, sizeof base, "%s%s", lead[k], lead[k] == dir ? "/" : "");
		if (k == 7) snprintf(base, sizeof base, "../un.%d/", getpid() % 1000);
		for (int total = strlen(base) + 1; total <= 104; total += k == 0 || k == 2 || k == 8 || total > 98 ? 1 : 7) {
			if (turn++ % parts != part) continue;
			fill(s, base, total, 's'); fill(c, base, total, 'c');
			one(self, s, c, total == 104 ? 0 : turn % 3 == 0 ? 0 : turn % 3 == 1 ? 1 : -1, turn % 8 == 0);
		}
	}
	if (part == 0) {
		one(self, "\1\2\3.\5", "sub/\2\3\4 \xc3\xa9", 1, 1);
		one(self, ".sock", "sub/.a.b", -1, 1);
		one(self, "/tmp/\1\2", "/tmp/a.b.c", 0, 0);

		name_t n = name_of("busy", 1), x = name_of("none/x", 1), e = name_of("", 1); struct stat a, b; pthread_t t[8];
		int f = socket(AF_UNIX, SOCK_STREAM, 0), g = bound(SOCK_STREAM, &n);
		CHECK(bind(f, (void*) &n.un, n.len) == -1 && errno == EADDRINUSE, "busy: %s", strerror(errno));
		CHECK(bind(f, (void*) &x.un, x.len) == -1 && errno == ENOENT, "no directory: %s", strerror(errno));
		CHECK(bind(f, (void*) &e.un, e.len) == -1 && errno == ENOENT, "empty: %s", strerror(errno));
		CHECK(bind(f, (void*) &n.un, OFF) == -1 && errno == EINVAL, "no path: %s", strerror(errno));
		x = name_of("busy/x", 1); CHECK(bind(f, (void*) &x.un, x.len) == -1 && errno == ENOTDIR, "not a directory: %s", strerror(errno));
		x = name_of("sub", 1); CHECK(bind(f, (void*) &x.un, x.len) == -1 && errno == EADDRINUSE, "a directory: %s", strerror(errno));
		x = name_of("BUSY", 1); CHECK(bind(f, (void*) &x.un, x.len) == -1 && errno == EADDRINUSE, "other case: %s", strerror(errno));
		unlink("busy"); CHECK(!bind(f, (void*) &n.un, n.len) && is_named(f, getsockname, &n), "retry on the same socket: %s", strerror(errno));
		x = name_of("second", 1); CHECK(bind(f, (void*) &x.un, x.len) == -1 && errno == EINVAL && lstat("second", &a), "bound twice: %s", strerror(errno));
		close(f); close(g); unlink("busy");
		CHECK(waitpid(-1, 0, WNOHANG) == -1 && errno == ECHILD, "a child is left: %s", strerror(errno));

		for (int r = 0; r < 60; r++) {
			race_name = name_of("race", 1); unlink("race"); go = wins = clashes = others = 0;
			for (long i = 0; i < 8; i++) pthread_create(&t[i], 0, racer, (void*) i);
			for (int i = 0; i < 8; i++) pthread_join(t[i], 0);
			CHECK(wins == 1 && clashes == 7 && others == 7, "race: %d %d %d", wins, clashes, others);
		}
		unlink("race");

		signal(SIGALRM, tick); struct itimerval it = { { 0, 300 }, { 0, 300 } }; setitimer(ITIMER_REAL, &it, 0);
		for (int i = 0; i < 300; i++) { int q = bound(SOCK_STREAM, &n); if (q < 0 || !is_named(q, getsockname, &n)) { CHECK(0, "under signals: %s", strerror(errno)); break; } close(q); unlink("busy"); }
		memset(&it, 0, sizeof it); setitimer(ITIMER_REAL, &it, 0); CHECK(ticks > 0, "ticks");
		char now[1024]; CHECK(!strcmp(getcwd(now, sizeof now), here), "the working directory moved: %s", now);

		umask(077); int q = bound(SOCK_STREAM, &n); CHECK(!lstat("busy", &b) && (b.st_mode & 0777) == 0700, "umask: %o", b.st_mode); umask(022);
		struct socket_fdinfo si; int r = proc_pidfdinfo(getpid(), q, PROC_PIDFDSOCKETINFO, &si, sizeof si);
		CHECK(r == sizeof si && !strcmp(si.psi.soi_proto.pri_un.unsi_addr.ua_sun.sun_path, "busy"), "proc_pidfdinfo: %d '%s'", r, si.psi.soi_proto.pri_un.unsi_addr.ua_sun.sun_path);
		close(q); unlink("busy");
	}
	chdir("/"); char cmd[300]; snprintf(cmd, sizeof cmd, "rm -rf %s", dir); system(cmd);
	printf("%s: %d checks, %d failed\n", bad ? "FAILED" : "ok", checks, bad);
	return bad != 0;
}
