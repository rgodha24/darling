#include "Package.h"
#include "PackageSignature.h"
#include "archive/FileReader.h"
#include "archive/PbzxReader.h"

#include <algorithm>
#include <archive.h>
#include <archive_entry.h>
#include <copyfile.h>
#include <cstring>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <fstream>
#include <ftw.h>
#include <limits.h>
#include <spawn.h>
#include <sstream>
#include <stdexcept>
#include <sys/wait.h>
#include <sys/xattr.h>
#include <unistd.h>
#include <xar/xar.h>

extern "C" char** environ;

void failWithErrno(const std::string& path)
{
	throw std::runtime_error(path + ": " + strerror(errno));
}

std::string readFile(const std::string& path)
{
	std::ifstream file(path, std::ios::binary);
	std::stringstream content;
	if (!file)
		failWithErrno(path);
	content << file.rdbuf();
	return content.str();
}

void writeFile(const std::string& path, const std::string& content)
{
	std::ofstream file(path, std::ios::binary | std::ios::trunc);
	file << content;
	file.close();
	if (!file)
		failWithErrno(path);
}

std::string xmlEscape(const std::string& text)
{
	std::string result;
	for (char c : text)
		result += c == '&' ? "&amp;" : c == '<' ? "&lt;" : c == '>' ? "&gt;" : c == '"' ? "&quot;" : std::string(1, c);
	return result;
}

std::string absolutePath(const std::string& path)
{
	if (path[0] == '/')
		return path;
	char current[PATH_MAX];
	if (getcwd(current, sizeof(current)) == nullptr)
		failWithErrno(".");
	return std::string(current) + "/" + path;
}

std::vector<std::string> directoryContents(const std::string& path)
{
	std::vector<std::string> names;
	DIR* directory = opendir(path.c_str());
	if (directory == nullptr)
		failWithErrno(path);
	while (const struct dirent* entry = readdir(directory))
	{
		if (strcmp(entry->d_name, ".") != 0 && strcmp(entry->d_name, "..") != 0)
			names.push_back(entry->d_name);
	}
	closedir(directory);
	std::sort(names.begin(), names.end());
	return names;
}

/* ---- temporary files ---- */

TemporaryDirectory::TemporaryDirectory()
{
	const char* parent = getenv("TMPDIR");
	m_path = std::string(parent != nullptr && *parent ? parent : "/tmp") + "/pkg.XXXXXX";
	if (mkdtemp(&m_path[0]) == nullptr)
		failWithErrno(m_path);
}

TemporaryDirectory::~TemporaryDirectory()
{
	nftw(m_path.c_str(), [](const char* path, const struct stat*, int type, struct FTW*) {
		if (type == FTW_DNR)
			chmod(path, 0700);
		return remove(path);
	}, 16, FTW_DEPTH | FTW_PHYS);
}

/* ---- the payload ---- */

// The checksum of cksum(1), which the bill of materials has for files and links
class Checksum
{
public:
	void add(const void* data, size_t size)
	{
		const uint8_t* bytes = static_cast<const uint8_t*>(data);
		for (size_t i = 0; i < size; i++)
			addByte(bytes[i]);
		m_size += size;
	}
	uint32_t finish()
	{
		for (uint64_t size = m_size; size != 0; size >>= 8)
			addByte(uint8_t(size));
		return ~m_value;
	}
private:
	void addByte(uint8_t byte)
	{
		static const std::vector<uint32_t> table = [] {
			std::vector<uint32_t> values(256);
			for (uint32_t i = 0; i < 256; i++)
			{
				uint32_t value = i << 24;
				for (int bit = 0; bit < 8; bit++)
					value = value << 1 ^ (value & 0x80000000 ? 0x04c11db7 : 0);
				values[i] = value;
			}
			return values;
		}();
		m_value = m_value << 8 ^ table[(m_value >> 24 ^ byte) & 0xff];
	}
	uint32_t m_value = 0;
	uint64_t m_size = 0;
};

