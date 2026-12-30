#include "HFSPlusWriter.h"
#include "HFSNames.h"
#include "be.h"
#include "exceptions.h"
#include "hfsplus.h"
#include "unichar.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>

typedef std::vector<uint8_t> Bytes;

static const uint32_t BLOCK_SIZE = 4096;
static const uint32_t EXTENTS_NODE_SIZE = 4096;
static const uint32_t MAX_BLOCKS = UINT32_MAX - 1;
static const uint32_t ATTRIBUTE_BLOCKS_LIMIT = 128 * 1024 * 1024 / BLOCK_SIZE;

// record flags and B-tree attributes of TN1150
static const uint16_t THREAD_EXISTS = 0x0002, HAS_ATTRIBUTES = 0x0004;
static const uint32_t BIG_KEYS = 0x2, VARIABLE_INDEX_KEYS = 0x4;
static const uint32_t VOLUME_UNMOUNTED = 0x100, VOLUME_JOURNALED = 0x2000;
static const uint32_t JOURNAL_IN_VOLUME = 0x1, JOURNAL_NEEDS_INIT = 0x2;
static const uint32_t JOURNAL_SIZE = 512 * 1024;

static const char FINDER_INFO[] = "com.apple.FinderInfo", RESOURCE_FORK[] = "com.apple.ResourceFork", DECMPFS[] = "com.apple.decmpfs";

struct HFSPlusWriter::Attribute
{
	std::vector<unichar> name;
	Bytes data;
	uint32_t block;                        // if it is not inline, relative to the first one of all forks
};

struct HFSPlusWriter::Item
{
	std::string path;
	uint32_t id, parent, valence;
	std::vector<unichar> name;
	struct stat st;
	Bytes content;                         // of a symbolic link, which is written like a file
	Bytes resourceFork;
	uint8_t finderInfo[32];
	std::vector<Attribute> attributes;
	uint32_t dataBlock, resourceBlock;     // relative to the first one of all forks
	bool made;                             // by this code, with the bytes of content and then zeros

	bool isDirectory() const { return S_ISDIR(st.st_mode); }
	bool isLink() const { return S_ISLNK(st.st_mode); }
	uint64_t size() const { return isDirectory() ? 0 : isLink() ? content.size() : st.st_size; }
};

static io_error failure(const std::string& path, int error)
{
	return io_error(path + ": " + strerror(error));
}

static uint64_t blocksFor(uint64_t bytes)
{
	return (bytes + BLOCK_SIZE - 1) / BLOCK_SIZE;
}

static uint32_t hfsTime(const struct timespec& time)
{
	// seconds since 1904; what is out of range becomes the nearest time that there is
	const int64_t seconds = int64_t(time.tv_sec) + 2082844800;
	return uint32_t(std::max<int64_t>(0, std::min<int64_t>(seconds, UINT32_MAX)));
}

// The name in the form of the catalog: big-endian UTF-16, decomposed. What is a colon in a path is a slash in the volume.
static std::vector<unichar> catalogName(const std::string& name, const std::string& path)
{
	std::string text;
	if (!DecomposeHFSName(name, text))
		throw failure(path, EILSEQ);
	std::replace(text.begin(), text.end(), ':', '/');
	std::vector<unichar> units(255);
	const size_t length = StringToUnichar(text, units.data(), units.size());
	if (length > units.size())
		throw failure(path, ENAMETOOLONG);
	units.resize(length);
	return units;
}

template <typename T> static void append(Bytes& bytes, const T& value, size_t size = sizeof(T))
{
	const uint8_t* data = reinterpret_cast<const uint8_t*>(&value);
	bytes.insert(bytes.end(), data, data + size);
}

/* ---- B-trees ---- */

namespace
{
	struct Record
	{
		Bytes key;                         // with its length
		Bytes data;

		size_t size() const { return key.size() + data.size(); }
	};
}

static void put16(Bytes& bytes, size_t offset, uint16_t value)
{
	bytes[offset] = value >> 8;
	bytes[offset + 1] = uint8_t(value);
}

