#include "DiskImageWriter.h"

#include <algorithm>
#include <bzlib.h>
#include <cstdio>
#include <cstring>
#include <errno.h>
#include <exception>
#include <lzfse.h>
#include <lzma.h>
#include <thread>
#include <unistd.h>
#include <zlib.h>

#include "AppleDisk.h"
#include "DMGDisk.h"
#include "GPTDisk.h"
#include "be.h"
#include "dmg.h"
#include "exceptions.h"
#include "gpt.h"

typedef std::vector<uint8_t> Bytes;

static const uint32_t SECTOR_SIZE = 512;
static const uint32_t CHUNK_SECTORS = 0x800;
static const uint32_t CHECKSUM_CRC32 = 2;

static void writeAt(int fd, const void* data, size_t size, uint64_t offset)
{
	const char* bytes = static_cast<const char*>(data);
	while (size != 0)
	{
		const ssize_t written = pwrite(fd, bytes, size, offset);
		if (written < 0 && errno == EINTR)
			continue;
		if (written <= 0)
			throw io_error(std::string("Cannot write the image: ") + strerror(written < 0 ? errno : EIO));
		bytes += written;
		size -= written;
		offset += written;
	}
}

static void readExactly(Reader& reader, void* buffer, uint32_t size, uint64_t offset)
{
	uint32_t done = 0;
	while (done < size)
	{
		const int32_t length = reader.read(static_cast<char*>(buffer) + done, size - done, offset + done);
		if (length <= 0)
			throw io_error("Cannot read the whole disk");
		done += length;
	}
}

/* ---- the GUID partition map: UEFI specification, "GUID Partition Table (GPT) Disk Layout" ---- */

template <typename T> static void putLE(Bytes& bytes, size_t offset, T value)
{
	for (size_t i = 0; i < sizeof(T); i++)
		bytes[offset + i] = uint8_t(uint64_t(value) >> (8 * i));
}

static const uint32_t GPT_ENTRIES = 128, GPT_ENTRY_SIZE = 128, GPT_TABLE_SECTORS = GPT_ENTRIES * GPT_ENTRY_SIZE / SECTOR_SIZE;

void writeGPT(int fd, uint64_t sectorCount)
{
	const uint64_t last = sectorCount - 1;
	Bytes table(GPT_ENTRIES * GPT_ENTRY_SIZE), mbr(SECTOR_SIZE), header(SECTOR_SIZE);
	uint8_t diskID[16];

	auto randomID = [](uint8_t* id) {
		arc4random_buf(id, 16);
		id[7] = (id[7] & 0x0f) | 0x40; // version 4, in the little-endian third field
		id[8] = (id[8] & 0x3f) | 0x80;
	};
	// 48465300-0000-11AA-AA11-00306543ECAC, the type of HFS+ partitions (Technical Note TN2166)
	static const uint8_t hfsType[16] = { 0x00, 0x53, 0x46, 0x48, 0x00, 0x00, 0xaa, 0x11, 0xaa, 0x11, 0x00, 0x30, 0x65, 0x43, 0xec, 0xac };
	memcpy(table.data(), hfsType, sizeof(hfsType));
	randomID(&table[16]);
	putLE<uint64_t>(table, 32, GPT_START_SECTORS);
	putLE<uint64_t>(table, 40, sectorCount - GPT_END_SECTORS - 1);
	static const char name[] = "disk image";
	for (size_t i = 0; i < sizeof(name) - 1; i++)
		table[56 + 2 * i] = name[i];

	// one partition of type 0xEE that covers the disk after this sector
	mbr[446 + 1] = 0xff, mbr[446 + 2] = 0xff, mbr[446 + 3] = 0xff;
	mbr[446 + 4] = 0xee;
	mbr[446 + 5] = 0xff, mbr[446 + 6] = 0xff, mbr[446 + 7] = 0xff;
	putLE<uint32_t>(mbr, 446 + 8, 1);
	putLE<uint32_t>(mbr, 446 + 12, std::min<uint64_t>(last, UINT32_MAX));
	mbr[510] = 0x55, mbr[511] = 0xaa;
	writeAt(fd, mbr.data(), mbr.size(), 0);

	randomID(diskID);
	auto writeCopy = [&](uint64_t self, uint64_t other, uint64_t tableSector) {
		std::fill(header.begin(), header.end(), 0);
		memcpy(header.data(), GPT_SIGNATURE, 8);
		putLE<uint32_t>(header, 8, 0x00010000);
		putLE<uint32_t>(header, 12, 92);
		putLE<uint64_t>(header, 24, self);
		putLE<uint64_t>(header, 32, other);
		putLE<uint64_t>(header, 40, 2 + GPT_TABLE_SECTORS);
		putLE<uint64_t>(header, 48, last - 1 - GPT_TABLE_SECTORS);
		memcpy(&header[56], diskID, sizeof(diskID));
		putLE<uint64_t>(header, 72, tableSector);
		putLE<uint32_t>(header, 80, GPT_ENTRIES);
		putLE<uint32_t>(header, 84, GPT_ENTRY_SIZE);
		putLE<uint32_t>(header, 88, crc32(0, table.data(), table.size()));
		putLE<uint32_t>(header, 16, crc32(0, header.data(), 92));
		writeAt(fd, table.data(), table.size(), tableSector * SECTOR_SIZE);
		writeAt(fd, header.data(), header.size(), self * SECTOR_SIZE);
	};
	writeCopy(1, last, 2);
	writeCopy(last, 1, last - GPT_TABLE_SECTORS);
}

