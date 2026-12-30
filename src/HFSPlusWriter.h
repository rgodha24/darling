#ifndef HFSPLUSWRITER_H
#define HFSPLUSWRITER_H
#include <functional>
#include <map>
#include <stdint.h>
#include <string>
#include <sys/stat.h>
#include <vector>

// Writes a new HFS+ (or, for case-sensitive names, HFSX) volume with a copy of the given files. All files are contiguous and every
// structure is complete before it is written, so that nothing in the volume is ever changed. The layout is that of Apple's
// Technical Note TN1150.
class HFSPlusWriter
{
public:
	struct Options
	{
		std::string volumeName;            // UTF-8
		bool caseSensitive = false;
		bool journaled = false;
		// If the files do not have the attributes that they should have in the volume, these change what is known about one and give all
		// its extended attributes
		std::function<void(struct stat&)> present;
		std::function<std::map<std::string, std::vector<uint8_t>>(const struct stat&)> extendedAttributes;
	};

	explicit HFSPlusWriter(const Options& options);
	~HFSPlusWriter();

	// Adds the item at path, and all that is in it, to the root of the volume.
	void addItem(const std::string& path);
	// Adds what is in the directory at path to the root of the volume, which gets the attributes of the directory too.
	void addContents(const std::string& path);

	// The size in bytes of the smallest volume that holds the items.
	uint64_t minimumSize();
	// Writes a volume of size bytes, a multiple of 4096, at offset in the file, whose range has to be zeros or a hole.
	// Throws an io_error with the text to show, like the other functions, also if the items do not fit.
	void write(int fd, uint64_t offset, uint64_t size);

private:
	struct Item;
	struct Attribute;
	struct Fork;

	uint32_t addJournalFile(const char* name, uint64_t size);
	void add(const std::string& path, uint32_t parent, bool contentsOnly);
	void readAttributes(Item& item, bool link);
	void prepare();
	std::vector<uint8_t> catalog(uint32_t firstBlock);
	std::vector<uint8_t> attributes(uint32_t firstBlock);
	void copyFile(int fd, uint64_t offset, const Item& item);

	Options m_options;
	std::vector<Item> m_items;             // the root folder is the first one
	uint32_t m_nextID;
	uint64_t m_dataBlocks;                 // of all forks
	uint32_t m_nodeSize;                   // of the catalog and the attributes
	uint64_t m_catalogSize, m_attributesSize;
	uint32_t m_journalInfoID, m_journalID; // 0 without a journal
	bool m_prepared;
};

#endif
