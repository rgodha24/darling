#include "PackageBuilder.h"

#import <Foundation/Foundation.h>
#include <map>
#include <sstream>
#include <unistd.h>

static std::string stringValue(NSDictionary* dictionary, NSString* key)
{
	id value = [dictionary objectForKey: key];
	return [value isKindOfClass: [NSString class]] ? [value UTF8String] : "";
}

bool readBundle(const std::string& path, BundleInfo& bundle)
{
	NSURL* url = [NSURL fileURLWithPath: [NSString stringWithUTF8String: path.c_str()] isDirectory: YES];
	NSDictionary* info = [(NSDictionary*) CFBundleCopyInfoDictionaryInDirectory((CFURLRef) url) autorelease];
	bundle.identifier = stringValue(info, @"CFBundleIdentifier");
	bundle.shortVersion = stringValue(info, @"CFBundleShortVersionString");
	bundle.version = stringValue(info, @"CFBundleVersion");
	return !bundle.identifier.empty();
}

std::vector<BundleInfo> findBundles(const std::string& root, const std::string& below)
{
	std::vector<BundleInfo> bundles;
	for (const std::string& name : directoryContents(root + "/" + below))
	{
		const std::string path = below.empty() ? name : below + "/" + name;
		struct stat st;
		if (lstat((root + "/" + path).c_str(), &st) != 0 || !S_ISDIR(st.st_mode))
			continue;
		std::vector<BundleInfo> inside = findBundles(root, path);
		BundleInfo bundle;
		if (name.rfind('.') != std::string::npos && name.rfind('.') != 0 && readBundle(root + "/" + path, bundle))
		{
			bundle.path = path;
			bundle.children = inside;
			bundles.push_back(bundle);
		}
		else
			bundles.insert(bundles.end(), inside.begin(), inside.end());
	}
	return bundles;
}

std::string inferInstallLocation(const std::string& path)
{
	static const std::map<std::string, std::string> locations = {
		{ "app", "/Applications" },
		{ "framework", "/Library/Frameworks" },
		{ "prefPane", "/Library/PreferencePanes" },
		{ "kext", "/Library/Extensions" },
		{ "qlgenerator", "/Library/QuickLook" },
		{ "mdimporter", "/Library/Spotlight" },
		{ "saver", "/Library/Screen Savers" },
		{ "component", "/Library/Audio/Plug-Ins/Components" },
		{ "vst", "/Library/Audio/Plug-Ins/VST" },
		{ "vst3", "/Library/Audio/Plug-Ins/VST3" },
		{ "colorPicker", "/Library/ColorPickers" },
	};
	NSString* extension = [[NSString stringWithUTF8String: path.c_str()] pathExtension];
	const auto known = locations.find([extension UTF8String]);
	if (known == locations.end())
		throw std::runtime_error("Unable to infer the install location of " + path + ", it has to be given");
	return known->second;
}

static void writeBundles(std::ostream& xml, const std::vector<BundleInfo>& bundles)
{
	for (const BundleInfo& bundle : bundles)
	{
		xml << "    <bundle path=\"./" << xmlEscape(bundle.path) << "\" id=\"" << xmlEscape(bundle.identifier) << '"';
		if (!bundle.shortVersion.empty())
			xml << " CFBundleShortVersionString=\"" << xmlEscape(bundle.shortVersion) << '"';
		if (!bundle.version.empty())
			xml << " CFBundleVersion=\"" << xmlEscape(bundle.version) << '"';
		xml << "/>\n";
		writeBundles(xml, bundle.children);
	}
}

template <typename F> static void writeBundleList(std::ostream& xml, const char* element, const std::vector<BundleInfo>& bundles, F included)
{
	std::string list;
	for (const BundleInfo& bundle : bundles)
	{
		if (included(bundle))
			list += "        <bundle id=\"" + xmlEscape(bundle.identifier) + "\"/>\n";
	}
	if (list.empty())
		xml << "    <" << element << "/>\n";
	else
		xml << "    <" << element << ">\n" << list << "    </" << element << ">\n";
}