std::vector<DiskRegion> diskRegions(std::shared_ptr<Reader> disk)
{
	const uint64_t sectors = disk->length() / SECTOR_SIZE;
	std::vector<DiskRegion> regions;
	std::vector<PartitionedDisk::Partition> partitions;
	const bool gpt = GPTDisk::isGPTDisk(disk);
	auto add = [&](const std::string& name, const std::string& type, uint64_t first, uint64_t end) {
		if (first < end)
			regions.push_back({ name + " (" + type + " : " + std::to_string(regions.size()) + ")", first, end - first });
	};

	if (gpt)
		partitions = GPTDisk(disk).partitions();
	else if (AppleDisk::isAppleDisk(disk))
		partitions = AppleDisk(disk).partitions();
	// unused entries of a GUID partition map are listed as free space at the start of the disk
	partitions.erase(std::remove_if(partitions.begin(), partitions.end(), [gpt](const PartitionedDisk::Partition& p) {
		return p.size == 0 || (gpt && p.type == "Apple_Free");
	}), partitions.end());
	std::sort(partitions.begin(), partitions.end(), [](const PartitionedDisk::Partition& a, const PartitionedDisk::Partition& b) { return a.offset < b.offset; });
	if (partitions.empty())
	{
		uint8_t signature[2] = {};
		if (disk->length() >= 1026)
			readExactly(*disk, signature, sizeof(signature), 1024);
		const bool hfs = (signature[0] == 'H' && (signature[1] == '+' || signature[1] == 'X')) || (signature[0] == 'B' && signature[1] == 'D');
		return { { std::string("whole disk (") + (hfs ? "Apple_HFS" : "unknown partition") + " : 0)", 0, sectors } };
	}

	uint64_t next = 0;
	if (gpt && partitions.front().offset >= (2 + GPT_TABLE_SECTORS) * SECTOR_SIZE)
	{
		add("Protective Master Boot Record", "MBR", 0, 1);
		add("GPT Header", "Primary GPT Header", 1, 2);
		add("GPT Partition Data", "Primary GPT Table", 2, 2 + GPT_TABLE_SECTORS);
		next = 2 + GPT_TABLE_SECTORS;
	}
	else if (!gpt && partitions.front().offset >= SECTOR_SIZE)
	{
		add("Driver Descriptor Map", "DDM", 0, 1);
		next = 1;
	}
	for (const PartitionedDisk::Partition& partition : partitions)
	{
		const uint64_t first = partition.offset / SECTOR_SIZE, end = first + partition.size / SECTOR_SIZE;
		if (first < next || end > sectors)
			throw io_error("The partitions of the disk overlap or are outside of it");
		add("", "Apple_Free", next, first);
		add(partition.name, partition.type, first, end);
		next = end;
	}
	const uint64_t backup = sectors - 1 - GPT_TABLE_SECTORS;
	if (gpt && next <= backup)
	{
		add("", "Apple_Free", next, backup);
		add("GPT Partition Data", "Backup GPT Table", backup, sectors - 1);
		add("GPT Header", "Backup GPT Header", sectors - 1, sectors);
	}
	else
		add("", "Apple_Free", next, sectors);
	return regions;
}

/* ---- UDIF ---- */