template <typename F> static void readBlocks(const std::string& path, F work)
{
	const int fd = open(path.c_str(), O_RDONLY | O_NOFOLLOW);
	if (fd < 0)
		failWithErrno(path);
	std::vector<char> buffer(256 * 1024);
	ssize_t size;
	while ((size = read(fd, buffer.data(), buffer.size())) > 0)
		work(buffer.data(), size_t(size));
	const int error = errno;
	close(fd);
	errno = error;
	if (size < 0)
		failWithErrno(path);
}

Payload::~Payload()
{
	for (regex_t& filter : m_filters)
		regfree(&filter);
}

void Payload::addFilter(const std::string& expression)
{
	regex_t filter;
	const int error = regcomp(&filter, expression.c_str(), REG_EXTENDED | REG_NOSUB);
	if (error != 0)
	{
		char message[256];
		regerror(error, &filter, message, sizeof(message));
		throw std::runtime_error("invalid filter " + expression + ": " + message);
	}
	m_filters.push_back(filter);
}

void Payload::addRoot(const std::string& path)
{
	struct stat st;
	if (stat(path.c_str(), &st) != 0)
		failWithErrno(path);
	if (!S_ISDIR(st.st_mode))
	{
		errno = ENOTDIR;
		failWithErrno(path);
	}
	add(path + "/.", ".");
}

void Payload::addItem(const std::string& path, const std::string& name)
{
	if (m_entries.empty())
	{
		Entry root = {};
		root.name = ".";
		root.st.st_mode = S_IFDIR | 0755;
		root.st.st_mtime = time(nullptr);
		root.st.st_uid = m_ownership == Ownership::Recommended ? 0 : getuid();
		root.st.st_gid = m_ownership == Ownership::Recommended ? 0 : getgid();
		m_entries.push_back(root);
	}
	add(path, "./" + name);
}

void Payload::add(const std::string& source, const std::string& name)
{
	for (const regex_t& filter : m_filters)
	{
		if (name != "." && regexec(&filter, name.c_str() + 1, 0, nullptr, 0) == 0)
			return;
	}
	if (name.find_first_of("\t\n") != std::string::npos)
		throw std::runtime_error(source + ": a tab or a line break in a name cannot be listed in the bill of materials");

	Entry entry = {};
	entry.source = source;
	entry.name = name;
	if (lstat(source.c_str(), &entry.st) != 0)
		failWithErrno(source);
	if (m_ownership == Ownership::Recommended || (m_ownership == Ownership::PreserveOther && entry.st.st_uid == getuid()))
		entry.st.st_uid = entry.st.st_gid = 0;

	if (S_ISLNK(entry.st.st_mode))
	{
		char target[PATH_MAX];
		const ssize_t length = readlink(source.c_str(), target, sizeof(target));
		if (length < 0)
			failWithErrno(source);
		entry.link.assign(target, length);
		Checksum checksum;
		checksum.add(target, length);
		entry.checksum = checksum.finish();
	}
	else if (S_ISREG(entry.st.st_mode))
	{
		Checksum checksum;
		readBlocks(source, [&](const char* data, size_t size) { checksum.add(data, size); });
		entry.checksum = checksum.finish();
	}
	else if (!S_ISDIR(entry.st.st_mode))
		throw std::runtime_error(source + ": not a file, a directory or a symbolic link");
	m_entries.push_back(entry);
	if (m_attributes && name != ".")
		addAttributes(entry);

	if (S_ISDIR(entry.st.st_mode))
	{
		for (const std::string& child : directoryContents(source))
			add(source + "/" + child, name + "/" + child);
	}
}

// Extended attributes are in the archive as an AppleDouble file next to the one they belong to, as copyfile(3) and the system's archivers keep them
void Payload::addAttributes(const Entry& entry)
{
	if (listxattr(entry.source.c_str(), nullptr, 0, XATTR_NOFOLLOW) <= 0)
		return;
	TemporaryDirectory directory;
	const std::string packed = directory.path() + "/attributes";
	if (copyfile(entry.source.c_str(), packed.c_str(), nullptr, COPYFILE_XATTR | COPYFILE_PACK | COPYFILE_NOFOLLOW) != 0)
		failWithErrno(entry.source);

	Entry attributes = entry;
	const size_t slash = entry.name.rfind('/');
	attributes.name = entry.name.substr(0, slash + 1) + "._" + entry.name.substr(slash + 1);
	attributes.source.clear();
	attributes.link.clear();
	attributes.content = readFile(packed);
	attributes.st.st_mode = S_IFREG | (entry.st.st_mode & 0666);
	attributes.st.st_size = attributes.content.size();
	Checksum checksum;
	checksum.add(attributes.content.data(), attributes.content.size());
	attributes.checksum = checksum.finish();
	m_entries.push_back(attributes);
}

