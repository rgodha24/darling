#include "WritableVolume.h"
#include "DMGDisk.h"
#include "DiskImageWriter.h"
#include "HFSPlusWriter.h"
#include "NewFile.h"
#include "be.h"
#include "exceptions.h"
#include "hfsplus.h"

#include <algorithm>
#include <cstring>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <sys/xattr.h>
#include <unistd.h>

static const uint64_t BLOCK = 4096;
// The most that the records of a new file or directory take in the catalog, with names of usual length
static const int64_t ITEM_SIZE = 2048;
static const uint32_t VOLUME_JOURNALED = 0x2000; // TN1150, "Volume Attributes"
static const char* const JOURNAL_FILES[] = { "/.journal", "/.journal_info_block" };

struct WritableVolume::Original
{
	std::string path;
	std::shared_ptr<ReadOnlyVolume> volume;
	std::shared_ptr<Reader> reader;        // while the content is not in the file

	Reader& content()
	{
		if (!reader)
			reader = volume->openFile(path);
		return *reader;
	}
};

struct WritableVolume::OpenFile
{
	int fd;
	std::shared_ptr<Original> original;    // null, or without a volume, if the content is in the file
};

static int64_t roundUp(int64_t size)
{
	return (size + BLOCK - 1) / BLOCK * BLOCK;
}

static io_error failure(const std::string& path)
{
	return io_error(path + ": " + strerror(errno));
}

static bool readHeader(Reader& image, uint64_t start, HFSPlusVolumeHeader& header)
{
	if (image.read(&header, sizeof(header), start + 1024) != sizeof(header))
		return false;
	return be(header.signature) == HFSP_SIGNATURE || be(header.signature) == HFSX_SIGNATURE;
}

bool isWritableImage(const DiskImage& image, uint64_t& start, uint64_t& size)
{
	const std::string scheme = partitionScheme(image);
	start = 0;
	size = image.file->length();
	if (image.partitions)
	{
		// a UDIF image has block tables, not sectors
		if (scheme.empty() || image.partitions->partitions().empty() || DMGDisk::isDMG(image.file))
			return false;
		bool found = false;
		for (const PartitionedDisk::Partition& partition : image.partitions->partitions())
		{
			if (found || (partition.type != "Apple_HFS" && partition.type != "Apple_HFSX"))
				continue;
			start = partition.offset;
			size = partition.size;
			found = true;
		}
		if (!found)
			return false;
	}
	HFSPlusVolumeHeader header;
	return start + size <= image.file->length() && readHeader(*image.file, start, header) && be(header.blockSize) != 0;
}

WritableVolume::WritableVolume(const DiskImage& image, const std::string& path)
	: m_image(image), m_path(path), m_changed(false)
{
	if (!isWritableImage(image, m_start, m_size))
		throw io_error(path + ": not an image that can be written to");
	uint64_t total, free;
	image.volume->usage(total, free);
	m_free = free;

	char directory[] = "/private/tmp/.darling-dmg.XXXXXX";
	if (mkdtemp(directory) == nullptr)
		throw failure(directory);
	m_directory = directory;
	populate("");
}

WritableVolume::~WritableVolume()
{
	nftw(m_directory.c_str(), [](const char* path, const struct stat*, int, struct FTW*) { return ::remove(path); }, 16, FTW_DEPTH | FTW_PHYS);
}