static Bytes compressChunk(const Bytes& data, ImageFormat format, int level)
{
	Bytes result;
	switch (format)
	{
		case ImageFormat::Zlib:
		{
			uLongf size = compressBound(data.size());
			result.resize(size);
			if (compress2(result.data(), &size, data.data(), data.size(), level < 0 ? Z_DEFAULT_COMPRESSION : level) != Z_OK)
				throw io_error("Cannot compress with zlib");
			result.resize(size);
			break;
		}
		case ImageFormat::Bzip2:
		{
			unsigned size = data.size() + data.size() / 100 + 600; // what the manual of libbzip2 asks for
			result.resize(size);
			if (BZ2_bzBuffToBuffCompress(reinterpret_cast<char*>(result.data()), &size, reinterpret_cast<char*>(const_cast<uint8_t*>(data.data())), data.size(),
					level < 1 ? 9 : level, 0, 0) != BZ_OK)
				throw io_error("Cannot compress with bzip2");
			result.resize(size);
			break;
		}
		case ImageFormat::LZFSE:
			result.resize(data.size());
			result.resize(lzfse_encode_buffer(result.data(), result.size(), data.data(), data.size(), nullptr)); // 0 if it does not fit
			break;
		case ImageFormat::LZMA:
		{
			size_t size = 0;
			result.resize(lzma_stream_buffer_bound(data.size()));
			if (lzma_easy_buffer_encode(level < 0 ? LZMA_PRESET_DEFAULT : level, LZMA_CHECK_CRC32, nullptr, data.data(), data.size(), result.data(), &size, result.size()) != LZMA_OK)
				throw io_error("Cannot compress with LZMA");
			result.resize(size);
			break;
		}
		default:
			break;
	}
	return result;
}

static RunType runType(ImageFormat format)
{
	switch (format)
	{
		case ImageFormat::Zlib: return RunType::Zlib;
		case ImageFormat::Bzip2: return RunType::Bzip2;
		case ImageFormat::LZFSE: return RunType::LZFSE;
		case ImageFormat::LZMA: return RunType::LZMA;
		default: return RunType::Raw;
	}
}

static std::string base64(const Bytes& data)
{
	static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	std::string text;
	for (size_t i = 0; i < data.size(); i += 3)
	{
		const size_t left = std::min<size_t>(3, data.size() - i);
		const uint32_t group = data[i] << 16 | (left > 1 ? data[i + 1] << 8 : 0) | (left > 2 ? data[i + 2] : 0);
		if (i % 39 == 0)
			text += "\n\t\t\t\t";
		text += digits[group >> 18];
		text += digits[group >> 12 & 63];
		text += left > 1 ? digits[group >> 6 & 63] : '=';
		text += left > 2 ? digits[group & 63] : '=';
	}
	return text;
}

static std::string escaped(const std::string& text)
{
	std::string result;
	for (char c : text)
		result += c == '&' ? "&amp;" : c == '<' ? "&lt;" : c == '>' ? "&gt;" : std::string(1, c);
	return result;
}

static UDIFChecksum checksum(uint32_t crc)
{
	UDIFChecksum result = {};
	result.type = htobe32(CHECKSUM_CRC32);
	result.size = htobe32(32);
	result.data[0] = htobe32(crc);
	return result;
}