// A node with the given records; its links are added later.
static Bytes treeNode(uint32_t nodeSize, NodeKind kind, uint8_t height, const std::vector<Record>& records)
{
	Bytes node(nodeSize);
	BTNodeDescriptor descriptor = {};
	size_t offset = sizeof(descriptor), index = nodeSize;

	descriptor.kind = kind;
	descriptor.height = height;
	descriptor.numRecords = htobe16(records.size());
	memcpy(node.data(), &descriptor, sizeof(descriptor));
	for (const Record& record : records)
	{
		put16(node, index -= 2, offset);
		std::copy(record.key.begin(), record.key.end(), node.begin() + offset);
		std::copy(record.data.begin(), record.data.end(), node.begin() + offset + record.key.size());
		offset += record.size();
	}
	put16(node, index - 2, offset);
	return node;
}

// A whole B-tree file: the header node, then the leaves with the sorted records, then the index nodes of each level.
static Bytes tree(uint32_t nodeSize, uint16_t maxKeyLength, uint32_t attributes, KeyCompareType compareType, std::vector<Record> records)
{
	std::vector<Bytes> nodes(1);
	BTHeaderRec header = {};
	uint32_t depth = 0;

	header.leafRecords = htobe32(records.size());
	while (!records.empty())
	{
		std::vector<Record> level, node;
		const size_t first = nodes.size();
		size_t used = 0;
		auto finish = [&] {
			Record parent;
			parent.key = node.front().key;
			append(parent.data, uint32_t(htobe32(nodes.size())));
			level.push_back(parent);
			nodes.push_back(treeNode(nodeSize, depth == 0 ? NodeKind::kBTLeafNode : NodeKind::kBTIndexNode, depth + 1, node));
			node.clear();
			used = 0;
		};
		for (Record& record : records)
		{
			// the records, an offset for each and one for the free space
			if (!node.empty() && sizeof(BTNodeDescriptor) + used + record.size() + 2 * (node.size() + 2) > nodeSize)
				finish();
			used += record.size();
			node.push_back(std::move(record));
		}
		finish();

		for (size_t i = first; i < nodes.size(); i++)
		{
			BTNodeDescriptor* descriptor = reinterpret_cast<BTNodeDescriptor*>(nodes[i].data());
			descriptor->fLink = htobe32(i + 1 < nodes.size() ? i + 1 : 0);
			descriptor->bLink = htobe32(i > first ? i - 1 : 0);
		}
		if (depth == 0)
		{
			header.firstLeafNode = htobe32(first);
			header.lastLeafNode = htobe32(nodes.size() - 1);
		}
		depth++;
		if (level.size() == 1)
		{
			header.rootNode = htobe32(first);
			break;
		}
		records = std::move(level);
	}

	const size_t mapSize = nodeSize - sizeof(BTNodeDescriptor) - sizeof(BTHeaderRec) - 128 - 4 * 2;
	const size_t perBlock = std::max<size_t>(1, BLOCK_SIZE / nodeSize);
	const size_t total = (nodes.size() + perBlock - 1) / perBlock * perBlock;
	if (total > mapSize * 8)
		throw io_error("Too many files for one volume");
	header.treeDepth = htobe16(depth);
	header.nodeSize = htobe16(nodeSize);
	header.maxKeyLength = htobe16(maxKeyLength);
	header.totalNodes = htobe32(total);
	header.freeNodes = htobe32(total - nodes.size());
	header.clumpSize = htobe32(std::max(nodeSize, BLOCK_SIZE));
	header.keyCompareType = compareType;
	header.attributes = htobe32(attributes);

	std::vector<Record> headerRecords(3);
	append(headerRecords[0].data, header);
	headerRecords[1].data.resize(128);
	headerRecords[2].data.resize(mapSize);
	for (size_t i = 0; i < nodes.size(); i++)
		headerRecords[2].data[i / 8] |= 0x80 >> (i % 8);
	nodes[0] = treeNode(nodeSize, NodeKind::kBTHeaderNode, 0, headerRecords);

	Bytes file;
	file.reserve(total * nodeSize);
	for (const Bytes& node : nodes)
		file.insert(file.end(), node.begin(), node.end());
	file.resize(total * nodeSize);
	return file;
}

