#include "build/PackageBuilder.h"

#import <Foundation/Foundation.h>
#include <cstdio>
#include <libxml/parser.h>
#include <unistd.h>

static void showUsage()
{
	fputs("Usage: pkgbuild [options] --root root-path package-output-path\n"
		"       pkgbuild [options] --component component-path [--component ...] package-output-path\n"
		"       pkgbuild [options] --nopayload --scripts scripts-path package-output-path\n"
		"       pkgbuild --analyze --root root-path plist-output-path\n"
		"\n"
		"  --component-plist path   How the bundles of the root are installed\n"
		"  --scripts path           Directory with preinstall, postinstall and what they use\n"
		"  --identifier id          Identifier of the package\n"
		"  --version version        Version of the package\n"
		"  --install-location path  Where the content is installed\n"
		"  --prior package          Take identifier, version and location from this package\n"
		"  --filter expression      Leave out paths that match (can be repeated)\n"
		"  --ownership mode         recommended, preserve or preserve-other\n"
		"  --compression mode       legacy or latest\n"
		"  --min-os-version version The system version that the package needs\n"
		"  --sign identity          Sign the package\n"
		"  --keychain path          Look for the identity in this keychain\n"
		"  --cert name              Put this certificate into the signature too\n"
		"  --quiet                  Print errors only\n", stderr);
}

static NSArray* componentList(const std::vector<BundleInfo>& bundles, bool top)
{
	NSMutableArray* list = [NSMutableArray array];
	for (const BundleInfo& bundle : bundles)
	{
		NSMutableDictionary* item = [NSMutableDictionary dictionary];
		[item setObject: [NSString stringWithUTF8String: bundle.path.c_str()] forKey: @"RootRelativeBundlePath"];
		[item setObject: [NSString stringWithUTF8String: bundle.overwriteAction.c_str()] forKey: @"BundleOverwriteAction"];
		if (top)
		{
			[item setObject: [NSNumber numberWithBool: bundle.relocatable] forKey: @"BundleIsRelocatable"];
			[item setObject: [NSNumber numberWithBool: bundle.versionChecked] forKey: @"BundleIsVersionChecked"];
			[item setObject: [NSNumber numberWithBool: bundle.strictIdentifier] forKey: @"BundleHasStrictIdentifier"];
			if (!bundle.preinstall.empty())
				[item setObject: [NSString stringWithUTF8String: bundle.preinstall.c_str()] forKey: @"BundlePreInstallScriptPath"];
			if (!bundle.postinstall.empty())
				[item setObject: [NSString stringWithUTF8String: bundle.postinstall.c_str()] forKey: @"BundlePostInstallScriptPath"];
		}
		if (top && bundle.scriptTimeout != 0)
			[item setObject: [NSNumber numberWithInt: bundle.scriptTimeout] forKey: @"BundleInstallScriptTimeout"];
		if (!bundle.children.empty())
			[item setObject: componentList(bundle.children, false) forKey: @"ChildBundles"];
		[list addObject: item];
	}
	return list;
}

static std::vector<BundleInfo> readComponentList(NSArray* list, const std::string& root, const std::string& path)
{
	if (![list isKindOfClass: [NSArray class]])
		throw std::runtime_error(path + ": not a component property list");
	std::vector<BundleInfo> bundles;
	for (NSDictionary* item in list)
	{
		NSString* relative = [item isKindOfClass: [NSDictionary class]] ? [item objectForKey: @"RootRelativeBundlePath"] : nil;
		if (![relative isKindOfClass: [NSString class]])
			throw std::runtime_error(path + ": a bundle without RootRelativeBundlePath");
		BundleInfo bundle;
		if (!readBundle(root + "/" + [relative UTF8String], bundle))
			throw std::runtime_error(path + ": there is no bundle at " + [relative UTF8String] + " in the root");
		bundle.path = [relative UTF8String];
		auto flag = [item](NSString* key, bool& value) {
			if ([item objectForKey: key] != nil)
				value = [[item objectForKey: key] boolValue];
		};
		auto text = [item](NSString* key, std::string& value) {
			if ([item objectForKey: key] != nil)
				value = [[[item objectForKey: key] description] UTF8String];
		};
		flag(@"BundleIsRelocatable", bundle.relocatable);
		flag(@"BundleIsVersionChecked", bundle.versionChecked);
		flag(@"BundleHasStrictIdentifier", bundle.strictIdentifier);
		text(@"BundleOverwriteAction", bundle.overwriteAction);
		text(@"BundlePreInstallScriptPath", bundle.preinstall);
		text(@"BundlePostInstallScriptPath", bundle.postinstall);
		bundle.scriptTimeout = [[item objectForKey: @"BundleInstallScriptTimeout"] intValue];
		if ([item objectForKey: @"BundlePreviousNames"] != nil)
			fprintf(stderr, "pkgbuild: warning: BundlePreviousNames of %s is not supported and is left out\n", bundle.path.c_str());
		if ([item objectForKey: @"ChildBundles"] != nil)
			bundle.children = readComponentList([item objectForKey: @"ChildBundles"], root, path);
		bundles.push_back(bundle);
	}
	return bundles;
}