// Makes the counterparts of what is in a directory of the volume, and gives them and the directory their attributes
void WritableVolume::populate(const std::string& path)
{
	const std::string inVolume = path.empty() ? "/" : path;
	auto finish = [this](const std::string& item, const struct stat& st) {
		const std::string file = local(item == "/" ? "" : item);
		Attributes attributes = { st.st_mode, st.st_uid, st.st_gid, {} };
		for (const std::string& name : m_image.volume->listXattr(item))
		{
			std::vector<uint8_t> value;
			// a file that is compressed in the volume reads as what it was, and so it is here
			if (name != "com.apple.decmpfs" && m_image.volume->findXattr(item, name, value))
				attributes.extended[name] = std::move(value);
		}
		setAttributes(file, attributes);
		const struct timespec times[2] = { st.st_atimespec, st.st_mtimespec };
		utimensat(AT_FDCWD, file.c_str(), times, AT_SYMLINK_NOFOLLOW);
	};

	for (const auto& entry : m_image.volume->listDirectory(inVolume))
	{
		static const std::string FORK = "#..namedfork#rsrc";
		const std::string item = path + "/" + entry.first, file = local(item);
		if (entry.first.size() > FORK.size() && entry.first.compare(entry.first.size() - FORK.size(), FORK.size(), FORK) == 0)
			continue; // it is an attribute too
		if (std::find(std::begin(JOURNAL_FILES), std::end(JOURNAL_FILES), item) != std::end(JOURNAL_FILES))
			continue;
		const struct stat st = m_image.volume->stat(item);
		if (S_ISDIR(st.st_mode))
		{
			if (mkdir(file.c_str(), 0700) != 0)
				throw failure(item);
			populate(item);
			continue;
		}
		if (S_ISLNK(st.st_mode))
		{
			std::shared_ptr<Reader> reader = m_image.volume->openFile(item);
			std::string target(reader->length(), '\0');
			if (reader->read(&target[0], target.size(), 0) != int32_t(target.size()) || symlink(target.c_str(), file.c_str()) != 0)
				throw failure(item);
		}
		else if (S_ISREG(st.st_mode))
		{
			const int fd = ::open(file.c_str(), O_CREAT | O_EXCL | O_RDWR | O_CLOEXEC, 0600);
			struct stat made;
			const bool done = fd >= 0 && ftruncate(fd, st.st_size) == 0 && fstat(fd, &made) == 0;
			if (fd >= 0)
				::close(fd);
			if (!done)
				throw failure(item);
			if (st.st_size != 0)
				m_originals[made.st_ino] = std::make_shared<Original>(Original { item, m_image.volume, nullptr });
		}
		else
			throw io_error(item + ": not a file, a directory or a symbolic link");
		finish(item, st);
	}
	finish(inVolume, m_image.volume->stat(inVolume));
}

void WritableVolume::fetch(Original& original, int fd)
{
	struct stat st;
	if (!original.volume)
		return;
	if (fstat(fd, &st) != 0)
		throw failure(original.path);
	std::vector<char> buffer(1024 * 1024);
	for (off_t offset = 0; offset < st.st_size;)
	{
		const int32_t size = original.content().read(buffer.data(), std::min<uint64_t>(buffer.size(), st.st_size - offset), offset);
		if (size <= 0 || pwrite(fd, buffer.data(), size, offset) != size)
			throw failure(original.path);
		offset += size;
	}
	const struct timespec times[2] = { st.st_atimespec, st.st_mtimespec };
	futimens(fd, times);
	original.reader.reset();
	original.volume.reset();
	m_originals.erase(st.st_ino);
}

void WritableVolume::fetchAll(const std::string& directory)
{
	std::vector<std::string> names;
	DIR* stream = opendir(directory.c_str());
	if (stream == nullptr)
		throw failure(directory);
	while (const struct dirent* entry = readdir(stream))
		names.push_back(entry->d_name);
	closedir(stream);
	for (const std::string& name : names)
	{
		const std::string path = directory + "/" + name;
		struct stat st;
		if (name == "." || name == "..")
			continue;
		if (lstat(path.c_str(), &st) != 0)
			throw failure(path);
		if (S_ISDIR(st.st_mode))
			fetchAll(path);
		const auto original = m_originals.find(st.st_ino);
		if (!S_ISREG(st.st_mode) || original == m_originals.end())
			continue;
		const int fd = ::open(path.c_str(), O_RDWR | O_CLOEXEC | O_NOFOLLOW);
		if (fd < 0)
			throw failure(path);
		const std::shared_ptr<Original> keep = original->second;
		try
		{
			fetch(*keep, fd);
		}
		catch (...)
		{
			::close(fd);
			throw;
		}
		::close(fd);
	}
}

static void copyRange(Reader& from, int to, uint64_t offset, uint64_t end)
{
	std::vector<char> buffer(1024 * 1024);
	while (offset < end)
	{
		const int32_t size = from.read(buffer.data(), std::min<uint64_t>(buffer.size(), end - offset), offset);
		if (size <= 0 || pwrite(to, buffer.data(), size, offset) != size)
			throw io_error("Cannot copy the partition map");
		offset += size;
	}
}

namespace
{
	struct TooSmall {};
}