uint64_t Payload::kilobytes() const
{
	uint64_t total = 0;
	for (const Entry& entry : m_entries)
		total += S_ISREG(entry.st.st_mode) ? entry.st.st_size : 0;
	return (total + 1023) / 1024;
}

typedef std::unique_ptr<struct archive, int (*)(struct archive*)> ArchivePointer;

static void checkArchive(int result, struct archive* archive)
{
	if (result < ARCHIVE_WARN)
		throw std::runtime_error(archive_error_string(archive));
}

static ArchivePointer newCpioArchive(const std::string& path)
{
	ArchivePointer writer(archive_write_new(), archive_write_free);
	checkArchive(archive_write_set_format_cpio(writer.get()), writer.get());
	checkArchive(archive_write_add_filter_gzip(writer.get()), writer.get());
	checkArchive(archive_write_open_filename(writer.get(), path.c_str()), writer.get());
	return writer;
}

void Payload::writeArchive(const std::string& path) const
{
	ArchivePointer writer = newCpioArchive(path);
	auto write = [&writer](const char* data, size_t size) {
		if (archive_write_data(writer.get(), data, size) != ssize_t(size))
			throw std::runtime_error(archive_error_string(writer.get()));
	};
	std::unique_ptr<struct archive_entry, void (*)(struct archive_entry*)> header(archive_entry_new(), archive_entry_free);
	for (const Entry& entry : m_entries)
	{
		archive_entry_clear(header.get());
		archive_entry_copy_stat(header.get(), &entry.st);
		archive_entry_copy_pathname(header.get(), entry.name.c_str());
		// each file has its own content, also one of several hard links
		archive_entry_set_nlink(header.get(), S_ISDIR(entry.st.st_mode) ? 2 : 1);
		if (S_ISLNK(entry.st.st_mode))
			archive_entry_copy_symlink(header.get(), entry.link.c_str());
		if (!S_ISREG(entry.st.st_mode))
			archive_entry_set_size(header.get(), 0);
		checkArchive(archive_write_header(writer.get(), header.get()), writer.get());
		if (S_ISREG(entry.st.st_mode))
		{
			if (entry.source.empty())
				write(entry.content.data(), entry.content.size());
			else
				readBlocks(entry.source, write);
		}
	}
	checkArchive(archive_write_close(writer.get()), writer.get());
}

void Payload::writeBom(const std::string& path) const
{
	const std::string list = path + ".list";
	std::stringstream text;
	for (const Entry& entry : m_entries)
	{
		text << entry.name << '\t' << std::oct << entry.st.st_mode << std::dec << '\t' << entry.st.st_uid << '/' << entry.st.st_gid << '\t' << entry.st.st_mtime;
		if (S_ISREG(entry.st.st_mode))
			text << '\t' << entry.st.st_size << '\t' << entry.checksum;
		else if (S_ISLNK(entry.st.st_mode))
			text << '\t' << entry.link.size() << '\t' << entry.checksum << '\t' << entry.link;
		text << '\n';
	}
	writeFile(list, text.str());

	char* const arguments[] = { (char*) "mkbom", (char*) "-i", (char*) list.c_str(), (char*) path.c_str(), nullptr };
	pid_t pid;
	int status;
	const int error = posix_spawn(&pid, "/usr/bin/mkbom", nullptr, nullptr, arguments, environ);
	if (error != 0)
		throw std::runtime_error(std::string("/usr/bin/mkbom: ") + strerror(error));
	while (waitpid(pid, &status, 0) < 0 && errno == EINTR)
		;
	unlink(list.c_str());
	if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
		throw std::runtime_error("mkbom cannot make the bill of materials");
}

