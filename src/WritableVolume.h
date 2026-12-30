#ifndef WRITABLEVOLUME_H
#define WRITABLEVOLUME_H
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <sys/stat.h>
#include <vector>
#include "DiskImage.h"

// Whether the changes of a mounted volume can be written back: it is an HFS+ or HFSX volume in an image that has the sectors of the disk
// and nothing else (UDRW). start and size are the place of the volume in the image.
bool isWritableImage(const DiskImage& image, uint64_t& start, uint64_t& size);

// The volume of an image while programs change it. The files are in a directory of their own: an empty one with the size and the attributes of
// each file of the volume, which gets the content when the file is written to. commit() makes a new volume of them. What commit() cannot
// write stays in the directory, so nothing is lost when the volume turns out to be too small.
// Functions that return int return 0 or a negative error number of Darwin.
class WritableVolume
{
public:
	struct OpenFile;

	WritableVolume(const DiskImage& image, const std::string& path);
	~WritableVolume();
	WritableVolume(const WritableVolume&) = delete;
	WritableVolume& operator=(const WritableVolume&) = delete;

	int commit();
	// The size of the smallest image that holds the files, and the same image with another size. These throw io_error.
	uint64_t minimumLength();
	void resize(uint64_t length);
	uint64_t freeBytes() const { return m_free; }

	int getattr(const std::string& path, const OpenFile* file, struct stat* st);
	int list(const std::string& path, const std::function<bool(const char*, const struct stat&)>& entry);
	int readLink(const std::string& path, char* buffer, size_t size);
	int open(const std::string& path, OpenFile** file);
	int create(const std::string& path, mode_t mode, uid_t uid, gid_t gid, OpenFile** file);
	int read(OpenFile* file, char* buffer, size_t size, off_t offset);
	int write(OpenFile* file, const char* buffer, size_t size, off_t offset);
	void close(OpenFile* file);
	int truncate(const std::string& path, OpenFile* file, off_t size);
	int makeDirectory(const std::string& path, mode_t mode, uid_t uid, gid_t gid);
	int makeLink(const std::string& target, const std::string& path, uid_t uid, gid_t gid);
	int remove(const std::string& path, bool directory);
	int rename(const std::string& from, const std::string& to);
	int hardLink(const std::string& from, const std::string& to);
	int setMode(const std::string& path, mode_t mode);
	int setOwner(const std::string& path, uid_t uid, gid_t gid);
	int setTimes(const std::string& path, const struct timespec times[2]);
	int setAttribute(const std::string& path, const std::string& name, const void* value, size_t size, int options);
	int removeAttribute(const std::string& path, const std::string& name);
	int getAttribute(const std::string& path, const std::string& name, std::vector<uint8_t>& value);
	int listAttributes(const std::string& path, std::vector<std::string>& names);

private:
	struct Original;
	// Kept apart from the files, which always belong to this user, who can always read and write them. The host does not have extended
	// attributes for symbolic links, and little room for those of files.
	struct Attributes
	{
		mode_t mode;
		uid_t uid;
		gid_t gid;
		std::map<std::string, std::vector<uint8_t>> extended;
	};

	std::string local(const std::string& path) const { return m_directory + path; }
	void writeImage(uint64_t length);
	void populate(const std::string& path);
	void fetch(Original& original, int fd);
	void fetchAll(const std::string& directory);
	bool reserve(int64_t bytes);
	void setAttributes(const std::string& local, const Attributes& attributes);
	Attributes* attributes(const std::string& path);
	void present(struct stat& st) const;

	DiskImage m_image;
	std::string m_path, m_directory;
	uint64_t m_start, m_size;
	int64_t m_free;
	bool m_changed;
	std::map<ino_t, std::shared_ptr<Original>> m_originals; // of files whose content is still in the image only
	std::map<ino_t, Attributes> m_attributes;
};

#endif