// Writes a new image with what is in the directory. With another length than that of the old one, the partition map is a new one.
void WritableVolume::writeImage(uint64_t length)
{
	HFSPlusVolumeHeader header;
	struct stat before;
	if (!readHeader(*m_image.file, m_start, header) || ::stat(m_path.c_str(), &before) != 0)
		throw failure(m_path);
	fetchAll(m_directory);

	HFSPlusWriter::Options options;
	options.volumeName = m_image.volume->volumeName();
	options.caseSensitive = be(header.signature) == HFSX_SIGNATURE;
	options.journaled = (be(header.attributes) & VOLUME_JOURNALED) != 0;
	options.present = [this](struct stat& st) { present(st); };
	options.extendedAttributes = [this](const struct stat& st) { return m_attributes[st.st_ino].extended; };
	HFSPlusWriter writer(options);
	writer.addContents(m_directory);

	const uint64_t current = m_image.file->length();
	const bool resized = length != current;
	uint64_t start = m_start, size = m_size;
	if (resized)
	{
		start = m_image.partitions ? GPT_START_SECTORS * 512 : 0;
		const uint64_t end = m_image.partitions ? GPT_END_SECTORS * 512 : 0;
		if (length < start + end)
			throw TooSmall();
		size = length - start - end;
	}
	size = size / BLOCK * BLOCK;
	if (writer.minimumSize() > size)
		throw TooSmall();

	NewFile image(m_path);
	image.setSize(length);
	writer.write(image.fd(), start, size);
	if (!resized)
	{
		copyRange(*m_image.file, image.fd(), 0, m_start);
		copyRange(*m_image.file, image.fd(), m_start + m_size, length);
	}
	else if (m_image.partitions)
		writeGPT(image.fd(), length / 512);
	if (fsync(image.fd()) != 0)
		throw failure(m_path);
	image.keep(true);
	chmod(m_path.c_str(), before.st_mode & 07777);
	m_changed = false;
}

int WritableVolume::commit()
{
	if (!m_changed)
		return 0;
	try
	{
		writeImage(m_image.file->length());
		return 0;
	}
	catch (const TooSmall&)
	{
		return -ENOSPC;
	}
	catch (const std::exception& e)
	{
		fprintf(stderr, "%s: %s\n", m_path.c_str(), e.what());
		return -EIO;
	}
}

uint64_t WritableVolume::minimumLength()
{
	HFSPlusVolumeHeader header;
	if (!readHeader(*m_image.file, m_start, header))
		throw failure(m_path);
	HFSPlusWriter::Options options;
	options.volumeName = m_image.volume->volumeName();
	options.journaled = (be(header.attributes) & VOLUME_JOURNALED) != 0;
	options.extendedAttributes = [this](const struct stat& st) { return m_attributes[st.st_ino].extended; };
	HFSPlusWriter writer(options);
	writer.addContents(m_directory);
	return writer.minimumSize() + (m_image.partitions ? (GPT_START_SECTORS + GPT_END_SECTORS) * 512 : 0);
}

void WritableVolume::resize(uint64_t length)
{
	// the map of another scheme, or one with other partitions, would be lost
	if (m_image.partitions && (partitionScheme(m_image) != "GUID_partition_scheme" || m_start != GPT_START_SECTORS * 512))
		throw io_error("Only images with one partition in a GUID partition map can be resized");
	try
	{
		writeImage(length / BLOCK * BLOCK);
	}
	catch (const TooSmall&)
	{
		throw io_error(strerror(ENOSPC));
	}
}

/* ---- file system operations ---- */

static int result(int value)
{
	return value < 0 ? -errno : 0;
}

// Whether there is room for this many more bytes, which are taken; a negative number gives them back
bool WritableVolume::reserve(int64_t bytes)
{
	if (bytes > 0 && bytes > m_free)
		return false;
	m_free -= bytes;
	m_changed = true;
	return true;
}

void WritableVolume::setAttributes(const std::string& path, const Attributes& attributes)
{
	struct stat st;
	if (lstat(path.c_str(), &st) == 0)
		m_attributes[st.st_ino] = attributes;
}

// Those of a file, or null, with the reason in errno
WritableVolume::Attributes* WritableVolume::attributes(const std::string& path)
{
	struct stat st;
	return lstat(local(path).c_str(), &st) == 0 ? &m_attributes[st.st_ino] : nullptr;
}

void WritableVolume::present(struct stat& st) const
{
	const auto known = m_attributes.find(st.st_ino);
	if (known != m_attributes.end())
	{
		st.st_mode = (st.st_mode & S_IFMT) | (known->second.mode & 07777);
		st.st_uid = known->second.uid;
		st.st_gid = known->second.gid;
	}
	if (S_ISREG(st.st_mode))
		st.st_blocks = roundUp(st.st_size) / 512; // also of content that is still in the image
}

int WritableVolume::getattr(const std::string& path, const OpenFile* file, struct stat* st)
{
	if ((file != nullptr ? fstat(file->fd, st) : lstat(local(path).c_str(), st)) != 0)
		return -errno;
	present(*st);
	return 0;
}