/* ---- the files to copy ---- */

HFSPlusWriter::HFSPlusWriter(const Options& options)
	: m_options(options), m_nextID(kHFSFirstUserCatalogNodeID), m_dataBlocks(0), m_nodeSize(0), m_catalogSize(0), m_attributesSize(0), m_journalInfoID(0), m_journalID(0), m_prepared(false)
{
	Item root = {};
	root.id = kHFSRootFolderID;
	root.parent = kHFSRootParentID;
	root.name = catalogName(options.volumeName, options.volumeName);
	if (root.name.empty())
		throw io_error("The volume needs a name");
	root.st.st_mode = S_IFDIR | 0755;
	root.st.st_uid = getuid();
	root.st.st_gid = getgid();
	clock_gettime(CLOCK_REALTIME, &root.st.st_mtimespec);
	root.st.st_atimespec = root.st.st_ctimespec = root.st.st_birthtimespec = root.st.st_mtimespec;
	m_items.push_back(root);
	if (options.journaled)
	{
		m_journalID = addJournalFile(".journal", JOURNAL_SIZE);
		m_journalInfoID = addJournalFile(".journal_info_block", BLOCK_SIZE);
	}
}

// TN1150, "Journal": two hidden files, which the volume header leads to
uint32_t HFSPlusWriter::addJournalFile(const char* name, uint64_t size)
{
	Item item = {};
	item.path = name;
	item.name = catalogName(name, name);
	item.id = m_nextID++;
	item.parent = kHFSRootFolderID;
	item.st = m_items.front().st;
	item.st.st_mode = S_IFREG;
	item.st.st_uid = item.st.st_gid = 0;
	item.st.st_size = size;
	item.made = true;
	memcpy(item.finderInfo, "jrnlhfs+\x50\x00", 10); // type, creator, and the flags for an invisible file with a locked name
	m_items.front().valence++;
	m_items.push_back(item);
	return item.id;
}

HFSPlusWriter::~HFSPlusWriter()
{
}

void HFSPlusWriter::addItem(const std::string& path)
{
	add(path, kHFSRootFolderID, false);
}

void HFSPlusWriter::addContents(const std::string& path)
{
	add(path, kHFSRootFolderID, true);
}

static std::string lastComponent(std::string path)
{
	while (path.size() > 1 && path.back() == '/')
		path.pop_back();
	const size_t slash = path.rfind('/');
	return slash == std::string::npos || path.size() == 1 ? path : path.substr(slash + 1);
}

// What the system keeps about a volume at its root belongs to that volume and not to a copy of its files
static bool isVolumeMetadata(const std::string& name)
{
	return name == ".Trashes" || name == ".fseventsd" || name == ".Spotlight-V100";
}

