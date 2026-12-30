#include <darling/emulation/xnu_syscall/bsd/impl/unistd/renameat.h>

#include <sys/errno.h>

#include <darling/emulation/other/mach/lkm.h>
#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/conversion/common_at.h>
#include <darling/emulation/linux_premigration/vchroot_expand.h>
#include <darling/emulation/xnu_syscall/bsd/helper/stat/id_paths.h>
#include <darling/emulation/xnu_syscall/bsd/helper/xattr/appledouble.h>
#include "case_rename.h"
#include <darling/emulation/xnu_syscall/bsd/helper/dot_name.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/ownership.h>

extern char* strcpy(char* dst, const char* src);

long sys_renameat(int oldfd, const char* oldpath, int newfd, const char* newpath)
{
	int ret;
	struct vchroot_expand_args vc, vc2;

	vc.flags = 0;
	vc.dfd = atfd(oldfd);
	
	vchroot_copy_path(&vc.path, oldpath);

	vc2.flags = 0;
	vc2.dfd = atfd(newfd);

	vchroot_copy_path(&vc2.path, newpath);

	ret = vchroot_expand(&vc);
	if (ret < 0)
		return errno_linux_to_bsd(ret);
	ret = vchroot_expand(&vc2);
	if (ret < 0)
		return errno_linux_to_bsd(ret);

	if (darling_last_component_dots(oldpath))
		return darling_refuse_dot_name(vc.dfd, vc.path);
	if (darling_last_component_dots(newpath))
		return darling_refuse_dot_name(vc2.dfd, vc2.path);

	ret = ownership_check_sticky(vc.dfd, vc.path);
	if (ret == 0)
		ret = ownership_check_sticky(vc2.dfd, vc2.path);
	if (ret == 0)
		ret = ownership_check_rename(vc.dfd, vc.path, vc2.dfd, vc2.path);
	if (ret < 0)
		return errno_linux_to_bsd(ret);

	darling_respell_case_rename(vc.path, vc2.path, sizeof(vc2.path), newpath);
	OWNERSHIP_CALL2(ret, LINUX_SYSCALL(__NR_renameat, vc.dfd, vc.path, vc2.dfd, vc2.path), vc.dfd, vc.path, OWNERSHIP_PARENT | OWNERSHIP_WRITE, vc2.dfd, vc2.path, OWNERSHIP_PARENT);

	if (ret < 0)
		return errno_linux_to_bsd(ret);

	// the AppleDouble file with the extended attributes of the file is renamed with it
	appledouble_rename(vc.dfd, vc.path, vc2.dfd, vc2.path);
	darling_id_paths_renamed(vc.path, vc2.path);

	return 0;
}