int WritableVolume::list(const std::string& path, const std::function<bool(const char*, const struct stat&)>& entry)
{
	DIR* stream = opendir(local(path).c_str());
	if (stream == nullptr)
		return -errno;
	int error = 0;
	while (const struct dirent* item = readdir(stream))
	{
		struct stat st;
		// only the number and the type are used from here
		st = {};
		st.st_ino = item->d_ino;
		st.st_mode = DTTOIF(item->d_type);
		if (!entry(item->d_name, st))
		{
			error = -ENOMEM;
			break;
		}
	}
	closedir(stream);
	return error;
}

int WritableVolume::readLink(const std::string& path, char* buffer, size_t size)
{
	const ssize_t length = readlink(local(path).c_str(), buffer, size - 1);
	if (length < 0)
		return -errno;
	buffer[length] = '\0';
	return 0;
}

int WritableVolume::open(const std::string& path, OpenFile** file)
{
	const int fd = ::open(local(path).c_str(), O_RDWR | O_CLOEXEC | O_NOFOLLOW);
	struct stat st;
	if (fd < 0)
		return -errno;
	fstat(fd, &st);
	const auto original = m_originals.find(st.st_ino);
	*file = new OpenFile { fd, original == m_originals.end() ? nullptr : original->second };
	return 0;
}

int WritableVolume::create(const std::string& path, mode_t mode, uid_t uid, gid_t gid, OpenFile** file)
{
	if (!reserve(ITEM_SIZE))
		return -ENOSPC;
	const int fd = ::open(local(path).c_str(), O_CREAT | O_EXCL | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0600);
	if (fd < 0)
	{
		const int error = errno;
		reserve(-ITEM_SIZE);
		return error == EEXIST ? open(path, file) : -error;
	}
	setAttributes(local(path), { mode, uid, gid, {} });
	*file = new OpenFile { fd, nullptr };
	return 0;
}

int WritableVolume::read(OpenFile* file, char* buffer, size_t size, off_t offset)
{
	struct stat st;
	if (!file->original || !file->original->volume)
	{
		const ssize_t length = pread(file->fd, buffer, size, offset);
		return length < 0 ? -errno : int(length);
	}
	fstat(file->fd, &st);
	if (offset >= st.st_size)
		return 0;
	return file->original->content().read(buffer, std::min<uint64_t>(size, st.st_size - offset), offset);
}

int WritableVolume::write(OpenFile* file, const char* buffer, size_t size, off_t offset)
{
	struct stat st;
	if (file->original)
		fetch(*file->original, file->fd);
	if (fstat(file->fd, &st) != 0)
		return -errno;
	const int64_t growth = std::max<int64_t>(0, roundUp(offset + size) - roundUp(st.st_size));
	if (!reserve(growth))
		return -ENOSPC;
	const ssize_t length = pwrite(file->fd, buffer, size, offset);
	if (length < 0)
	{
		const int error = errno;
		reserve(-growth);
		return -error;
	}
	return int(length);
}

void WritableVolume::close(OpenFile* file)
{
	::close(file->fd);
	delete file;
}

int WritableVolume::truncate(const std::string& path, OpenFile* file, off_t size)
{
	OpenFile* own = nullptr;
	struct stat st;
	if (file == nullptr)
	{
		const int error = open(path, &own);
		if (error != 0)
			return error;
		file = own;
	}
	int error = 0;
	if (fstat(file->fd, &st) != 0)
		error = -errno;
	else if (!reserve(roundUp(size) - roundUp(st.st_size)))
		error = -ENOSPC;
	else
	{
		if (file->original && size != 0)
			fetch(*file->original, file->fd);
		else if (file->original)
		{
			file->original->reader.reset();
			file->original->volume.reset();
			m_originals.erase(st.st_ino);
		}
		error = result(ftruncate(file->fd, size));
	}
	if (own != nullptr)
		close(own);
	return error;
}

int WritableVolume::makeDirectory(const std::string& path, mode_t mode, uid_t uid, gid_t gid)
{
	if (!reserve(ITEM_SIZE))
		return -ENOSPC;
	if (mkdir(local(path).c_str(), 0700) != 0)
	{
		const int error = errno;
		reserve(-ITEM_SIZE);
		return -error;
	}
	setAttributes(local(path), { mode, uid, gid, {} });
	return 0;
}

int WritableVolume::makeLink(const std::string& target, const std::string& path, uid_t uid, gid_t gid)
{
	if (!reserve(ITEM_SIZE + BLOCK))
		return -ENOSPC;
	if (symlink(target.c_str(), local(path).c_str()) != 0)
	{
		const int error = errno;
		reserve(-ITEM_SIZE - int64_t(BLOCK));
		return -error;
	}
	setAttributes(local(path), { 0755, uid, gid, {} });
	return 0;
}

