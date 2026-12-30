#include "build/Package.h"
#include "build/PackageSignature.h"

#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>

// The commands of pkgutil that work on package files. Returns whether this is one of them, and then what to exit with.
bool main_pkgutil_flat(int argc, char** argv, int& status)
{
	bool force = false;
	int first = 1;
	while (first < argc && (strcmp(argv[first], "--force") == 0 || strcmp(argv[first], "-f") == 0 || strcmp(argv[first], "--verbose") == 0 || strcmp(argv[first], "-v") == 0))
		force = strstr(argv[first++], "f") != nullptr || force;
	if (first == argc)
		return false;
	const std::string command = argv[first];
	const int left = argc - first - 1;
	const std::string path = left > 0 ? argv[first + 1] : "", target = left > 1 ? argv[first + 2] : "";

	const bool expand = command == "--expand" || command == "--expand-full", flatten = command == "--flatten" || command == "--flatten-full";
	if (!expand && !flatten && command != "--bom" && command != "--payload-files" && command != "--check-signature")
		return false;
	if (left != (expand || flatten ? 2 : 1))
		throw std::runtime_error(command + (expand ? " needs a package and a new directory" : flatten ? " needs a directory and a new package" : " needs a package"));

	const Archives archives = command == "--expand-full" || command == "--flatten-full" ? Archives::ScriptsAndPayloads : Archives::Scripts;
	status = 0;
	if (expand)
		expandPackage(path, target, archives);
	else if (flatten)
	{
		if (access((path + "/PackageInfo").c_str(), F_OK) != 0 && access((path + "/Distribution").c_str(), F_OK) != 0)
			throw std::runtime_error(path + ": has no PackageInfo and no Distribution");
		if (!force && access(target.c_str(), F_OK) == 0)
			throw std::runtime_error(target + ": exists already");
		flattenPackage(path, target, archives, nullptr);
	}
	else if (command == "--check-signature")
		status = checkPackageSignature(path) ? 0 : 1;
	else if (command == "--bom")
	{
		char directory[] = "/tmp/pkgutil.bom.XXXXXX";
		if (mkdtemp(directory) == nullptr)
			failWithErrno(directory);
		for (const auto& file : extractFiles(path, "Bom", directory))
			printf("%s\n", file.second.c_str());
	}
	else
	{
		TemporaryDirectory scratch;
		for (const auto& file : extractFiles(path, "Payload", scratch.path()))
		{
			for (const std::string& name : listArchive(file.second))
				printf("%s\n", name.c_str());
		}
	}
	return true;
}