void HFSPlusWriter::add(const std::string& path, uint32_t parent, bool contentsOnly)
{
	Item item = {};
	item.path = path;
	if ((contentsOnly ? stat(path.c_str(), &item.st) : lstat(path.c_str(), &item.st)) != 0)
		throw failure(path, errno);
	if (m_options.present)
		m_options.present(item.st);
	if (contentsOnly && !item.isDirectory())
		throw failure(path, ENOTDIR);
	if (!item.isDirectory() && !item.isLink() && !S_ISREG(item.st.st_mode))
		throw io_error(path + ": not a file, a directory or a symbolic link");

	if (item.isLink())
	{
		char target[PATH_MAX];
		const ssize_t length = readlink(path.c_str(), target, sizeof(target));
		if (length < 0)
			throw failure(path, errno);
		item.content.assign(target, target + length);
	}
	readAttributes(item, !contentsOnly);

	uint32_t id;
	if (contentsOnly)
	{
		Item& root = m_items.front();
		id = root.id;
		root.st = item.st;
		root.attributes = std::move(item.attributes);
		memcpy(root.finderInfo, item.finderInfo, sizeof(root.finderInfo));
	}
	else
	{
		id = m_nextID++;
		item.id = id;
		item.parent = parent;
		item.name = catalogName(lastComponent(path), path);
		// every folder comes before what is in it, and its ID is larger than those of the items before it
		auto folder = std::lower_bound(m_items.begin(), m_items.end(), parent, [](const Item& other, uint32_t wanted) { return other.id < wanted; });
		folder->valence++;
		m_items.push_back(item);
	}
	m_prepared = false;
	if (!item.isDirectory())
		return;

	std::vector<std::string> names;
	DIR* directory = opendir(path.c_str());
	if (directory == nullptr)
		throw failure(path, errno);
	errno = 0;
	while (const struct dirent* entry = readdir(directory))
	{
		const std::string name = entry->d_name;
		if (name != "." && name != ".." && !(contentsOnly && isVolumeMetadata(name)))
			names.push_back(name);
		errno = 0;
	}
	const int error = errno;
	closedir(directory);
	if (error != 0)
		throw failure(path, error);
	std::sort(names.begin(), names.end());
	for (const std::string& name : names)
		add(path + "/" + name, id, false);
}

static std::map<std::string, Bytes> extendedAttributes(const std::string& path, bool link)
{
	std::map<std::string, Bytes> attributes;
	const int options = link ? XATTR_NOFOLLOW : 0;
	ssize_t length = listxattr(path.c_str(), nullptr, 0, options);
	if (length < 0)
	{
		if (errno == ENOTSUP || errno == EPERM)
			return attributes;
		throw failure(path, errno);
	}
	std::vector<char> names(length);
	length = listxattr(path.c_str(), names.data(), names.size(), options);
	if (length < 0)
		throw failure(path, errno);
	for (const char* name = names.data(); name < names.data() + length; name += strlen(name) + 1)
	{
		const ssize_t size = getxattr(path.c_str(), name, nullptr, 0, 0, options);
		Bytes data(size > 0 ? size : 0);
		if (size < 0 || getxattr(path.c_str(), name, data.data(), data.size(), 0, options) != ssize_t(data.size()))
			throw failure(path + ": " + name, errno);
		attributes[name] = std::move(data);
	}
	return attributes;
}

void HFSPlusWriter::readAttributes(Item& item, bool link)
{
	for (auto& entry : m_options.extendedAttributes ? m_options.extendedAttributes(item.st) : extendedAttributes(item.path, link))
	{
		const std::string& name = entry.first;
		Bytes& data = entry.second;
		if (name == DECMPFS)
			continue; // the content is copied as it reads, not compressed
		if (name == FINDER_INFO)
			memcpy(item.finderInfo, data.data(), std::min(data.size(), sizeof(item.finderInfo)));
		else if (name == RESOURCE_FORK && !item.isDirectory())
			item.resourceFork = std::move(data);
		else
		{
			Attribute attribute = {};
			attribute.name = catalogName(name, item.path);
			if (attribute.name.size() > 127)
				throw failure(item.path + ": " + name, ENAMETOOLONG);
			for (unichar& unit : attribute.name)
			{
				if (unit == htobe16('/'))
					unit = htobe16(':'); // only file names swap these
			}
			if (blocksFor(data.size()) > ATTRIBUTE_BLOCKS_LIMIT)
				throw failure(item.path + ": " + name, E2BIG);
			attribute.data = std::move(data);
			item.attributes.push_back(attribute);
		}
	}
	std::sort(item.attributes.begin(), item.attributes.end(), [](const Attribute& a, const Attribute& b) {
		return CompareHFSNames(a.name.data(), a.name.size(), b.name.data(), b.name.size(), true) < 0;
	});
}

/* ---- the volume ---- */

static HFSPlusForkData forkData(uint64_t size, uint32_t block)
{
	HFSPlusForkData fork = {};
	const uint32_t blocks = blocksFor(size);
	fork.logicalSize = htobe64(size);
	fork.totalBlocks = htobe32(blocks);
	if (blocks != 0)
	{
		fork.extents[0].startBlock = htobe32(block);
		fork.extents[0].blockCount = htobe32(blocks);
	}
	return fork;
}