void archiveDirectory(const std::string& directory, const std::string& path)
{
	Payload scripts(Ownership::Recommended, false);
	scripts.addRoot(directory);
	scripts.writeArchive(path);
}

/* ---- unpacking ---- */

namespace
{
	struct Source
	{
		std::shared_ptr<Reader> reader;
		uint64_t offset;
		std::vector<char> buffer;
	};
}

template <typename F> static void readArchive(const std::string& path, F work)
{
	Source source = { std::shared_ptr<Reader>(new FileReader(path)), 0, std::vector<char>(256 * 1024) };
	if (PbzxReader::isPbzx(source.reader))
		source.reader.reset(new PbzxReader(source.reader));

	ArchivePointer reader(archive_read_new(), archive_read_free);
	checkArchive(archive_read_support_format_cpio(reader.get()), reader.get());
	checkArchive(archive_read_support_filter_gzip(reader.get()), reader.get());
	checkArchive(archive_read_support_filter_bzip2(reader.get()), reader.get());
	checkArchive(archive_read_support_filter_xz(reader.get()), reader.get());
	checkArchive(archive_read_open(reader.get(), &source, nullptr, [](struct archive* archive, void* data, const void** buffer) -> ssize_t {
		Source* source = static_cast<Source*>(data);
		try
		{
			const int32_t size = source->reader->read(source->buffer.data(), source->buffer.size(), source->offset);
			source->offset += std::max(size, 0);
			*buffer = source->buffer.data();
			return size;
		}
		catch (const std::exception& e)
		{
			archive_set_error(archive, EIO, "%s", e.what());
			return -1;
		}
	}, nullptr), reader.get());

	struct archive_entry* entry;
	int result;
	while ((result = archive_read_next_header(reader.get(), &entry)) != ARCHIVE_EOF)
	{
		checkArchive(result, reader.get());
		work(reader.get(), entry);
	}
}

void extractArchive(const std::string& path, const std::string& directory)
{
	const std::string archive = absolutePath(path);
	if (mkdir(directory.c_str(), 0755) != 0)
		failWithErrno(directory);
	char root[PATH_MAX];
	if (realpath(directory.c_str(), root) == nullptr)
		failWithErrno(directory);

	ArchivePointer writer(archive_write_disk_new(), archive_write_free);
	int flags = ARCHIVE_EXTRACT_PERM | ARCHIVE_EXTRACT_TIME | ARCHIVE_EXTRACT_SECURE_SYMLINKS | ARCHIVE_EXTRACT_SECURE_NODOTDOT;
	checkArchive(archive_write_disk_set_options(writer.get(), flags), writer.get());
	// the check for links looks at every part of a path, so go to the directory instead of putting it before the names
	const int before = open(".", O_RDONLY | O_CLOEXEC);
	if (before < 0 || chdir(root) != 0)
		failWithErrno(root);
	try
	{
		readArchive(archive, [&](struct archive* reader, struct archive_entry* entry) {
			std::string name = archive_entry_pathname(entry);
			while (!name.empty() && name[0] == '/')
				name.erase(0, 1);
			archive_entry_copy_pathname(entry, name.empty() ? "." : name.c_str());
			checkArchive(archive_write_header(writer.get(), entry), writer.get());
			const void* data;
			size_t size;
			int64_t offset;
			int result;
			while ((result = archive_read_data_block(reader, &data, &size, &offset)) != ARCHIVE_EOF)
			{
				checkArchive(result, reader);
				checkArchive(archive_write_data_block(writer.get(), data, size, offset), writer.get());
			}
			checkArchive(archive_write_finish_entry(writer.get()), writer.get());
		});
		checkArchive(archive_write_close(writer.get()), writer.get());
	}
	catch (...)
	{
		fchdir(before);
		close(before);
		throw;
	}
	fchdir(before);
	close(before);
}