// Settings of an earlier list stay for the bundles that are still there
static void keepSettings(std::vector<BundleInfo>& bundles, const std::vector<BundleInfo>& earlier)
{
	for (BundleInfo& bundle : bundles)
	{
		for (const BundleInfo& old : earlier)
		{
			if (old.path != bundle.path)
				continue;
			const std::vector<BundleInfo> children = bundle.children;
			bundle = old;
			bundle.children = children;
			keepSettings(bundle.children, old.children);
		}
	}
}

static void takeFromPrior(const std::string& path, ComponentOptions& options, bool hasVersion)
{
	TemporaryDirectory scratch;
	const std::map<std::string, std::string> files = extractFiles(path, "PackageInfo", scratch.path());
	if (files.size() != 1)
		throw std::runtime_error(path + ": not a component package");
	xmlDocPtr document = xmlReadFile(files.begin()->second.c_str(), nullptr, XML_PARSE_NONET);
	xmlNodePtr info = document != nullptr ? xmlDocGetRootElement(document) : nullptr;
	if (info == nullptr)
		throw std::runtime_error(path + ": its PackageInfo is damaged");
	auto attribute = [info](const char* name) {
		xmlChar* value = xmlGetProp(info, (const xmlChar*) name);
		const std::string result = value != nullptr ? (const char*) value : "";
		xmlFree(value);
		return result;
	};
	if (options.identifier.empty())
		options.identifier = attribute("identifier");
	if (options.installLocation.empty())
		options.installLocation = attribute("install-location");
	if (!hasVersion)
		options.version = std::to_string(atoi(attribute("version").c_str()) + 1);
	xmlFreeDoc(document);
}