static Bytes catalogKey(uint32_t parent, const std::vector<unichar>& name)
{
	Bytes key;
	append(key, uint16_t(htobe16(4 + 2 + 2 * name.size())));
	append(key, uint32_t(htobe32(parent)));
	append(key, uint16_t(htobe16(name.size())));
	for (unichar unit : name)
		append(key, unit);
	return key;
}

// The largest attribute that is kept in the node: with its key, two of them have to fit
static size_t inlineLimit(uint32_t nodeSize)
{
	return (nodeSize - sizeof(BTNodeDescriptor) - 3 * 2) / 2 - sizeof(HFSPlusAttributeKey) - sizeof(HFSPlusAttributeDataInline) - 2;
}

std::vector<uint8_t> HFSPlusWriter::catalog(uint32_t firstBlock)
{
	struct Entry { const Item* item; bool thread; };
	std::vector<Entry> entries;
	static const std::vector<unichar> noName;

	for (const Item& item : m_items)
	{
		entries.push_back({ &item, false });
		entries.push_back({ &item, true });
	}
	auto compare = [this](const Entry& a, const Entry& b) {
		const uint32_t parentA = a.thread ? a.item->id : a.item->parent, parentB = b.thread ? b.item->id : b.item->parent;
		if (parentA != parentB)
			return parentA < parentB ? -1 : 1;
		const std::vector<unichar>& nameA = a.thread ? noName : a.item->name;
		const std::vector<unichar>& nameB = b.thread ? noName : b.item->name;
		return CompareHFSNames(nameA.data(), nameA.size(), nameB.data(), nameB.size(), m_options.caseSensitive);
	};
	std::sort(entries.begin(), entries.end(), [&](const Entry& a, const Entry& b) { return compare(a, b) < 0; });
	for (size_t i = 1; i < entries.size(); i++)
	{
		if (compare(entries[i - 1], entries[i]) == 0)
			throw io_error(entries[i].item->path + " and " + entries[i - 1].item->path + " have the same name in a volume that is not case-sensitive");
	}

	std::vector<Record> records;
	for (const Entry& entry : entries)
	{
		const Item& item = *entry.item;
		Record record;
		record.key = entry.thread ? catalogKey(item.id, noName) : catalogKey(item.parent, item.name);
		if (entry.thread)
		{
			HFSPlusCatalogThread thread = {};
			thread.recordType = be(item.isDirectory() ? RecordType::kHFSPlusFolderThreadRecord : RecordType::kHFSPlusFileThreadRecord);
			thread.parentID = htobe32(item.parent);
			thread.nodeName.length = htobe16(item.name.size());
			std::copy(item.name.begin(), item.name.end(), thread.nodeName.string);
			append(record.data, thread, offsetof(HFSPlusCatalogThread, nodeName) + 2 + 2 * item.name.size());
			records.push_back(record);
			continue;
		}

		HFSPlusBSDInfo permissions = {};
		permissions.ownerID = htobe32(item.st.st_uid);
		permissions.groupID = htobe32(item.st.st_gid);
		permissions.adminFlags = item.st.st_flags >> 16;
		permissions.ownerFlags = item.st.st_flags & 0xff & ~UF_COMPRESSED;
		permissions.fileMode = htobe16(item.st.st_mode);
		// the thread of a folder is a matter of course, only file records tell
		const uint16_t flags = (item.isDirectory() ? 0 : THREAD_EXISTS) | (item.attributes.empty() ? 0 : HAS_ATTRIBUTES);
		uint8_t finderInfo[32];
		memcpy(finderInfo, item.finderInfo, sizeof(finderInfo));
		if (item.st.st_flags & UF_HIDDEN)
			finderInfo[8] |= 0x40; // the invisible flag of Finder

		if (item.isDirectory())
		{
			HFSPlusCatalogFolder folder = {};
			folder.recordType = be(RecordType::kHFSPlusFolderRecord);
			folder.flags = htobe16(flags);
			folder.valence = htobe32(item.valence);
			folder.folderID = htobe32(item.id);
			folder.createDate = htobe32(hfsTime(item.st.st_birthtimespec));
			folder.contentModDate = htobe32(hfsTime(item.st.st_mtimespec));
			folder.attributeModDate = htobe32(hfsTime(item.st.st_ctimespec));
			folder.accessDate = htobe32(hfsTime(item.st.st_atimespec));
			folder.permissions = permissions;
			memcpy(&folder.userInfo, finderInfo, 16);
			memcpy(&folder.finderInfo, finderInfo + 16, 16);
			append(record.data, folder);
		}
		else
		{
			HFSPlusCatalogFile file = {};
			file.recordType = be(RecordType::kHFSPlusFileRecord);
			file.flags = htobe16(flags);
			file.fileID = htobe32(item.id);
			file.createDate = htobe32(hfsTime(item.st.st_birthtimespec));
			file.contentModDate = htobe32(hfsTime(item.st.st_mtimespec));
			file.attributeModDate = htobe32(hfsTime(item.st.st_ctimespec));
			file.accessDate = htobe32(hfsTime(item.st.st_atimespec));
			file.permissions = permissions;
			file.permissions.special.linkCount = htobe32(1);
			memcpy(&file.userInfo, finderInfo, 16);
			memcpy(&file.finderInfo, finderInfo + 16, 16);
			if (item.isLink())
			{
				file.userInfo.fileType = htobe32(kSymLinkFileType);
				file.userInfo.fileCreator = htobe32(kSymLinkCreator);
			}
			file.dataFork = forkData(item.size(), firstBlock + item.dataBlock);
			file.resourceFork = forkData(item.resourceFork.size(), firstBlock + item.resourceBlock);
			append(record.data, file);
		}
		records.push_back(record);
	}
	return tree(m_nodeSize, 516, BIG_KEYS | VARIABLE_INDEX_KEYS, m_options.caseSensitive ? KeyCompareType::kHFSBinaryCompare : KeyCompareType::kHFSCaseFolding, records);
}