std::vector<std::string> listArchive(const std::string& path)
{
	std::vector<std::string> names;
	readArchive(path, [&](struct archive*, struct archive_entry* entry) { names.push_back(archive_entry_pathname(entry)); });
	return names;
}

/* ---- XAR ---- */

typedef std::unique_ptr<std::remove_pointer<xar_t>::type, int (*)(xar_t)> XarPointer;

// What libxar said about the last failure
static thread_local std::string g_xarError;

static int32_t noteXarError(int32_t severity, int32_t, xar_errctx_t context, void*)
{
	if (severity >= XAR_SEVERITY_NONFATAL)
	{
		const char* text = xar_err_get_string(context);
		if (text != nullptr)
			g_xarError = text;
	}
	return 0;
}

static std::string xarError(const std::string& path)
{
	return path + ": " + (g_xarError.empty() ? "the archive cannot be read or written" : g_xarError);
}

static XarPointer openXar(const std::string& path, int flags)
{
	g_xarError.clear();
	if (flags == READ && access(path.c_str(), R_OK) != 0)
		failWithErrno(path);
	XarPointer archive(xar_open(path.c_str(), flags), xar_close);
	if (!archive)
		throw std::runtime_error(flags == READ ? path + ": not a flat package, or a damaged one" : xarError(path));
	xar_register_errhandler(archive.get(), noteXarError, nullptr);
	return archive;
}