// QUIRK: Apple does not document PackageInfo. Evidence: the ones in the packages that these projects made with pkgbuild on macOS 13 to 15 and
// publish: cli/cli 2.62.0, git-credential-manager 2.6.0, Homebrew 4.4.6 (minimumSystemVersion, timeout), Nudge 2.0.12, Outset 4.1.2 (bundles).
// component-id: "Flat Package Format", s.sudre.free.fr/Stuff/Ivanhoe/FLAT.html. Test: tests/package-tools.sh.
static std::string packageInfo(const ComponentOptions& options, const std::vector<BundleInfo>& bundles, const Payload* payload)
{
	std::stringstream xml;
	xml << "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<pkg-info overwrite-permissions=\"true\" relocatable=\"false\" identifier=\"" << xmlEscape(options.identifier) <<
		"\" postinstall-action=\"none\" version=\"" << xmlEscape(options.version) << "\" format-version=\"2\" generator-version=\"Darling pkgbuild\"";
	if (!options.minimumSystemVersion.empty())
		xml << " minimumSystemVersion=\"" << xmlEscape(options.minimumSystemVersion) << '"';
	if (payload != nullptr)
		xml << " install-location=\"" << xmlEscape(options.installLocation) << '"';
	xml << " auth=\"root\">\n";
	if (payload != nullptr)
		xml << "    <payload numberOfFiles=\"" << payload->count() << "\" installKBytes=\"" << payload->kilobytes() << "\"/>\n";
	writeBundles(xml, bundles);
	writeBundleList(xml, "bundle-version", bundles, [](const BundleInfo& bundle) { return bundle.versionChecked; });
	writeBundleList(xml, "upgrade-bundle", bundles, [](const BundleInfo& bundle) { return bundle.overwriteAction == "upgrade"; });
	writeBundleList(xml, "update-bundle", bundles, [](const BundleInfo& bundle) { return bundle.overwriteAction == "update"; });
	xml << "    <atomic-update-bundle/>\n";
	writeBundleList(xml, "strict-identifier", bundles, [](const BundleInfo& bundle) { return bundle.strictIdentifier; });
	writeBundleList(xml, "relocate", bundles, [](const BundleInfo& bundle) { return bundle.relocatable; });

	std::stringstream scripts;
	auto script = [&](const char* element, const std::string& path, const std::string& component, int timeout) {
		if (access((options.scripts + "/" + path).c_str(), F_OK) != 0)
			throw std::runtime_error("There is no script " + path + " in " + (options.scripts.empty() ? "the package without --scripts" : options.scripts));
		if (access((options.scripts + "/" + path).c_str(), X_OK) != 0)
			throw std::runtime_error(options.scripts + "/" + path + ": the script is not executable");
		scripts << "        <" << element << " file=\"./" << xmlEscape(path) << '"';
		if (!component.empty())
			scripts << " component-id=\"" << xmlEscape(component) << '"';
		if (timeout != 0)
			scripts << " timeout=\"" << timeout << '"';
		scripts << "/>\n";
	};
	for (const char* name : { "preinstall", "postinstall" })
	{
		if (!options.scripts.empty() && access((options.scripts + "/" + name).c_str(), F_OK) == 0)
			script(name, name, "", 0);
	}
	for (const BundleInfo& bundle : bundles)
	{
		if (!bundle.preinstall.empty())
			script("preinstall", bundle.preinstall, bundle.identifier, bundle.scriptTimeout);
		if (!bundle.postinstall.empty())
			script("postinstall", bundle.postinstall, bundle.identifier, bundle.scriptTimeout);
	}
	if (!scripts.str().empty())
		xml << "    <scripts>\n" << scripts.str() << "    </scripts>\n";
	xml << "</pkg-info>\n";
	return xml.str();
}

void buildComponent(const ComponentOptions& options, const std::string& directory)
{
	std::vector<BundleInfo> bundles = options.bundles;
	std::unique_ptr<Payload> payload;
	if (!options.root.empty() || !options.components.empty())
	{
		payload.reset(new Payload(options.ownership, true));
		for (const std::string& filter : options.filters)
			payload->addFilter(filter);
	}
	if (!options.root.empty())
		payload->addRoot(options.root);
	for (const std::string& path : options.components)
	{
		BundleInfo bundle;
		if (!readBundle(path, bundle))
			throw std::runtime_error("\"" + path + "\" is not a bundle with an identifier, and only bundles can be components");
		bundle.path = path.substr(path.rfind('/') + 1);
		bundle.children = findBundles(path);
		for (BundleInfo& child : bundle.children)
			child.path = bundle.path + "/" + child.path;
		payload->addItem(path, bundle.path);
		bundles.push_back(bundle);
	}

	if (!options.scripts.empty())
		archiveDirectory(options.scripts, directory + "/Scripts");
	if (payload)
	{
		payload->writeArchive(directory + "/Payload");
		payload->writeBom(directory + "/Bom");
	}
	writeFile(directory + "/PackageInfo", packageInfo(options, bundles, payload.get()));
}