std::vector<uint8_t> HFSPlusWriter::attributes(uint32_t firstBlock)
{
	std::vector<Record> records;
	for (const Item& item : m_items)
	{
		for (const Attribute& attribute : item.attributes)
		{
			Record record;
			append(record.key, uint16_t(htobe16(12 + 2 * attribute.name.size())));
			append(record.key, uint16_t(0));
			append(record.key, uint32_t(htobe32(item.id)));
			append(record.key, uint32_t(0));
			append(record.key, uint16_t(htobe16(attribute.name.size())));
			for (unichar unit : attribute.name)
				append(record.key, unit);
			if (attribute.data.size() <= inlineLimit(m_nodeSize))
			{
				HFSPlusAttributeDataInline data = {};
				data.recordType = htobe32(kHFSPlusAttrInlineData);
				data.attrSize = htobe32(attribute.data.size());
				append(record.data, data);
				record.data.insert(record.data.end(), attribute.data.begin(), attribute.data.end());
				if (record.data.size() % 2)
					record.data.push_back(0);
			}
			else
			{
				HFSPlusAttributeForkData data = {};
				data.recordType = htobe32(kHFSPlusAttrForkData);
				data.fork = forkData(attribute.data.size(), firstBlock + attribute.block);
				append(record.data, data);
			}
			records.push_back(record);
		}
	}
	return tree(m_nodeSize, 266, BIG_KEYS | VARIABLE_INDEX_KEYS, KeyCompareType::kHFSBinaryCompare, records);
}