static bool hasSuffix(const std::string& text, const std::string& suffix)
{
	return text.size() >= suffix.size() && text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

static void addToXar(xar_t archive, xar_file_t parent, const std::string& directory, Archives directories, const std::string& scratch)
{
	for (const std::string& name : directoryContents(directory))
	{
		std::string source = directory + "/" + name;
		struct stat st;
		if (lstat(source.c_str(), &st) != 0)
			failWithErrno(source);
		if (S_ISDIR(st.st_mode) && name == "Payload" && directories != Archives::ScriptsAndPayloads)
			throw std::runtime_error(source + ": is a directory, which only --flatten-full packs");
		if (S_ISDIR(st.st_mode) && (name == "Payload" || name == "Scripts"))
		{
			const std::string packed = scratch + "/packed";
			archiveDirectory(source, packed);
			source = packed;
			st.st_mode = S_IFREG;
		}
		// what is compressed already is stored as it is
		const bool stored = name == "Payload" || name == "Scripts";
		xar_opt_set(archive, XAR_OPT_COMPRESSION, stored ? XAR_OPT_VAL_NONE : XAR_OPT_VAL_GZIP);
		xar_file_t file = xar_add_frompath(archive, parent, name.c_str(), source.c_str());
		if (file == nullptr)
			throw std::runtime_error(xarError(source));
		if (S_ISDIR(st.st_mode))
			addToXar(archive, file, source, directories, scratch);
	}
}

// Writes a file next to its place and moves it there when it is complete
template <typename F> static void replaceFile(const std::string& path, F write)
{
	std::string temporary = path + ".XXXXXX";
	const int fd = mkstemp(&temporary[0]);
	if (fd < 0)
		failWithErrno(path);
	const mode_t mask = umask(0);
	umask(mask);
	fchmod(fd, 0666 & ~mask);
	close(fd);
	try
	{
		write(temporary);
		if (rename(temporary.c_str(), path.c_str()) != 0)
			failWithErrno(path);
	}
	catch (...)
	{
		unlink(temporary.c_str());
		throw;
	}
}

static void closeXar(XarPointer& archive, const std::string& path)
{
	if (xar_close(archive.release()) != 0 || !g_xarError.empty())
		throw std::runtime_error(xarError(path));
}

void flattenPackage(const std::string& directory, const std::string& path, Archives directories, const SigningIdentity* identity)
{
	TemporaryDirectory scratch;
	replaceFile(path, [&](const std::string& target) {
		XarPointer archive = openXar(target, WRITE);
		if (identity != nullptr)
			identity->sign(archive.get());
		addToXar(archive.get(), nullptr, directory, directories, scratch.path());
		closeXar(archive, path);
	});
}

// The path of a file in the archive, which must stay below the directory that it is extracted to
static std::string safePath(xar_file_t file)
{
	std::unique_ptr<char, void (*)(void*)> text(xar_get_path(file), free);
	const std::string path = text ? text.get() : "";
	std::stringstream parts(path);
	std::string part;
	bool safe = !path.empty() && path[0] != '/';
	while (std::getline(parts, part, '/'))
		safe = safe && !part.empty() && part != "." && part != "..";
	if (!safe)
		throw std::runtime_error("the package has a file with the path \"" + path + "\"");
	return path;
}

template <typename F> static void forEachFile(xar_t archive, F work)
{
	std::unique_ptr<std::remove_pointer<xar_iter_t>::type, void (*)(xar_iter_t)> iterator(xar_iter_new(), xar_iter_free);
	for (xar_file_t file = xar_file_first(archive, iterator.get()); file != nullptr; file = xar_file_next(iterator.get()))
	{
		std::unique_ptr<char, void (*)(void*)> type(xar_get_type(archive, file), free);
		work(file, safePath(file), std::string(type ? type.get() : ""));
	}
}

static void extractFile(xar_t archive, xar_file_t file, const std::string& path)
{
	g_xarError.clear();
	if (xar_extract_tofile(archive, file, path.c_str()) != 0 || !g_xarError.empty())
		throw std::runtime_error(xarError(path));
}

void expandPackage(const std::string& path, const std::string& target, Archives unpacked)
{
	const std::string directory = absolutePath(target);
	XarPointer archive = openXar(path, READ);
	if (mkdir(directory.c_str(), 0755) != 0)
		failWithErrno(target);
	std::vector<std::string> archives;
	forEachFile(archive.get(), [&](xar_file_t file, const std::string& name, const std::string& type) {
		const std::string to = directory + "/" + name;
		if (type == "directory")
		{
			if (mkdir(to.c_str(), 0755) != 0)
				failWithErrno(to);
			return;
		}
		if (type != "file" && type != "hardlink")
			throw std::runtime_error(path + ": " + name + " is not a file or a directory");
		extractFile(archive.get(), file, to);
		const std::string last = name.substr(name.rfind('/') + 1);
		if ((last == "Scripts" && unpacked != Archives::None) || (last == "Payload" && unpacked == Archives::ScriptsAndPayloads))
			archives.push_back(to);
	});
	for (const std::string& packed : archives)
	{
		const std::string moved = packed + ".archive";
		if (rename(packed.c_str(), moved.c_str()) != 0)
			failWithErrno(packed);
		extractArchive(moved, packed);
		unlink(moved.c_str());
	}
}

std::map<std::string, std::string> extractFiles(const std::string& path, const std::string& name, const std::string& directory)
{
	std::map<std::string, std::string> files;
	XarPointer archive = openXar(path, READ);
	forEachFile(archive.get(), [&](xar_file_t file, const std::string& inside, const std::string& type) {
		if (type == "directory" || (inside != name && !hasSuffix(inside, "/" + name)))
			return;
		std::string flat = inside;
		std::replace(flat.begin(), flat.end(), '/', '.');
		const std::string to = directory + "/" + flat;
		extractFile(archive.get(), file, to);
		files[inside] = to;
	});
	return files;
}

void signPackage(const std::string& source, const std::string& path, const SigningIdentity& identity)
{
	// the files are taken over as they are stored
	replaceFile(path, [&](const std::string& target) {
		XarPointer from = openXar(source, READ);
		XarPointer to = openXar(target, WRITE);
		identity.sign(to.get());
		std::map<std::string, xar_file_t> folders;
		forEachFile(from.get(), [&](xar_file_t file, const std::string& name, const std::string&) {
			const size_t slash = name.rfind('/');
			xar_file_t parent = slash == std::string::npos ? nullptr : folders[name.substr(0, slash)];
			xar_file_t copy = xar_add_from_archive(to.get(), parent, name.substr(slash == std::string::npos ? 0 : slash + 1).c_str(), from.get(), file);
			if (copy == nullptr)
				throw std::runtime_error(xarError(source));
			folders[name] = copy;
		});
		closeXar(to, path);
	});
}