void writeUDIF(int fd, std::shared_ptr<Reader> disk, const std::vector<DiskRegion>& regions, ImageFormat format, int level)
{
	const size_t workers = std::max(1u, std::min(16u, std::thread::hardware_concurrency()));
	uint64_t position = 0, sectorCount = 0;
	uint32_t dataCRC = 0, masterCRC = 0;
	std::string xml = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
		"<plist version=\"1.0\">\n<dict>\n\t<key>resource-fork</key>\n\t<dict>\n\t\t<key>blkx</key>\n\t\t<array>\n";

	for (size_t index = 0; index < regions.size(); index++)
	{
		const DiskRegion& region = regions[index];
		std::vector<BLKXRun> runs;
		uint32_t crc = 0;
		auto addRun = [&](RunType type, uint64_t start, uint64_t count, uint64_t length) {
			BLKXRun run = {};
			run.type = htobe32(uint32_t(type));
			run.sectorStart = htobe64(start);
			run.sectorCount = htobe64(count);
			run.compOffset = htobe64(position);
			run.compLength = htobe64(length);
			runs.push_back(run);
		};

		for (uint64_t start = 0; start < region.sectorCount;)
		{
			// several chunks at once, whose results are written in order
			std::vector<Bytes> chunks, compressed(workers);
			for (uint64_t sector = start; chunks.size() < workers && sector < region.sectorCount; sector += CHUNK_SECTORS)
			{
				chunks.emplace_back(std::min<uint64_t>(CHUNK_SECTORS, region.sectorCount - sector) * SECTOR_SIZE);
				readExactly(*disk, chunks.back().data(), chunks.back().size(), (region.firstSector + sector) * SECTOR_SIZE);
			}
			std::vector<char> zero(chunks.size());
			std::vector<std::exception_ptr> errors(chunks.size());
			auto work = [&](size_t i) {
				try
				{
					zero[i] = chunks[i][0] == 0 && memcmp(chunks[i].data(), chunks[i].data() + 1, chunks[i].size() - 1) == 0;
					if (!zero[i])
						compressed[i] = compressChunk(chunks[i], format, level);
				}
				catch (...)
				{
					errors[i] = std::current_exception();
				}
			};
			std::vector<std::thread> threads;
			for (size_t i = 1; i < chunks.size(); i++)
				threads.emplace_back(work, i);
			work(0);
			for (std::thread& thread : threads)
				thread.join();

			for (size_t i = 0; i < chunks.size(); i++)
			{
				if (errors[i])
					std::rethrow_exception(errors[i]);
				const uint64_t count = chunks[i].size() / SECTOR_SIZE;
				crc = crc32(crc, chunks[i].data(), chunks[i].size());
				if (zero[i])
					addRun(RunType::ZeroFill, start, count, 0);
				else
				{
					const bool smaller = !compressed[i].empty() && compressed[i].size() < chunks[i].size();
					const Bytes& data = smaller ? compressed[i] : chunks[i];
					addRun(smaller ? runType(format) : RunType::Raw, start, count, data.size());
					writeAt(fd, data.data(), data.size(), position);
					dataCRC = crc32(dataCRC, data.data(), data.size());
					position += data.size();
				}
				start += count;
			}
		}
		addRun(RunType::Terminator, region.sectorCount, 0, 0);

		BLKXTable table = {};
		table.fUDIFBlocksSignature = htobe32(0x6d697368); // 'mish'
		table.infoVersion = htobe32(1);
		table.firstSectorNumber = htobe64(region.firstSector);
		table.sectorCount = htobe64(region.sectorCount);
		table.decompressBufferRequested = htobe32(CHUNK_SECTORS + 8);
		table.blocksDescriptor = htobe32(index);
		table.checksum = checksum(crc);
		table.blocksRunCount = htobe32(runs.size());
		Bytes resource(sizeof(table) + runs.size() * sizeof(BLKXRun));
		memcpy(resource.data(), &table, sizeof(table));
		memcpy(resource.data() + sizeof(table), runs.data(), runs.size() * sizeof(BLKXRun));
		masterCRC = crc32(masterCRC, reinterpret_cast<const uint8_t*>(&table.checksum.data[0]), sizeof(uint32_t));
		sectorCount = std::max(sectorCount, region.firstSector + region.sectorCount);

		const std::string name = escaped(region.name);
		xml += "\t\t\t<dict>\n\t\t\t\t<key>Attributes</key>\n\t\t\t\t<string>0x0050</string>\n\t\t\t\t<key>CFName</key>\n\t\t\t\t<string>" + name +
			"</string>\n\t\t\t\t<key>Data</key>\n\t\t\t\t<data>" + base64(resource) + "\n\t\t\t\t</data>\n\t\t\t\t<key>ID</key>\n\t\t\t\t<string>" + std::to_string(index) +
			"</string>\n\t\t\t\t<key>Name</key>\n\t\t\t\t<string>" + name + "</string>\n\t\t\t</dict>\n";
	}
	xml += "\t\t</array>\n\t</dict>\n</dict>\n</plist>\n";

	UDIFResourceFile trailer = {};
	trailer.fUDIFSignature = htobe32(UDIF_SIGNATURE);
	trailer.fUDIFVersion = htobe32(4);
	trailer.fUDIFHeaderSize = htobe32(sizeof(trailer));
	trailer.fUDIFFlags = htobe32(kUDIFFlagsFlattened);
	trailer.fUDIFDataForkLength = htobe64(position);
	trailer.fUDIFSegmentNumber = trailer.fUDIFSegmentCount = htobe32(1);
	arc4random_buf(&trailer.fUDIFSegmentID, sizeof(trailer.fUDIFSegmentID));
	trailer.fUDIFDataForkChecksum = checksum(dataCRC);
	trailer.fUDIFXMLOffset = htobe64(position);
	trailer.fUDIFXMLLength = htobe64(xml.size());
	trailer.fUDIFMasterChecksum = checksum(masterCRC);
	trailer.fUDIFImageVariant = htobe32(kUDIFDeviceImageType);
	trailer.fUDIFSectorCount = htobe64(sectorCount);
	writeAt(fd, xml.data(), xml.size(), position);
	writeAt(fd, &trailer, sizeof(trailer), position + xml.size());
}

/* ---- reading a whole image ---- */