// Gives every fork its place after the metadata, and finds the sizes of the B-trees, which do not depend on these places.
void HFSPlusWriter::prepare()
{
	if (m_prepared)
		return;
	// TN1150 has 4 to 32 KB; a map for more nodes than a large one describes would need nodes of its own
	m_nodeSize = m_items.size() > 100000 ? 32768 : 8192;
	uint64_t blocks = 0;
	auto place = [&blocks](uint64_t size) {
		const uint64_t block = blocks;
		blocks += blocksFor(size);
		if (blocks > MAX_BLOCKS)
			throw failure("The volume", EFBIG);
		return uint32_t(block);
	};
	for (Item& item : m_items)
	{
		item.dataBlock = place(item.size());
		item.resourceBlock = place(item.resourceFork.size());
		for (Attribute& attribute : item.attributes)
		{
			if (attribute.data.size() > inlineLimit(m_nodeSize))
				attribute.block = place(attribute.data.size());
		}
	}
	m_dataBlocks = blocks;
	m_catalogSize = catalog(0).size();
	m_attributesSize = attributes(0).size();
	m_prepared = true;
}

// The blocks before the forks of files, for a volume with this many blocks: the volume header, the allocation bitmap and the B-trees
static uint64_t metadataBlocks(uint64_t totalBlocks, uint64_t catalogSize, uint64_t attributesSize)
{
	return 1 + blocksFor((totalBlocks + 7) / 8) + blocksFor(EXTENTS_NODE_SIZE) + blocksFor(attributesSize) + blocksFor(catalogSize);
}

uint64_t HFSPlusWriter::minimumSize()
{
	prepare();
	// the last block has the other volume header
	uint64_t blocks = m_dataBlocks + 1;
	uint64_t total = blocks;
	while (total < blocks + metadataBlocks(total, m_catalogSize, m_attributesSize))
		total = blocks + metadataBlocks(total, m_catalogSize, m_attributesSize);
	return total * BLOCK_SIZE;
}

static void writeAt(int fd, const void* data, size_t size, uint64_t offset)
{
	const char* bytes = static_cast<const char*>(data);
	while (size != 0)
	{
		const ssize_t written = pwrite(fd, bytes, size, offset);
		if (written < 0 && errno == EINTR)
			continue;
		if (written <= 0)
			throw failure("Cannot write the image", written < 0 ? errno : EIO);
		bytes += written;
		size -= written;
		offset += written;
	}
}

void HFSPlusWriter::copyFile(int fd, uint64_t offset, const Item& item)
{
	const int source = open(item.path.c_str(), O_RDONLY | O_NOFOLLOW);
	if (source < 0)
		throw failure(item.path, errno);
	try
	{
		std::vector<char> buffer(1024 * 1024);
		uint64_t done = 0;
		while (done < item.size())
		{
			const ssize_t length = read(source, buffer.data(), std::min<uint64_t>(buffer.size(), item.size() - done));
			if (length < 0 && errno == EINTR)
				continue;
			if (length < 0)
				throw failure(item.path, errno);
			if (length == 0)
				throw io_error(item.path + ": the file was changed while it was copied");
			writeAt(fd, buffer.data(), length, offset + done);
			done += length;
		}
	}
	catch (...)
	{
		close(source);
		throw;
	}
	close(source);
}

