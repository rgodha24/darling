#ifndef PACKAGE_H
#define PACKAGE_H
#include <map>
#include <memory>
#include <regex.h>
#include <stdint.h>
#include <string>
#include <sys/stat.h>
#include <vector>

// Making and taking apart flat packages, for pkgbuild, productbuild, productsign and pkgutil. A flat package is a XAR archive. In that of a component
// are the files PackageInfo, Bom, Payload and Scripts, the last two of them compressed cpio archives; that of a product has Distribution and a
// directory like this for each component. Failures are std::runtime_error with the text to show.

[[noreturn]] void failWithErrno(const std::string& path);
std::string readFile(const std::string& path);
void writeFile(const std::string& path, const std::string& content);
std::string absolutePath(const std::string& path);
std::vector<std::string> directoryContents(const std::string& path);
std::string xmlEscape(const std::string& text);

// A directory that is removed at the end, also of the program by a signal
class TemporaryDirectory
{
public:
	TemporaryDirectory();
	~TemporaryDirectory();
	const std::string& path() const { return m_path; }
private:
	std::string m_path;
};

enum class Ownership { Recommended, Preserve, PreserveOther };

// The files that a component installs, in the order of the archive: "." and then what is below it
class Payload
{
public:
	Payload(Ownership ownership, bool attributes) : m_ownership(ownership), m_attributes(attributes) {}
	~Payload();
	// Paths below the root that match an extended regular expression are left out
	void addFilter(const std::string& expression);
	// Adds a directory as the root of the payload, or one item with this name at the root
	void addRoot(const std::string& path);
	void addItem(const std::string& path, const std::string& name);

	void writeArchive(const std::string& path) const;
	void writeBom(const std::string& path) const;
	size_t count() const { return m_entries.size(); }
	uint64_t kilobytes() const;

private:
	struct Entry
	{
		std::string source, name;      // the name starts with "."
		struct stat st;
		std::string link;
		uint32_t checksum;
		std::string content;           // of a file that is made here, whose source is empty
	};
	void add(const std::string& source, const std::string& name);
	void addAttributes(const Entry& entry);

	Ownership m_ownership;
	bool m_attributes;
	std::vector<regex_t> m_filters;
	std::vector<Entry> m_entries;
};

// Packs the content of a directory into a compressed cpio archive, like the one of scripts
void archiveDirectory(const std::string& directory, const std::string& path);
// Unpacks a cpio archive, compressed with gzip, bzip2, XZ or in the pbzx format, into a new directory
void extractArchive(const std::string& path, const std::string& directory);
// The names in such an archive
std::vector<std::string> listArchive(const std::string& path);

class SigningIdentity;
// Which of the archives in a package are directories in the expanded one
enum class Archives { None, Scripts, ScriptsAndPayloads };
// Makes the flat package at path from a directory with its parts. Archives that are directories there are packed first.
void flattenPackage(const std::string& directory, const std::string& path, Archives directories, const SigningIdentity* identity);
// The reverse, into a directory that must not exist. Checks the checksums of all that it extracts.
void expandPackage(const std::string& path, const std::string& directory, Archives unpacked);
// The files of a flat package with this last component, extracted into a directory; the paths in the package are the keys and those of the files the values
std::map<std::string, std::string> extractFiles(const std::string& path, const std::string& name, const std::string& directory);
// Writes the package again with a signature, or with another one
void signPackage(const std::string& source, const std::string& path, const SigningIdentity& identity);

#endif