static int run(int argc, char** argv)
{
	Arguments arguments(argc, argv);
	ComponentOptions options;
	SigningOptions signing;
	std::string output, propertyList, prior, ownership, compression;
	bool analyze = false, noPayload = false, quiet = false, hasVersion = false, hasFilters = false;
	while (!arguments.empty())
	{
		const std::string option = arguments.next();
		auto value = [&] { return arguments.value(option); };
		if (option == "--root")
			options.root = value();
		else if (option == "--component")
			options.components.push_back(value());
		else if (option == "--component-plist")
			propertyList = value();
		else if (option == "--scripts")
			options.scripts = value();
		else if (option == "--identifier")
			options.identifier = value();
		else if (option == "--version")
		{
			options.version = value();
			hasVersion = true;
		}
		else if (option == "--install-location")
			options.installLocation = value();
		else if (option == "--min-os-version")
			options.minimumSystemVersion = value();
		else if (option == "--prior")
			prior = value();
		else if (option == "--ownership")
			ownership = value();
		else if (option == "--compression")
			compression = value();
		else if (option == "--filter")
		{
			if (!hasFilters)
				options.filters.clear();
			hasFilters = true;
			options.filters.push_back(value());
		}
		else if (option == "--analyze")
			analyze = true;
		else if (option == "--nopayload")
			noPayload = true;
		else if (option == "--quiet")
			quiet = true;
		else if (signing.parse(option, value))
			;
		else if (option[0] == '-' || !output.empty())
		{
			fprintf(stderr, option[0] == '-' ? "pkgbuild: error: unknown or unsupported option %s\n" : "pkgbuild: error: more than one output path: %s\n", option.c_str());
			showUsage();
			return 1;
		}
		else
			output = option;
	}
	if (int(!options.root.empty()) + int(!options.components.empty()) + int(noPayload) != 1 || output.empty())
	{
		showUsage();
		return 1;
	}
	// what is copied from an argument has no slash at the end
	for (std::string* path : { &options.root, &options.scripts })
	{
		while (path->size() > 1 && path->back() == '/')
			path->pop_back();
	}
	for (std::string& path : options.components)
	{
		while (path.size() > 1 && path.back() == '/')
			path.pop_back();
	}

	auto say = [quiet](const std::string& message) {
		if (!quiet)
			printf("pkgbuild: %s\n", message.c_str());
	};
	std::vector<BundleInfo> given;
	if (!propertyList.empty())
	{
		if (options.root.empty())
			throw std::runtime_error("--component-plist needs --root");
		NSData* data = [NSData dataWithContentsOfFile: [NSString stringWithUTF8String: propertyList.c_str()]];
		if (data == nil)
			failWithErrno(propertyList);
		given = readComponentList([NSPropertyListSerialization propertyListWithData: data options: 0 format: nullptr error: nullptr], options.root, propertyList);
	}
	if (!options.root.empty() && (analyze || propertyList.empty()))
	{
		say("Inferring bundle components from contents of " + options.root);
		options.bundles = findBundles(options.root);
		if (analyze)
			keepSettings(options.bundles, given);
	}
	else
		options.bundles = given;

	if (analyze)
	{
		if (options.root.empty())
			throw std::runtime_error("--analyze needs --root");
		NSData* data = [NSPropertyListSerialization dataWithPropertyList: componentList(options.bundles, true) format: NSPropertyListXMLFormat_v1_0 options: 0 error: nullptr];
		writeFile(output, std::string((const char*) [data bytes], [data length]));
		say("Writing new component property list to " + output);
		return 0;
	}

	if (ownership == "preserve")
		options.ownership = Ownership::Preserve;
	else if (ownership == "preserve-other")
		options.ownership = Ownership::PreserveOther;
	else if (!ownership.empty() && ownership != "recommended")
		throw std::runtime_error("--ownership is recommended, preserve or preserve-other");
	// "latest" lets the tool choose, and what it chooses is the format that every version reads
	if (!compression.empty() && compression != "legacy" && compression != "latest")
		throw std::runtime_error("--compression is legacy or latest");
	if (!prior.empty())
		takeFromPrior(prior, options, hasVersion);
	if (options.components.size() == 1)
	{
		BundleInfo bundle;
		readBundle(options.components[0], bundle);
		if (options.identifier.empty())
			options.identifier = bundle.identifier;
	}
	if (options.identifier.empty())
		throw std::runtime_error("The package needs an --identifier");
	if (options.installLocation.empty())
		options.installLocation = options.components.empty() ? "/" : inferInstallLocation(options.components[0]);
	if (options.installLocation[0] != '/')
		throw std::runtime_error("The install location has to be an absolute path");

	for (const BundleInfo& bundle : options.bundles)
		say("Adding component at " + bundle.path);
	for (const std::string& path : options.components)
		say("Adding component at " + path);
	for (const char* script : { "preinstall", "postinstall" })
	{
		if (!options.scripts.empty() && access((options.scripts + "/" + script).c_str(), F_OK) == 0)
			say(std::string("Adding top-level ") + script + " script");
	}
	const std::unique_ptr<SigningIdentity> identity = signing.identity("pkgbuild", "package", quiet);
	TemporaryDirectory parts;
	buildComponent(options, parts.path());
	flattenPackage(parts.path(), output, Archives::None, identity.get());
	say("Wrote package to " + output);
	return 0;
}

int main_pkgbuild(int argc, char** argv)
{
	@autoreleasepool
	{
		try
		{
			return run(argc, argv);
		}
		catch (const std::exception& e)
		{
			fprintf(stderr, "pkgbuild: error: %s\n", e.what());
			return 1;
		}
	}
}
