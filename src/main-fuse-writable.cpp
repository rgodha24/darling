// The file system operations of a volume that is written to, for darling-dmg-mount. Included by main-fuse.cpp.
// Paths, flags and numbers come from the host's libfuse, so they are those of Linux; WritableVolume has those of Darwin.
#include "WritableVolume.h"
#include <sys/xattr.h>

static std::unique_ptr<WritableVolume> g_writable;

typedef WritableVolume::OpenFile OpenFile;

static void openWritable(const DiskImage& image, const char* path)
{
	try
	{
		g_writable.reset(new WritableVolume(image, path));
	}
	catch (const std::exception&)
	{
		// It can be read all the same. A case-sensitive volume, for one, can have names that the guest's own file system takes for one.
		g_isWritable = false;
	}
}

static OpenFile* openFile(const struct fuse_file_info* info)
{
	return reinterpret_cast<OpenFile*>(info->fh);
}

static int rw_fgetattr(const char* path, struct stat* out, struct fuse_file_info* info)
{
	return handle_exceptions([&]() {
		struct stat st;
		const int error = g_writable->getattr(path ? path : "", info ? openFile(info) : nullptr, &st);
		if (error == 0)
			bsd_stat_to_linux_stat(&st, reinterpret_cast<linux_stat*>(out));
		return error;
	});
}

static int rw_getattr(const char* path, struct stat* out)
{
	return rw_fgetattr(path, out, nullptr);
}

static int rw_readdir(const char* path, void* buffer, fuse_fill_dir_t filler, off_t, struct fuse_file_info*)
{
	return handle_exceptions([&]() {
		return g_writable->list(path, [&](const char* name, const struct stat& st) {
			struct linux_stat entry = {};
			entry.st_ino = st.st_ino;
			entry.st_mode = st.st_mode;
			return filler(buffer, name, reinterpret_cast<const struct stat*>(&entry), 0) == 0;
		});
	});
}

static int rw_readlink(const char* path, char* buffer, size_t size)
{
	return handle_exceptions([&]() { return g_writable->readLink(path, buffer, size); });
}

static int rw_open(const char* path, struct fuse_file_info* info)
{
	static const int LINUX_O_TRUNC = 0x200;
	return handle_exceptions([&]() {
		OpenFile* file = nullptr;
		int error = g_writable->open(path, &file);
		if (error == 0 && (info->flags & LINUX_O_TRUNC))
			error = g_writable->truncate(path, file, 0);
		if (error != 0 && file != nullptr)
			g_writable->close(file);
		info->fh = reinterpret_cast<uint64_t>(file);
		return error;
	});
}

static int rw_create(const char* path, mode_t mode, struct fuse_file_info* info)
{
	return handle_exceptions([&]() {
		const struct fuse_context* caller = fuse_get_context();
		OpenFile* file = nullptr;
		const int error = g_writable->create(path, mode, caller->uid, caller->gid, &file);
		info->fh = reinterpret_cast<uint64_t>(file);
		return error;
	});
}

static int rw_read(const char*, char* buffer, size_t size, off_t offset, struct fuse_file_info* info)
{
	return handle_exceptions([&]() { return g_writable->read(openFile(info), buffer, size, offset); });
}

static int rw_write(const char*, const char* buffer, size_t size, off_t offset, struct fuse_file_info* info)
{
	return handle_exceptions([&]() { return g_writable->write(openFile(info), buffer, size, offset); });
}

static int rw_release(const char*, struct fuse_file_info* info)
{
	g_writable->close(openFile(info));
	return 0;
}

static int rw_truncate(const char* path, off_t size)
{
	return handle_exceptions([&]() { return g_writable->truncate(path, nullptr, size); });
}

static int rw_ftruncate(const char*, off_t size, struct fuse_file_info* info)
{
	return handle_exceptions([&]() { return g_writable->truncate("", openFile(info), size); });
}

static int rw_mkdir(const char* path, mode_t mode)
{
	const struct fuse_context* caller = fuse_get_context();
	return handle_exceptions([&]() { return g_writable->makeDirectory(path, mode, caller->uid, caller->gid); });
}

static int rw_symlink(const char* target, const char* path)
{
	const struct fuse_context* caller = fuse_get_context();
	return handle_exceptions([&]() { return g_writable->makeLink(target, path, caller->uid, caller->gid); });
}

static int rw_unlink(const char* path)
{
	return handle_exceptions([&]() { return g_writable->remove(path, false); });
}

static int rw_rmdir(const char* path)
{
	return handle_exceptions([&]() { return g_writable->remove(path, true); });
}

static int rw_rename(const char* from, const char* to)
{
	return handle_exceptions([&]() { return g_writable->rename(from, to); });
}

static int rw_link(const char* from, const char* to)
{
	return handle_exceptions([&]() { return g_writable->hardLink(from, to); });
}

static int rw_chmod(const char* path, mode_t mode)
{
	return handle_exceptions([&]() { return g_writable->setMode(path, mode); });
}

