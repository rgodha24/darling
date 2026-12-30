#include "homedir.h"

#include <copyfile.h>
#include <errno.h>
#include <fts.h>
#include <string.h>
#include <sys/param.h>
#include <sys/stat.h>
#include <unistd.h>

#define USER_TEMPLATE "/System/Library/User Template"

static int change_owner(const char* path, uid_t uid, gid_t gid)
{
	char* const roots[] = { (char*) path, NULL };
	FTS* tree = fts_open(roots, FTS_PHYSICAL | FTS_NOCHDIR, NULL);
	int result = 0;

	if (tree == NULL)
		return -1;
	for (FTSENT* entry; result == 0 && (entry = fts_read(tree)) != NULL; )
	{
		if (entry->fts_info == FTS_DNR || entry->fts_info == FTS_ERR || entry->fts_info == FTS_NS)
		{
			errno = entry->fts_errno;
			result = -1;
		}
		else if (entry->fts_info != FTS_DP)
			result = lchown(entry->fts_accpath, uid, gid);
	}
	int saved = errno;
	fts_close(tree);
	errno = saved;
	return result;
}

int make_home_directory(const struct passwd* account)
{
	char home[MAXPATHLEN];

	if (account->pw_dir == NULL || account->pw_dir[0] != '/' || strlcpy(home, account->pw_dir, sizeof(home)) >= sizeof(home))
	{
		errno = EINVAL;
		return -1;
	}
	if (mkdir(home, 0755) != 0)
		return -1;
	/* The trailing slash copies what is in the template, not the template itself. */
	if (copyfile(USER_TEMPLATE "/", home, NULL, COPYFILE_ALL | COPYFILE_RECURSIVE) != 0)
		return -1;
	return change_owner(home, account->pw_uid, account->pw_gid);
}
