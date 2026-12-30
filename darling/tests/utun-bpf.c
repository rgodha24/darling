// utun interfaces and /dev/bpf: for root, when the host gives Darling its network capabilities; otherwise the error of
// macOS for a process without permission. sudo ./t (works) | ./t (refused).
// Host: sudo setpriv --reuid $UID --regid $GID --init-groups --inh-caps +net_admin,+net_raw darling shell ...
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <net/bpf.h>
#include <net/if.h>
#include <net/if_utun.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/kern_control.h>
#include <sys/socket.h>
#include <sys/sys_domain.h>
#include <unistd.h>

static int bad;
#define OK(x) do { errno = 0; int r_ = !!(x); printf("%s %s (errno %d)\n", r_ ? "ok  " : "FAIL", #x, errno); bad += !r_; } while (0)

static int tun(unsigned unit, char *name)
{
	struct ctl_info info = { .ctl_name = UTUN_CONTROL_NAME };
	int fd = socket(PF_SYSTEM, SOCK_DGRAM, SYSPROTO_CONTROL);
	if (fd < 0 || ioctl(fd, CTLIOCGINFO, &info))
		return -1;
	struct sockaddr_ctl a = { .sc_len = sizeof a, .sc_family = AF_SYSTEM, .ss_sysaddr = AF_SYS_CONTROL, .sc_id = info.ctl_id, .sc_unit = unit };
	if (connect(fd, (struct sockaddr *) &a, sizeof a)) {
		int e = errno;
		close(fd);
		errno = e;
		return -1;
	}
	socklen_t n = IFNAMSIZ;
	return getsockopt(fd, SYSPROTO_CONTROL, UTUN_OPT_IFNAME, name, &n) ? -1 : fd;
}

static unsigned short sum(const void *p, int n)
{
	unsigned s = 0;
	for (const unsigned short *w = p; n > 1; n -= 2)
		s += *w++;
	while (s >> 16)
		s = (s & 0xffff) + (s >> 16);
	return ~s;
}

static int run(const char *format, const char *name)
{
	char cmd[300];
	snprintf(cmd, sizeof cmd, format, name, name);
	return system(cmd);
}

int main(void)
{
	char name[IFNAMSIZ] = "", second[IFNAMSIZ] = "", dev[20];
	int fd = tun(0, name), b = -1;

	if (geteuid()) {
		OK(fd == -1 && (tun(0, name), errno == EPERM));
		OK((b = open("/dev/bpf0", O_RDWR)) == -1 && errno == EACCES);
		return bad != 0;
	}
	OK(fd >= 0);
	if (fd < 0)
		return 1;
	printf("name %s\n", name);
	OK(!strncmp(name, "utun", 4) && if_nametoindex(name));
	int other = tun(43, second);
	OK(other >= 0 && !strcmp(second, "utun42"));
	OK(tun(43, second) == -1 && errno == EBUSY);
	OK(run("/sbin/ifconfig %s 10.99.7.1 10.99.7.2 mtu 1400 up", name) == 0);
	OK(run("/sbin/ifconfig %s | grep -q 'inet 10.99.7.1 --> 10.99.7.2'", name) == 0);
	OK(run("/sbin/ifconfig %s | grep -q 'mtu 1400'", name) == 0);
	OK(run("/sbin/ifconfig %s inet6 fd99:7::1 prefixlen 64 && /sbin/ifconfig %s | grep -q 'inet6 fd99:7::1'", name) == 0);
	OK(run("/sbin/route -n add -net 10.99.8.0/24 -interface %s >/dev/null && netstat -rn -f inet | grep -q '10.99.8.*%s'", name) == 0);
	OK(run("/sbin/route -n add -net 10.99.9.0/24 10.99.7.2 >/dev/null && netstat -rn -f inet | grep -q '10.99.9.*%s'", name) == 0);
	OK(run("/sbin/route -n delete -net 10.99.9.0/24 10.99.7.2 >/dev/null; ! netstat -rn -f inet | grep -q '10.99.9'", name) == 0);

	// an echo request from the peer, answered by the kernel; each packet has its family in front
	struct { unsigned family; unsigned char p[28]; } q = { htonl(AF_INET) }, r;
	unsigned char *p = q.p;
	p[0] = 0x45; p[3] = 28; p[8] = 64; p[9] = 1;
	inet_pton(AF_INET, "10.99.7.2", p + 12);
	inet_pton(AF_INET, "10.99.7.1", p + 16);
	*(unsigned short *) (p + 10) = sum(p, 20);
	p[20] = 8; p[25] = 7; p[27] = 1;
	*(unsigned short *) (p + 22) = sum(p + 20, 8);
	OK(write(fd, &q, sizeof q) == sizeof q);
	int answered = 0;
	for (struct pollfd w = { fd, POLLIN }; !answered && poll(&w, 1, 2000) == 1;) {
		char any[2000];
		int n = read(fd, any, sizeof any);
		memcpy(&r, any, sizeof r);
		answered = n == sizeof r && ntohl(r.family) == AF_INET && r.p[9] == 1 && r.p[20] == 0 && r.p[25] == 7;
	}
	OK(answered);

	for (int i = 0; b < 0 && i < 8; i++) {
		snprintf(dev, sizeof dev, "/dev/bpf%d", i);
		b = open(dev, O_RDWR);
	}
	OK(b >= 0);
	struct ifreq ifr = { .ifr_name = "lo0" };
	unsigned one = 1, type = 0, size = 0;
	OK(!ioctl(b, BIOCSETIF, &ifr) && !ioctl(b, BIOCIMMEDIATE, &one) && !ioctl(b, BIOCGDLT, &type) && type == DLT_NULL && !ioctl(b, BIOCGBLEN, &size));
	int u = socket(AF_INET, SOCK_DGRAM, 0);
	struct sockaddr_in to = { .sin_len = sizeof to, .sin_family = AF_INET, .sin_port = htons(9999), .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
	sendto(u, "find-this-one", 13, 0, (struct sockaddr *) &to, sizeof to);
	char *buf = malloc(size);
	int seen = 0;
	for (struct pollfd w = { b, POLLIN }; !seen && poll(&w, 1, 2000) == 1;) {
		int n = read(b, buf, size);
		seen = n > 0 && memmem(buf, n, "find-this-one", 13) != NULL;
	}
	OK(seen);
	close(fd);
	OK(if_nametoindex(name) == 0);
	printf(bad ? "FAIL\n" : "PASS\n");
	return bad != 0;
}