static int rw_chown(const char* path, uid_t uid, gid_t gid)
{
	return handle_exceptions([&]() { return g_writable->setOwner(path, uid, gid); });
}

static int rw_utimens(const char* path, const struct timespec linuxTimes[2])
{
	static const long LINUX_UTIME_NOW = 0x3fffffff, LINUX_UTIME_OMIT = 0x3ffffffe;
	struct timespec times[2] = { linuxTimes[0], linuxTimes[1] };
	for (struct timespec& time : times)
		time.tv_nsec = time.tv_nsec == LINUX_UTIME_NOW ? UTIME_NOW : time.tv_nsec == LINUX_UTIME_OMIT ? UTIME_OMIT : time.tv_nsec;
	return handle_exceptions([&]() { return g_writable->setTimes(path, times); });
}

// The name that a guest uses for an attribute; false if it is not one of a guest
static bool guestAttribute(const char* name, std::string& guest)
{
	const size_t prefix = strlen(LINUX_XATTR_GUEST_PREFIX);
	if (strncmp(name, LINUX_XATTR_GUEST_PREFIX, prefix) != 0 || strcmp(name, BSD_FLAGS_XATTR) == 0)
		return false;
	guest = name + prefix;
	return true;
}

static int rw_setxattr(const char* path, const char* name, const char* value, size_t size, int flags)
{
	static const int LINUX_XATTR_CREATE = 1, LINUX_XATTR_REPLACE = 2;
	return handle_exceptions([&]() {
		std::string guest;
		if (!guestAttribute(name, guest))
			return -ENOTSUP;
		return g_writable->setAttribute(path, guest, value, size,
			(flags & LINUX_XATTR_CREATE ? XATTR_CREATE : 0) | (flags & LINUX_XATTR_REPLACE ? XATTR_REPLACE : 0));
	});
}

static int rw_removexattr(const char* path, const char* name)
{
	return handle_exceptions([&]() {
		std::string guest;
		return guestAttribute(name, guest) ? g_writable->removeAttribute(path, guest) : -ENODATA;
	});
}

static int rw_getxattr(const char* path, const char* name, char* value, size_t size)
{
	return handle_exceptions([&]() -> int {
		std::vector<uint8_t> data;
		std::string guest;
		// Darling's unmount asks for this one first, so that it fails, with the volume still there, if the image cannot be written
		if (strcmp(name, "darling.volume.commit") == 0 && strcmp(path, "/") == 0)
			return g_writable->commit();
		if (!volumeAttribute(path, name, data))
		{
			const int error = guestAttribute(name, guest) ? g_writable->getAttribute(path, guest, data) : -ENODATA;
			if (error != 0)
				return error;
		}
		if (value == nullptr || size == 0)
			return data.size();
		if (size < data.size())
			return -ERANGE;
		std::copy(data.begin(), data.end(), value);
		return data.size();
	});
}

static int rw_listxattr(const char* path, char* buffer, size_t size)
{
	return handle_exceptions([&]() -> int {
		std::vector<std::string> names;
		std::string output;
		const int error = g_writable->listAttributes(path, names);
		if (error != 0)
			return error;
		for (const std::string& name : names)
			output.append(LINUX_XATTR_GUEST_PREFIX + name).push_back('\0');
		if (buffer == nullptr || size == 0)
			return output.size();
		if (size < output.size())
			return -ERANGE;
		std::copy(output.begin(), output.end(), buffer);
		return output.size();
	});
}

static int rw_statfs(const char* path, struct statvfs* st)
{
	g_freeBytes = g_writable->freeBytes();
	return hfs_statfs(path, st);
}

// Also for a volume that something else than the guest's unmount took away
static void rw_destroy(void*)
{
	g_writable->commit();
	g_writable.reset();
}

static void setWritableOperations(struct fuse_operations& ops)
{
	ops.getattr = rw_getattr;
	ops.fgetattr = rw_fgetattr;
	ops.readdir = rw_readdir;
	ops.readlink = rw_readlink;
	ops.open = rw_open;
	ops.create = rw_create;
	ops.read = rw_read;
	ops.write = rw_write;
	ops.release = rw_release;
	ops.truncate = rw_truncate;
	ops.ftruncate = rw_ftruncate;
	ops.mkdir = rw_mkdir;
	ops.symlink = rw_symlink;
	ops.unlink = rw_unlink;
	ops.rmdir = rw_rmdir;
	ops.rename = rw_rename;
	ops.link = rw_link;
	ops.chmod = rw_chmod;
	ops.chown = rw_chown;
	ops.utimens = rw_utimens;
	ops.setxattr = rw_setxattr;
	ops.removexattr = rw_removexattr;
	ops.getxattr = rw_getxattr;
	ops.listxattr = rw_listxattr;
	ops.statfs = rw_statfs;
	ops.destroy = rw_destroy;
}