void HFSPlusWriter::write(int fd, uint64_t offset, uint64_t size)
{
	prepare();
	const uint64_t totalBlocks = size / BLOCK_SIZE;
	if (totalBlocks > MAX_BLOCKS)
		throw failure("The volume", EFBIG);
	const uint64_t metadata = metadataBlocks(totalBlocks, m_catalogSize, m_attributesSize);
	const uint64_t used = metadata + m_dataBlocks + 1;
	if (used > totalBlocks)
		throw failure("The volume", ENOSPC);

	uint32_t block = 1;
	auto place = [&block](uint64_t bytes) {
		const HFSPlusForkData fork = forkData(bytes, block);
		block += blocksFor(bytes);
		return fork;
	};
	Bytes bitmap(blocksFor((totalBlocks + 7) / 8) * BLOCK_SIZE);
	const uint32_t bitmapBlock = block;
	HFSPlusVolumeHeader header = {};
	header.allocationFile = place(bitmap.size());
	const uint32_t extentsBlock = block;
	header.extentsFile = place(EXTENTS_NODE_SIZE);
	const uint32_t attributesBlock = block;
	header.attributesFile = place(m_attributesSize);
	const uint32_t catalogBlock = block;
	header.catalogFile = place(m_catalogSize);
	for (HFSPlusForkData* fork : { &header.allocationFile, &header.extentsFile, &header.attributesFile, &header.catalogFile })
		fork->clumpSize = htobe32(BLOCK_SIZE * 16);

	uint32_t folders = 0, files = 0;
	for (const Item& item : m_items)
		item.isDirectory() ? folders++ : files++;
	struct timespec now;
	clock_gettime(CLOCK_REALTIME, &now);
	header.signature = htobe16(m_options.caseSensitive ? HFSX_SIGNATURE : HFSP_SIGNATURE);
	header.version = htobe16(m_options.caseSensitive ? 5 : 4);
	header.attributes = htobe32(VOLUME_UNMOUNTED);
	memcpy(&header.lastMountedVersion, "10.0", 4);
	header.createDate = header.modifyDate = header.checkedDate = htobe32(hfsTime(now));
	header.fileCount = htobe32(files);
	header.folderCount = htobe32(folders - 1); // without the root folder
	header.blockSize = htobe32(BLOCK_SIZE);
	header.totalBlocks = htobe32(totalBlocks);
	header.freeBlocks = htobe32(totalBlocks - used);
	header.nextAllocation = htobe32(totalBlocks == used ? 1 : used - 1);
	header.rsrcClumpSize = header.dataClumpSize = htobe32(BLOCK_SIZE * 16);
	header.nextCatalogID = htobe32(m_nextID);
	header.writeCount = htobe32(1);
	header.encodingsBitmap = htobe64(1); // MacRoman
	arc4random_buf(&header.finderInfo[6], 8); // the identifier of the volume

	uint64_t journalBlock = 0;
	auto allocate = [&bitmap](uint64_t first, uint64_t end) {
		for (uint64_t i = first; i < end; i++)
			bitmap[i / 8] |= 0x80 >> (i % 8);
	};
	allocate(0, used - 1);
	allocate(totalBlocks - 1, totalBlocks);
	auto put = [&](const Bytes& bytes, uint32_t first) { writeAt(fd, bytes.data(), bytes.size(), offset + uint64_t(first) * BLOCK_SIZE); };
	put(bitmap, bitmapBlock);
	put(tree(EXTENTS_NODE_SIZE, 10, BIG_KEYS, KeyCompareType(0), {}), extentsBlock);
	put(attributes(block), attributesBlock);
	put(catalog(block), catalogBlock);

	for (const Item& item : m_items)
	{
		if (item.id == m_journalID && item.made)
			journalBlock = block + item.dataBlock;
		else if (item.made)
		{
			// the journal comes first, and has to be made ready by the system that mounts the volume to write to it
			Bytes info;
			append(info, uint32_t(htobe32(JOURNAL_IN_VOLUME | JOURNAL_NEEDS_INIT)));
			info.resize(4 + 32);
			append(info, uint64_t(htobe64(journalBlock * BLOCK_SIZE)));
			append(info, uint64_t(htobe64(JOURNAL_SIZE)));
			put(info, block + item.dataBlock);
			header.journalInfoBlock = htobe32(block + item.dataBlock);
			header.attributes = htobe32(VOLUME_UNMOUNTED | VOLUME_JOURNALED);
		}
		else if (item.isLink())
			put(item.content, block + item.dataBlock);
		else if (!item.isDirectory())
			copyFile(fd, offset + uint64_t(block + item.dataBlock) * BLOCK_SIZE, item);
		put(item.resourceFork, block + item.resourceBlock);
		for (const Attribute& attribute : item.attributes)
		{
			if (attribute.data.size() > inlineLimit(m_nodeSize))
				put(attribute.data, block + attribute.block);
		}
	}
	writeAt(fd, &header, sizeof(header), offset + 1024);
	writeAt(fd, &header, sizeof(header), offset + totalBlocks * BLOCK_SIZE - 1024);
}
