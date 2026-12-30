#ifndef PACKAGEBUILDER_H
#define PACKAGEBUILDER_H
#include <CoreFoundation/CoreFoundation.h>
#include <string>
#include <vector>

#include "Package.h"
#include "PackageSignature.h"

// The arguments of a tool, as pkgbuild and productbuild take them: options and paths in any order
class Arguments
{
public:
	Arguments(int argc, char** argv) : m_values(argv + 1, argv + argc) {}
	bool empty() const { return m_next == m_values.size(); }
	std::string next() { return m_values[m_next++]; }
	size_t left() const { return m_values.size() - m_next; }
	// The argument of an option
	std::string value(const std::string& option)
	{
		if (empty())
			throw std::runtime_error(option + " needs an argument");
		return next();
	}
	const std::string& peek(size_t offset = 0) const { return m_values[m_next + offset]; }
private:
	std::vector<std::string> m_values;
	size_t m_next = 0;
};

// What a component property list says about one bundle in a package, and what its Info.plist says
struct BundleInfo
{
	std::string path;                  // from the root of the payload
	std::string identifier, shortVersion, version;
	bool relocatable = true, versionChecked = true, strictIdentifier = true;
	std::string overwriteAction = "upgrade", preinstall, postinstall;
	int scriptTimeout = 0;             // in seconds, or 0 for that of the installer
	std::vector<BundleInfo> children;
};

struct ComponentOptions
{
	std::string root;
	std::vector<std::string> components;
	std::vector<BundleInfo> bundles;
	std::string scripts, identifier, version = "0", installLocation, minimumSystemVersion;
	std::vector<std::string> filters = { "/\\.svn(/|$)", "/CVS(/|$)", "/\\.DS_Store$" };
	Ownership ownership = Ownership::Recommended;
};

// The bundle in this directory; false if there is none
bool readBundle(const std::string& path, BundleInfo& bundle);
// The bundles in a directory, those in others as their children
std::vector<BundleInfo> findBundles(const std::string& root, const std::string& below = "");
// Where a bundle with this path belongs
std::string inferInstallLocation(const std::string& path);
// Fills a directory with the parts of a component package
void buildComponent(const ComponentOptions& options, const std::string& directory);

#endif
