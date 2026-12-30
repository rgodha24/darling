#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *local_time = "/etc/localtime";
#define ZONEINFO "/usr/share/zoneinfo"
#define TZDEFAULT_PREFIX "/var/db/timezone/zoneinfo/"

static void usage(FILE *out)
{
	fputs("usage: systemsetup -settimezone timezone | -gettimezone | -listtimezones | -getcomputersleep | -help\n", out);
}

static int validZone(const char *zone, char *path, size_t size)
{
	if (!zone || !*zone || zone[0] == '/' || strstr(zone, ".."))
		return 0;
	snprintf(path, size, ZONEINFO "/%s", zone);
	struct stat st;
	return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static int gettimezone(void)
{
	char buf[4096];
	ssize_t len = readlink(local_time, buf, sizeof(buf) - 1);
	if (len < 0) {
		fprintf(stderr, "systemsetup: cannot read %s: %s\n", local_time, strerror(errno));
		return 1;
	}
	buf[len] = '\0';
	const char *name = NULL;
	if (!strncmp(buf, TZDEFAULT_PREFIX, strlen(TZDEFAULT_PREFIX)))
		name = buf + strlen(TZDEFAULT_PREFIX);
	else if (!strncmp(buf, ZONEINFO "/", strlen(ZONEINFO "/")))
		name = buf + strlen(ZONEINFO "/");
	else if (!strncmp(buf, ".." ZONEINFO "/", strlen(".." ZONEINFO "/")))
		name = buf + strlen(".." ZONEINFO "/");
	if (!name || !*name) {
		fprintf(stderr, "systemsetup: cannot determine the time zone from %s -> %s\n", local_time, buf);
		return 1;
	}
	printf("Time Zone: %s\n", name);
	return 0;
}

static int settimezone(const char *zone)
{
	char path[4096], target[4096], temp[4096];
	if (!validZone(zone, path, sizeof(path))) {
		fprintf(stderr, "systemsetup: invalid time zone %s\n", zone ? zone : "(none)");
		return 1;
	}
	if (geteuid() != 0) {
		fputs("You need administrator access to run this tool... exiting!\n", stderr);
		return 1;
	}
	if (access("/var/db/timezone/zoneinfo", F_OK) == 0)
		snprintf(target, sizeof(target), "%s%s", TZDEFAULT_PREFIX, zone);
	else
		snprintf(target, sizeof(target), ZONEINFO "/%s", zone);
	snprintf(temp, sizeof(temp), "/etc/.localtime.%ld", (long)getpid());
	unlink(temp);
	if (symlink(target, temp) != 0) {
		fprintf(stderr, "systemsetup: cannot create %s: %s\n", temp, strerror(errno));
		return 1;
	}
	if (rename(temp, local_time) != 0) {
		fprintf(stderr, "systemsetup: cannot update %s: %s\n", local_time, strerror(errno));
		unlink(temp);
		return 1;
	}
	return 0;
}

static int compareStrings(const void *a, const void *b)
{
	return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static int listtimezones(void)
{
	FILE *tab = fopen(ZONEINFO "/zone.tab", "r");
	char **zones = NULL;
	size_t count = 0, capacity = 0;
	if (tab) {
		char line[1024];
		while (fgets(line, sizeof(line), tab)) {
			if (line[0] == '#')
				continue;
			char *fields[4] = {0};
			int n = 0;
			char *save = NULL;
			for (char *w = strtok_r(line, "\t\r\n", &save); w && n < 4; w = strtok_r(NULL, "\t\r\n", &save))
				fields[n++] = w;
			if (n < 3)
				continue;
			if (count == capacity) {
				capacity = capacity ? capacity * 2 : 256;
				zones = realloc(zones, capacity * sizeof(*zones));
			}
			if (zones)
				zones[count++] = strdup(fields[2]);
		}
		fclose(tab);
	}
	if (!count) {
		fprintf(stderr, "systemsetup: no time zones found in " ZONEINFO "/zone.tab\n");
		return 1;
	}
	/* UTC is a valid zone even though zone.tab lists no country for it */
	int hasUTC = 0;
	for (size_t i = 0; i < count; ++i)
		if (!strcmp(zones[i], "UTC"))
			hasUTC = 1;
	if (!hasUTC) {
		if (count == capacity) {
			capacity = capacity ? capacity * 2 : 256;
			zones = realloc(zones, capacity * sizeof(*zones));
		}
		if (zones)
			zones[count++] = strdup("UTC");
	}
	qsort(zones, count, sizeof(*zones), compareStrings);
	for (size_t i = 0; i < count; ++i) {
		if (i == 0 || strcmp(zones[i], zones[i - 1]))
			puts(zones[i]);
	}
	for (size_t i = 0; i < count; ++i)
		free(zones[i]);
	free(zones);
	return 0;
}

int main(int argc, char **argv)
{
	if (argc < 2) {
		usage(stderr);
		return 1;
	}
	const char *arg = argv[1];
	if (!strcmp(arg, "-help") || !strcmp(arg, "--help")) {
		usage(stdout);
		return 0;
	}
	if (!strcmp(arg, "-gettimezone"))
		return argc == 2 ? gettimezone() : (usage(stderr), 1);
	if (!strcmp(arg, "-settimezone"))
		return argc == 3 ? settimezone(argv[2]) : (usage(stderr), 1);
	if (!strcmp(arg, "-listtimezones"))
		return argc == 2 ? listtimezones() : (usage(stderr), 1);
	if (!strcmp(arg, "-getcomputersleep")) {
		/* No public power-management API exists for this on Darling; do not invent a value. */
		fputs("systemsetup: computer sleep is not available: Darling has no power management service\n", stderr);
		return 1;
	}
	usage(stderr);
	return 1;
}
