// libdarling-dmg: the functions of include/darling-dmg/darling_dmg.h that write disk images.
#include <darling-dmg/darling_dmg.h>

#include <cstring>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <memory>
#include <string>
#include <sys/mount.h>
#include <sys/stat.h>
#include <unistd.h>

#include "DiskImageWriter.h"
#include "FileReader.h"
#include "HFSPlusWriter.h"
#include "NewFile.h"
#include "WritableVolume.h"
#include "exceptions.h"

static thread_local std::string g_writeError;

const char* darling_dmg_write_error_message(void)
{
	return g_writeError.empty() ? nullptr : g_writeError.c_str();
}

static ImageFormat imageFormat(enum darling_dmg_format format)
{
	switch (format)
	{
		case DARLING_DMG_FORMAT_UDRW: return ImageFormat::Raw;
		case DARLING_DMG_FORMAT_UDRO: return ImageFormat::Uncompressed;
		case DARLING_DMG_FORMAT_UDZO: return ImageFormat::Zlib;
		case DARLING_DMG_FORMAT_UDBZ: return ImageFormat::Bzip2;
		case DARLING_DMG_FORMAT_ULFO: return ImageFormat::LZFSE;
		case DARLING_DMG_FORMAT_ULMO: return ImageFormat::LZMA;
	}
	throw function_not_implemented_error("unknown image format");
}

template <typename F> static int guarded(F work)
{
	g_writeError.clear();
	try
	{
		work();
		return 0;
	}
	catch (const std::exception& e)
	{
		g_writeError = e.what();
		return -1;
	}
}

int darling_dmg_create(const char* path, const struct darling_dmg_create_options* options)
{
	return guarded([&] {
		static const uint64_t BLOCK = 4096;
		if (!options->overwrite && access(path, F_OK) == 0)
			throw io_error(strerror(EEXIST));

		HFSPlusWriter::Options volume;
		volume.volumeName = options->volume_name;
		volume.caseSensitive = options->case_sensitive;
		volume.journaled = options->journaled;
		HFSPlusWriter writer(volume);
		for (size_t i = 0; i < options->source_count; i++)
			options->copy_contents ? writer.addContents(options->sources[i]) : writer.addItem(options->sources[i]);

		const uint64_t start = options->partition_map ? GPT_START_SECTORS * 512 : 0, end = options->partition_map ? GPT_END_SECTORS * 512 : 0;
		uint64_t size = options->size / BLOCK * BLOCK;
		if (options->size == 0)
		{
			const uint64_t needed = writer.minimumSize();
			// some room for the system that mounts the volume to write to it
			size = start + (needed + needed / 50 + 1024 * 1024) / BLOCK * BLOCK + end;
		}
		if (size < start + end + writer.minimumSize())
			throw io_error(strerror(ENOSPC));

		NewFile disk(path);
		disk.setSize(size);
		writer.write(disk.fd(), start, size - start - end);
		if (options->partition_map)
			writeGPT(disk.fd(), size / 512);
		const ImageFormat format = imageFormat(options->format);
		if (format == ImageFormat::Raw)
			return disk.keep(options->overwrite);
		auto reader = std::make_shared<FileReader>(disk.fd());
		NewFile image(path);
		writeUDIF(image.fd(), reader, diskRegions(reader), format, options->compression_level);
		image.keep(options->overwrite);
	});
}

int darling_dmg_convert(const char* source, const char* path, enum darling_dmg_format format, int compression_level, int overwrite)
{
	return guarded([&] {
		if (!overwrite && access(path, F_OK) == 0)
			throw io_error(strerror(EEXIST));
		const int fd = open(source, O_RDONLY | O_CLOEXEC);
		if (fd < 0)
			throw io_error(std::string(source) + ": " + strerror(errno));
		auto file = std::make_shared<FileReader>(fd);
		close(fd);

		std::vector<DiskRegion> regions;
		std::shared_ptr<Reader> disk = openWholeDisk(file, regions);
		NewFile image(path);
		const ImageFormat target = imageFormat(format);
		if (target != ImageFormat::Raw)
			writeUDIF(image.fd(), disk, regions, target, compression_level);
		else
		{
			std::vector<char> buffer(1024 * 1024);
			const uint64_t length = disk->length();
			image.setSize(length);
			for (uint64_t offset = 0; offset < length;)
			{
				const int32_t size = disk->read(buffer.data(), std::min<uint64_t>(buffer.size(), length - offset), offset);
				if (size <= 0)
					throw io_error("Cannot read the whole disk");
				const bool zero = buffer[0] == 0 && memcmp(buffer.data(), buffer.data() + 1, size - 1) == 0;
				for (int32_t done = 0; !zero && done < size;)
				{
					const ssize_t written = pwrite(image.fd(), buffer.data() + done, size - done, offset + done);
					if (written <= 0)
						throw io_error(std::string("Cannot write the image: ") + strerror(errno));
					done += written;
				}
				offset += size;
			}
		}
		image.keep(overwrite);
	});
}

int darling_dmg_resize(const char* path, uint64_t size)
{
	return guarded([&] {
		DiskImage image;
		openDiskImage(path, image);
		WritableVolume volume(image, path);
		volume.resize(size != 0 ? size : volume.minimumLength());
	});
}

int darling_dmg_size_limits(const char* path, uint64_t* minimum, uint64_t* current, uint64_t* maximum)
{
	return guarded([&] {
		DiskImage image;
		struct statfs fs;
		openDiskImage(path, image);
		*current = image.file->length();
		*minimum = WritableVolume(image, path).minimumLength();
		if (statfs(path, &fs) != 0)
			throw io_error(strerror(errno));
		*maximum = *current + uint64_t(fs.f_bavail) * fs.f_bsize;
	});
}

int darling_dmg_verify(const char* path, void (*report)(const char* part, uint32_t crc, int valid, void* context), void* context)
{
	bool valid = false;
	const int error = guarded([&] {
		const int fd = open(path, O_RDONLY | O_CLOEXEC);
		if (fd < 0)
			throw io_error(strerror(errno));
		auto file = std::make_shared<FileReader>(fd);
		close(fd);
		valid = verifyUDIF(file, [&](const std::string& part, uint32_t crc, bool right) { report(part.c_str(), crc, right, context); });
	});
	return error != 0 ? -1 : valid ? 1 : 0;
}