int WritableVolume::remove(const std::string& path, bool directory)
{
	struct stat st;
	if (lstat(local(path).c_str(), &st) != 0 || (directory ? rmdir(local(path).c_str()) : unlink(local(path).c_str())) != 0)
		return -errno;
	int64_t size = ITEM_SIZE;
	if (directory || st.st_nlink <= 1)
	{
		size += directory ? 0 : roundUp(st.st_size);
		// an open file keeps what it needs
		m_originals.erase(st.st_ino);
		m_attributes.erase(st.st_ino);
	}
	reserve(-size);
	return 0;
}

int WritableVolume::rename(const std::string& from, const std::string& to)
{
	struct stat source, replaced;
	if (lstat(local(from).c_str(), &source) != 0)
		return -errno;
	const bool replaces = lstat(local(to).c_str(), &replaced) == 0 && replaced.st_ino != source.st_ino;
	if (::rename(local(from).c_str(), local(to).c_str()) != 0)
		return -errno;
	int64_t size = 0;
	if (replaces && (S_ISDIR(replaced.st_mode) || replaced.st_nlink <= 1))
	{
		size = ITEM_SIZE + (S_ISDIR(replaced.st_mode) ? 0 : roundUp(replaced.st_size));
		m_originals.erase(replaced.st_ino);
		m_attributes.erase(replaced.st_ino);
	}
	reserve(-size);
	return 0;
}

int WritableVolume::hardLink(const std::string& from, const std::string& to)
{
	struct stat st;
	if (lstat(local(from).c_str(), &st) != 0)
		return -errno;
	// the volume that is written has a copy for each name
	if (!reserve(ITEM_SIZE + roundUp(st.st_size)))
		return -ENOSPC;
	if (link(local(from).c_str(), local(to).c_str()) != 0)
	{
		const int error = errno;
		reserve(-ITEM_SIZE - roundUp(st.st_size));
		return -error;
	}
	return 0;
}

int WritableVolume::setMode(const std::string& path, mode_t mode)
{
	Attributes* known = attributes(path);
	if (known == nullptr)
		return -errno;
	known->mode = mode;
	m_changed = true;
	return 0;
}

int WritableVolume::setOwner(const std::string& path, uid_t uid, gid_t gid)
{
	Attributes* known = attributes(path);
	if (known == nullptr)
		return -errno;
	known->uid = uid == uid_t(-1) ? known->uid : uid;
	known->gid = gid == gid_t(-1) ? known->gid : gid;
	m_changed = true;
	return 0;
}

int WritableVolume::setTimes(const std::string& path, const struct timespec times[2])
{
	m_changed = true;
	return result(utimensat(AT_FDCWD, local(path).c_str(), times, AT_SYMLINK_NOFOLLOW));
}

int WritableVolume::setAttribute(const std::string& path, const std::string& name, const void* value, size_t size, int options)
{
	Attributes* known = attributes(path);
	if (known == nullptr)
		return -errno;
	const auto before = known->extended.find(name);
	const bool exists = before != known->extended.end();
	if (options & (exists ? XATTR_CREATE : XATTR_REPLACE))
		return exists ? -EEXIST : -ENOATTR;
	if (!reserve(int64_t(size) + (exists ? -int64_t(before->second.size()) : 512)))
		return -ENOSPC;
	const uint8_t* bytes = static_cast<const uint8_t*>(value);
	known->extended[name].assign(bytes, bytes + size);
	return 0;
}

int WritableVolume::removeAttribute(const std::string& path, const std::string& name)
{
	Attributes* known = attributes(path);
	if (known == nullptr)
		return -errno;
	m_changed = true;
	return known->extended.erase(name) != 0 ? 0 : -ENOATTR;
}

int WritableVolume::getAttribute(const std::string& path, const std::string& name, std::vector<uint8_t>& value)
{
	Attributes* known = attributes(path);
	if (known == nullptr)
		return -errno;
	const auto attribute = known->extended.find(name);
	if (attribute == known->extended.end())
		return -ENOATTR;
	value = attribute->second;
	return 0;
}

int WritableVolume::listAttributes(const std::string& path, std::vector<std::string>& names)
{
	Attributes* known = attributes(path);
	if (known == nullptr)
		return -errno;
	for (const auto& attribute : known->extended)
		names.push_back(attribute.first);
	return 0;
}
