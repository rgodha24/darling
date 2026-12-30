// hdiutil create, convert and verify. The options and what is printed follow the manual page hdiutil(1).
#include "hdiutil.h"

#include <cstdlib>
#include <cstring>
#include <getopt.h>
#include <iostream>
#include <limits.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <sstream>
#include <vector>

#include <darling-dmg/darling_dmg.h>

namespace
{
	struct Output
	{
		bool quiet = false, plist = false;
		int level = -1;
	};
}

static int failed(const char* verb, const Output& output, const std::string& reason)
{
	if (!output.quiet)
		std::cerr << "hdiutil: " << verb << " failed - " << reason << std::endl;
	return 1;
}

static bool parseFormat(const char* name, darling_dmg_format& format)
{
	static const struct { const char* name; darling_dmg_format format; } formats[] = {
		{ "UDRW", DARLING_DMG_FORMAT_UDRW }, { "UDRO", DARLING_DMG_FORMAT_UDRO }, { "UDZO", DARLING_DMG_FORMAT_UDZO }, { "UDBZ", DARLING_DMG_FORMAT_UDBZ },
		{ "ULFO", DARLING_DMG_FORMAT_ULFO }, { "ULMO", DARLING_DMG_FORMAT_ULMO }, { "UDTO", DARLING_DMG_FORMAT_UDRW },
	};
	for (const auto& known : formats)
	{
		if (strcasecmp(name, known.name) == 0)
		{
			format = known.format;
			return true;
		}
	}
	return false;
}

// "<number>[b|k|m|g|t|p|e]", where b stands for sectors; 0 if it is something else.
// QUIRK: the number can have a fraction. Evidence: dmgbuild up to 1.6.5 always gives one ("131112.96K") and works on macOS.
// Test: tests/hdiutil-readwrite.sh.
static uint64_t parseSize(const char* text)
{
	static const char units[] = "kmgtpe";
	char* end;
	const uint64_t number = strtoull(text, &end, 10);
	const double fraction = *end == '.' ? strtod(end, &end) : 0;
	if (end == text || *text == '-' || (*end && end[1]))
		return 0;
	uint64_t unit = 1;
	if (*end == 'b' || *end == 'B')
		unit = 512;
	else if (*end)
	{
		const char* position = strchr(units, tolower(*end));
		if (position == nullptr)
			return 0;
		unit = uint64_t(1) << (10 * (position - units + 1));
	}
	return number >= UINT64_MAX / unit ? 0 : number * unit + uint64_t(fraction * unit);
}

// The compression level in "zlib-level=<number>" or "bzip2-level=<number>"; -2 for another key
static int parseImageKey(const char* key)
{
	const char* value = strchr(key, '=');
	if (value == nullptr || (strncmp(key, "zlib-level=", 11) != 0 && strncmp(key, "bzip2-level=", 12) != 0))
		return -2;
	char* end;
	const long level = strtol(value + 1, &end, 10);
	return value[1] && !*end && level >= 0 && level <= 9 ? int(level) : -2;
}

// The file that is written: the path with the extension for the format, unless it has it already
static std::string outputPath(const char* argument, bool master)
{
	std::string path = argument;
	const char* extension = master ? ".cdr" : ".dmg";
	auto endsWith = [&path](const char* end) { return path.size() > strlen(end) && strcasecmp(path.c_str() + path.size() - strlen(end), end) == 0; };
	if (!endsWith(extension) && !(master && endsWith(".iso")))
		path += extension;
	return path;
}

static void printCreated(const std::string& path, const Output& output)
{
	char absolute[PATH_MAX];
	const std::string shown = realpath(path.c_str(), absolute) != nullptr ? absolute : path;
	if (output.plist)
		std::cout << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
			"<plist version=\"1.0\">\n<array>\n\t<string>" << xmlEscaped(shown) << "</string>\n</array>\n</plist>" << std::endl;
	else if (!output.quiet)
		std::cout << "created: " << shown << std::endl;
}