namespace
{
	// The disk that the block tables of a UDIF image describe; sectors in none of them are zero
	class BlockTablesReader : public Reader
	{
	public:
		BlockTablesReader(std::vector<DMGDisk::BlockTable> tables, uint64_t length)
			: m_tables(std::move(tables)), m_length(length)
		{
		}

		uint64_t length() override { return m_length; }

		int32_t read(void* buffer, int32_t count, uint64_t offset) override
		{
			if (offset >= m_length)
				return 0;
			count = std::min<uint64_t>(count, m_length - offset);
			auto after = std::upper_bound(m_tables.begin(), m_tables.end(), offset, [](uint64_t wanted, const DMGDisk::BlockTable& table) { return wanted < table.offset; });
			if (after != m_tables.end())
				count = std::min<uint64_t>(count, after->offset - offset);
			if (after != m_tables.begin())
			{
				const DMGDisk::BlockTable& table = *(after - 1);
				if (offset - table.offset < table.size)
					return table.reader->read(buffer, std::min<uint64_t>(count, table.offset + table.size - offset), offset - table.offset);
			}
			memset(buffer, 0, count);
			return count;
		}
	private:
		std::vector<DMGDisk::BlockTable> m_tables;
		uint64_t m_length;
	};
}

std::shared_ptr<Reader> openWholeDisk(std::shared_ptr<Reader> image, std::vector<DiskRegion>& regions)
{
	if (image->length() < 2 * SECTOR_SIZE)
		throw function_not_implemented_error("Not a disk image");
	if (!DMGDisk::isDMG(image))
	{
		if (image->length() % SECTOR_SIZE)
			throw function_not_implemented_error("Not a disk image");
		regions = diskRegions(image);
		return image;
	}

	DMGDisk disk(image);
	std::vector<DMGDisk::BlockTable> tables = disk.blockTables();
	uint64_t next = 0;
	regions.clear();
	for (const DMGDisk::BlockTable& table : tables)
	{
		if (table.offset < next)
			throw io_error("The block tables of the image overlap");
		next = table.offset + table.size;
		regions.push_back({ table.name, table.offset / SECTOR_SIZE, table.size / SECTOR_SIZE });
	}
	if (tables.empty())
		throw io_error("The image has no block tables");
	return std::make_shared<BlockTablesReader>(std::move(tables), next);
}

bool verifyUDIF(std::shared_ptr<Reader> image, const std::function<void(const std::string&, uint32_t, bool)>& report)
{
	if (image->length() < SECTOR_SIZE || !DMGDisk::isDMG(image))
		throw function_not_implemented_error("image has no checksum");
	DMGDisk disk(image);
	UDIFResourceFile trailer;
	readExactly(*image, &trailer, sizeof(trailer), image->length() - sizeof(trailer));

	Bytes buffer(CHUNK_SECTORS * SECTOR_SIZE);
	bool valid = true, known = false;
	uint32_t master = 0;
	auto check = [&](const std::string& name, const UDIFChecksum& expected, uint32_t crc) {
		if (be(expected.type) != CHECKSUM_CRC32)
			return;
		const bool right = be(expected.data[0]) == crc;
		known = true;
		valid = valid && right;
		report(name, crc, right);
	};
	auto checksumOf = [&](Reader& reader, uint64_t offset, uint64_t size) {
		uint32_t crc = 0;
		for (uint64_t done = 0; done < size;)
		{
			const uint32_t length = std::min<uint64_t>(buffer.size(), size - done);
			readExactly(reader, buffer.data(), length, offset + done);
			crc = crc32(crc, buffer.data(), length);
			done += length;
		}
		return crc;
	};

	// the master checksum is that of the checksums of the block tables, in the order of the image
	for (const DMGDisk::BlockTable& table : disk.blockTables(false))
	{
		master = crc32(master, reinterpret_cast<const uint8_t*>(&table.checksum.data[0]), sizeof(uint32_t));
		uint32_t crc = 0;
		try
		{
			crc = checksumOf(*table.reader, 0, table.size);
		}
		catch (const io_error&)
		{
			valid = false;
			known = true;
			report(table.name, 0, false);
			continue;
		}
		check(table.name, table.checksum, crc);
	}
	if (be(trailer.fUDIFDataForkOffset) + be(trailer.fUDIFDataForkLength) > image->length())
		throw io_error("The image is damaged");
	check("", trailer.fUDIFDataForkChecksum, checksumOf(*image, be(trailer.fUDIFDataForkOffset), be(trailer.fUDIFDataForkLength)));
	check("", trailer.fUDIFMasterChecksum, master);
	if (!known)
		throw function_not_implemented_error("image has no checksum");
	return valid;
}
