#ifndef DISKIMAGEWRITER_H
#define DISKIMAGEWRITER_H
#include <functional>
#include <memory>
#include <stdint.h>
#include <string>
#include <vector>
#include "Reader.h"

enum class ImageFormat
{
	Raw,         // UDRW: the sectors of the disk and nothing else
	Uncompressed,// UDRO
	Zlib,        // UDZO
	Bzip2,       // UDBZ
	LZFSE,       // ULFO
	LZMA         // ULMO
};

// A part of a disk with its name in a UDIF image, "<name> (<type> : <number>)"
struct DiskRegion
{
	std::string name;
	uint64_t firstSector, sectorCount;
};

// The sectors of a disk with a GUID partition map before and after the only partition, which starts and ends at a multiple of 4096 bytes
static const uint32_t GPT_START_SECTORS = 40, GPT_END_SECTORS = 40;

// Writes the map for a disk of the given size with one HFS+ partition into the file, whose range has to be zeros or a hole.
void writeGPT(int fd, uint64_t sectorCount);

// The regions of a disk without block tables: its partitions with what is between them, or the whole disk
std::vector<DiskRegion> diskRegions(std::shared_ptr<Reader> disk);

// Writes the disk as a UDIF image into the empty file. level is that of the compressor, or -1 for the usual one.
void writeUDIF(int fd, std::shared_ptr<Reader> disk, const std::vector<DiskRegion>& regions, ImageFormat format, int level);

// The sectors and the regions of an image of any kind that can be read
std::shared_ptr<Reader> openWholeDisk(std::shared_ptr<Reader> image, std::vector<DiskRegion>& regions);

// Checks the checksums of a UDIF image. report gets the name of each part, the checksum and whether it is right. Returns whether all are;
// throws function_not_implemented_error if the image has none.
bool verifyUDIF(std::shared_ptr<Reader> image, const std::function<void(const std::string&, uint32_t, bool)>& report);

#endif