static bool isDirectory(const std::string& path)
{
	struct stat st;
	return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

// Whether what the user sees as one file is a directory: a bundle, by its extension and its layout
static bool isBundle(const std::string& path)
{
	size_t end = path.find_last_not_of('/');
	const size_t slash = path.rfind('/', end), dot = path.rfind('.', end);
	return dot != std::string::npos && (slash == std::string::npos || dot > slash + 1) && access((path + "/Contents/Info.plist").c_str(), F_OK) == 0;
}

static std::string baseName(std::string path)
{
	char absolute[PATH_MAX];
	if (realpath(path.c_str(), absolute) != nullptr)
		path = absolute;
	path = path.substr(path.rfind('/') + 1);
	const size_t dot = path.rfind('.');
	return dot == std::string::npos || dot == 0 ? path : path.substr(0, dot);
}

// The options of newfs_hfs(8) that say something about the volume that is made here: -s, -J and -c, whose clump sizes are about how
// files grow later, which is up to the system that mounts the volume
static bool parseFileSystemArguments(const char* text, std::string& options)
{
	std::istringstream words(text);
	std::string word;
	while (words >> word)
	{
		if (word == "-s" || word == "-J")
			options += word[1];
		else if (word != "-c" || !(words >> word))
			return false;
	}
	return true;
}

int doCreate(int argc, char** argv)
{
	enum { FS_ARGUMENTS = 100, SOURCE = 1, SIZE, SECTORS, MEGABYTES, VOLUME_NAME, FILE_SYSTEM, FORMAT, OVERWRITE, QUIET, PLIST, LAYOUT, TYPE, IMAGE_KEY, NO_EFFECT };
	static const struct option longopts[] = {
		{ "srcfolder", required_argument, nullptr, SOURCE },
		{ "srcdir", required_argument, nullptr, SOURCE },
		{ "size", required_argument, nullptr, SIZE },
		{ "sectors", required_argument, nullptr, SECTORS },
		{ "megabytes", required_argument, nullptr, MEGABYTES },
		{ "volname", required_argument, nullptr, VOLUME_NAME },
		{ "fs", required_argument, nullptr, FILE_SYSTEM },
		{ "fsargs", required_argument, nullptr, FS_ARGUMENTS },
		{ "format", required_argument, nullptr, FORMAT },
		{ "ov", no_argument, nullptr, OVERWRITE },
		{ "quiet", no_argument, nullptr, QUIET },
		{ "plist", no_argument, nullptr, PLIST },
		{ "puppetstrings", no_argument, nullptr, NO_EFFECT },
		{ "verbose", no_argument, nullptr, NO_EFFECT },
		{ "layout", required_argument, nullptr, LAYOUT },
		{ "type", required_argument, nullptr, TYPE },
		{ "imagekey", required_argument, nullptr, IMAGE_KEY },
		// Files keep their owners, and one that cannot be read is always an error, so these have nothing to change
		{ "anyowners", no_argument, nullptr, NO_EFFECT },
		{ "noanyowners", no_argument, nullptr, NO_EFFECT },
		{ "noskipunreadable", no_argument, nullptr, NO_EFFECT },
		// what a volume keeps about itself is never copied
		{ "scrub", no_argument, nullptr, NO_EFFECT },
		{ nullptr, 0, nullptr, 0 }
	};

	Output output;
	std::vector<std::string> sources;
	std::string volumeName, fileSystemArguments, fileSystem = "HFS+", layout = "GPTSPUD";
	darling_dmg_format format = DARLING_DMG_FORMAT_UDZO;
	bool formatGiven = false, overwrite = false, master = false;
	uint64_t size = 0;

	int option;
	while ((option = getopt_long_only(argc, argv, "", longopts, nullptr)) != -1)
	{
		switch (option)
		{
			case SOURCE:
				sources.push_back(optarg);
				break;
			case FS_ARGUMENTS:
				if (!parseFileSystemArguments(optarg, fileSystemArguments))
				{
					std::cerr << "hdiutil: create failed - unsupported file system arguments: " << optarg << std::endl;
					return 1;
				}
				break;
			case SIZE:
			case SECTORS:
			case MEGABYTES:
				size = option == SIZE ? parseSize(optarg) : parseSize((std::string(optarg) + (option == SECTORS ? "b" : "m")).c_str());
				if (size == 0)
					return failed("create", output, std::string("invalid size ") + optarg);
				break;
			case VOLUME_NAME:
				volumeName = optarg;
				break;
			case FILE_SYSTEM:
				fileSystem = optarg;
				break;
			case FORMAT:
				if (!parseFormat(optarg, format))
					return failed("create", output, std::string("the image format ") + optarg + " is not supported");
				master = strcasecmp(optarg, "UDTO") == 0;
				formatGiven = true;
				break;
			case OVERWRITE:
				overwrite = true;
				break;
			case QUIET:
				output.quiet = true;
				break;
			case PLIST:
				output.plist = true;
				break;
			case LAYOUT:
				layout = optarg;
				break;
			case TYPE:
				if (strcasecmp(optarg, "UDIF") != 0)
					return failed("create", output, std::string("the image type ") + optarg + " is not supported");
				break;
			case IMAGE_KEY:
				output.level = parseImageKey(optarg);
				if (output.level == -2)
					return failed("create", output, std::string("the image key ") + optarg + " is not supported");
				break;
			case NO_EFFECT:
				break;
			default:
				printHelp();
		}
	}
	if (optind != argc - 1 || (sources.empty() && size == 0))
		printHelp();
	// an image that starts empty is meant to be written to
	if (sources.empty() && !formatGiven)
		format = DARLING_DMG_FORMAT_UDRW;

	const bool caseSensitive = fileSystemArguments.find('s') != std::string::npos || strcasecmp(fileSystem.c_str(), "HFSX") == 0 || strcasecmp(fileSystem.c_str(), "JHFS+X") == 0 || strcasecmp(fileSystem.c_str(), "Case-sensitive HFS+") == 0 ||
		strcasecmp(fileSystem.c_str(), "Case-sensitive Journaled HFS+") == 0;
	const bool journaled = fileSystemArguments.find('J') != std::string::npos || strcasecmp(fileSystem.c_str(), "HFS+J") == 0 || strcasecmp(fileSystem.c_str(), "JHFS+") == 0 || strcasecmp(fileSystem.c_str(), "JHFS+X") == 0 ||
		strcasecmp(fileSystem.c_str(), "Journaled HFS+") == 0 || strcasecmp(fileSystem.c_str(), "Case-sensitive Journaled HFS+") == 0;
	if (!caseSensitive && !journaled && strcasecmp(fileSystem.c_str(), "HFS+") != 0)
		return failed("create", output, "the file system " + fileSystem + " is not supported");
	const bool map = strcasecmp(layout.c_str(), "GPTSPUD") == 0 || strcasecmp(layout.c_str(), "SINGLE GPT PARTITION") == 0;
	if (!map && strcasecmp(layout.c_str(), "NONE") != 0)
		return failed("create", output, "the partition layout " + layout + " is not supported");

	// QUIRK: a bundle that is the only source is an item of the volume, while any other directory gives its content. The manual page only says that
	// the contents of the source are copied. Evidence (tier 2): the release scripts of many projects make images like that, with an application as
	// the source, and people install the application from the volume; for example https://developer.apple.com/forums/thread/5798.
	// Test: tests/hdiutil-create.sh, "a bundle as the source".
	const bool contents = sources.size() == 1 && isDirectory(sources[0]) && !isBundle(sources[0]);
	if (volumeName.empty())
		volumeName = sources.size() == 1 ? baseName(sources[0]) : "untitled";

	std::vector<const char*> paths;
	for (const std::string& source : sources)
		paths.push_back(source.c_str());
	struct darling_dmg_create_options options = {};
	options.volume_name = volumeName.c_str();
	options.sources = paths.data();
	options.source_count = paths.size();
	options.copy_contents = contents;
	options.size = size;
	options.format = format;
	options.compression_level = output.level;
	options.partition_map = map;
	options.case_sensitive = caseSensitive;
	options.journaled = journaled;
	options.overwrite = overwrite;

	const std::string path = outputPath(argv[optind], master);
	if (darling_dmg_create(path.c_str(), &options) != 0)
		return failed("create", output, darling_dmg_write_error_message());
	printCreated(path, output);
	return 0;
}

int doConvert(int argc, char** argv)
{
	enum { FORMAT = 1, OUTPUT, OVERWRITE, QUIET, PLIST, IMAGE_KEY, NO_EFFECT };
	static const struct option longopts[] = {
		{ "format", required_argument, nullptr, FORMAT },
		{ "o", required_argument, nullptr, OUTPUT },
		{ "ov", no_argument, nullptr, OVERWRITE },
		{ "quiet", no_argument, nullptr, QUIET },
		{ "plist", no_argument, nullptr, PLIST },
		{ "puppetstrings", no_argument, nullptr, NO_EFFECT },
		{ "verbose", no_argument, nullptr, NO_EFFECT },
		{ "imagekey", required_argument, nullptr, IMAGE_KEY },
		{ nullptr, 0, nullptr, 0 }
	};

	Output output;
	darling_dmg_format format = DARLING_DMG_FORMAT_UDZO;
	const char* target = nullptr;
	bool formatGiven = false, overwrite = false, master = false;

	int option;
	while ((option = getopt_long_only(argc, argv, "", longopts, nullptr)) != -1)
	{
		switch (option)
		{
			case FORMAT:
				if (!parseFormat(optarg, format))
					return failed("convert", output, std::string("the image format ") + optarg + " is not supported");
				master = strcasecmp(optarg, "UDTO") == 0;
				formatGiven = true;
				break;
			case OUTPUT:
				target = optarg;
				break;
			case OVERWRITE:
				overwrite = true;
				break;
			case QUIET:
				output.quiet = true;
				break;
			case PLIST:
				output.plist = true;
				break;
			case IMAGE_KEY:
				output.level = parseImageKey(optarg);
				if (output.level == -2)
					return failed("convert", output, std::string("the image key ") + optarg + " is not supported");
				break;
			case NO_EFFECT:
				break;
			default:
				printHelp();
		}
	}
	if (optind != argc - 1 || !formatGiven || target == nullptr)
		printHelp();

	const std::string path = outputPath(target, master);
	if (darling_dmg_convert(argv[optind], path.c_str(), format, output.level, overwrite) != 0)
		return failed("convert", output, darling_dmg_write_error_message());
	printCreated(path, output);
	return 0;
}

int doResize(int argc, char** argv)
{
	enum { SIZE = 1, SECTORS, LIMITS, QUIET, NO_EFFECT };
	static const struct option longopts[] = {
		{ "size", required_argument, nullptr, SIZE },
		{ "sectors", required_argument, nullptr, SECTORS },
		{ "limits", no_argument, nullptr, LIMITS },
		{ "quiet", no_argument, nullptr, QUIET },
		{ "verbose", no_argument, nullptr, NO_EFFECT },
		{ nullptr, 0, nullptr, 0 }
	};
	uint64_t size = 0;
	bool limits = false, smallest = false, quiet = false;
	int option;
	while ((option = getopt_long_only(argc, argv, "", longopts, nullptr)) != -1)
	{
		if (option == SIZE || option == SECTORS)
		{
			smallest = strcmp(optarg, "min") == 0;
			size = smallest ? 0 : parseSize((std::string(optarg) + (option == SECTORS ? "b" : "")).c_str());
			if (size == 0 && !smallest)
			{
				std::cerr << "hdiutil: resize failed - invalid size: " << optarg << std::endl;
				return 1;
			}
		}
		else if (option == LIMITS)
			limits = true;
		else if (option == QUIET)
			quiet = true;
		else if (option != NO_EFFECT)
			printHelp();
	}
	if (optind != argc - 1 || (size == 0 && !smallest && !limits))
		printHelp();

	const char* path = argv[optind];
	char mountPoint[PATH_MAX];
	darling_dmg_image* image;
	std::string problem;
	int error = darling_dmg_open(path, &image);
	if (error != 0)
		problem = error == EFTYPE ? "image not recognized" : strerror(error);
	else
	{
		if (!limits && darling_dmg_attached_mount_point(image, mountPoint, sizeof(mountPoint)) == 0)
			problem = strerror(EBUSY);
		else if (!darling_dmg_is_writable(image))
			problem = "only the size of UDRW images can be changed";
		darling_dmg_close(image);
	}
	uint64_t minimum, current, maximum;
	if (problem.empty() && (limits ? darling_dmg_size_limits(path, &minimum, &current, &maximum) : darling_dmg_resize(path, size)) != 0)
		problem = darling_dmg_write_error_message();
	if (!problem.empty())
	{
		if (!quiet)
			std::cerr << "hdiutil: resize failed - " << problem << std::endl;
		return 1;
	}
	if (limits)
		std::cout << minimum / 512 << '\t' << current / 512 << '\t' << maximum / 512 << std::endl;
	return 0;
}

int doVerify(int argc, char** argv)
{
	static const struct option longopts[] = {
		{ "quiet", no_argument, nullptr, 1 },
		{ "verbose", no_argument, nullptr, 2 },
		{ "puppetstrings", no_argument, nullptr, 2 },
		{ nullptr, 0, nullptr, 0 }
	};
	Output output;
	int option;
	while ((option = getopt_long_only(argc, argv, "", longopts, nullptr)) != -1)
	{
		if (option == 1)
			output.quiet = true;
		else if (option != 2)
			printHelp();
	}
	if (optind != argc - 1)
		printHelp();

	const int result = darling_dmg_verify(argv[optind], [](const char* part, uint32_t crc, int valid, void* context) {
		if (!static_cast<Output*>(context)->quiet)
			fprintf(stderr, "%24.24s: %s   CRC32 $%08X\n", part, valid ? "verified" : "INVALID ", crc);
	}, &output);
	if (result < 0)
		return failed("verify", output, darling_dmg_write_error_message());
	if (!output.quiet)
		std::cerr << "hdiutil: verify: checksum of \"" << argv[optind] << "\" is " << (result ? "VALID" : "INVALID") << std::endl;
	return result ? 0 : 1;
}
