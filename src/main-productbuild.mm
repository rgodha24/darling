#include "build/PackageBuilder.h"

#import <Foundation/Foundation.h>
#include <copyfile.h>
#include <cstdio>
#include <libxml/parser.h>
#include <libxml/uri.h>
#include <libxml/xpath.h>
#include <set>
#include <sstream>
#include <unistd.h>

namespace
{
	struct Source
	{
		enum Kind { Bundle, Root, Package } kind;
		std::string path, installLocation;
	};

	// A component package inside of the product
	struct Part
	{
		std::string name;              // of its directory there
		std::string identifier, version, kilobytes, minimumSystemVersion, installLocation, bundles;
	};

	struct Requirements
	{
		std::vector<std::string> systems;
		std::string architectures = "x86_64,arm64", ram, bundles;
		bool allBundles = true, home = false;
	};

	typedef std::unique_ptr<xmlDoc, void (*)(xmlDocPtr)> Document;
}

static void showUsage()
{
	fputs("Usage: productbuild [options] --component component-path [install-path] product-output-path\n"
		"       productbuild [options] --root root-path install-path product-output-path\n"
		"       productbuild [options] --package package-path [install-path] product-output-path\n"
		"       productbuild [options] --distribution distribution-path product-output-path\n"
		"       productbuild --synthesize [options] --package package-path distribution-output-path\n"
		"\n"
		"  --package-path path      Look for the packages of the distribution here too\n"
		"  --resources path         Add the files of this directory\n"
		"  --scripts path           Add the programs that system.run() of the distribution uses\n"
		"  --plugins path           Add plug-ins for the Installer application\n"
		"  --product path           Property list with requirements for a synthesized distribution\n"
		"  --identifier id          Identifier of the product\n"
		"  --version version        Version of the product\n"
		"  --ui type                User interface of the choices of a synthesized distribution\n"
		"  --sign identity          Sign the product\n"
		"  --keychain path          Look for the identity in this keychain\n"
		"  --cert name              Put this certificate into the signature too\n"
		"  --quiet                  Print errors only\n", stderr);
}

static std::string lastComponent(const std::string& path)
{
	return path.substr(path.rfind('/') + 1);
}

static void makeDirectory(const std::string& path)
{
	if (mkdir(path.c_str(), 0755) != 0 && errno != EEXIST)
		failWithErrno(path);
}

static void copyContents(const std::string& from, const std::string& to)
{
	makeDirectory(to);
	for (const std::string& name : directoryContents(from))
	{
		if (name == ".DS_Store" || name == ".svn" || name == "CVS")
			continue;
		if (copyfile((from + "/" + name).c_str(), (to + "/" + name).c_str(), nullptr, COPYFILE_ALL | COPYFILE_RECURSIVE | COPYFILE_NOFOLLOW) != 0)
			failWithErrno(from + "/" + name);
	}
}

static Document parseXml(const std::string& path)
{
	Document document(xmlReadFile(path.c_str(), nullptr, XML_PARSE_NONET | XML_PARSE_NOWARNING | XML_PARSE_NOERROR), xmlFreeDoc);
	if (!document || xmlDocGetRootElement(document.get()) == nullptr)
	{
		const xmlError* error = xmlGetLastError();
		throw std::runtime_error(path + ": " + (error != nullptr && error->message != nullptr ? "line " + std::to_string(error->line) + ": " + error->message : "not an XML file"));
	}
	return document;
}

static std::string attribute(xmlNodePtr node, const char* name)
{
	xmlChar* value = xmlGetProp(node, (const xmlChar*) name);
	const std::string result = value != nullptr ? (const char*) value : "";
	xmlFree(value);
	return result;
}

static std::vector<xmlNodePtr> selectNodes(xmlDocPtr document, const char* expression)
{
	std::vector<xmlNodePtr> nodes;
	xmlXPathContextPtr context = xmlXPathNewContext(document);
	xmlXPathObjectPtr result = xmlXPathEvalExpression((const xmlChar*) expression, context);
	for (int i = 0; result != nullptr && result->nodesetval != nullptr && i < result->nodesetval->nodeNr; i++)
		nodes.push_back(result->nodesetval->nodeTab[i]);
	xmlXPathFreeObject(result);
	xmlXPathFreeContext(context);
	return nodes;
}

static Part describePart(const std::string& directory, const std::string& name)
{
	const std::string path = directory + "/" + name + "/PackageInfo";
	if (access(path.c_str(), F_OK) != 0)
		throw std::runtime_error(name + " is not a component package");
	const Document document = parseXml(path);
	const xmlNodePtr root = xmlDocGetRootElement(document.get());
	Part part;
	part.name = name;
	part.identifier = attribute(root, "identifier");
	part.version = attribute(root, "version");
	part.minimumSystemVersion = attribute(root, "minimumSystemVersion");
	part.installLocation = attribute(root, "install-location");
	part.kilobytes = "0";
	for (xmlNodePtr payload : selectNodes(document.get(), "/pkg-info/payload"))
		part.kilobytes = attribute(payload, "installKBytes");
	std::set<std::string> checked;
	for (xmlNodePtr bundle : selectNodes(document.get(), "/pkg-info/bundle-version/bundle"))
		checked.insert(attribute(bundle, "id"));
	for (xmlNodePtr bundle : selectNodes(document.get(), "/pkg-info/bundle"))
	{
		std::string bundlePath = attribute(bundle, "path");
		if (checked.count(attribute(bundle, "id")) == 0)
			continue;
		if (bundlePath.compare(0, 2, "./") == 0)
			bundlePath.erase(0, 2);
		part.bundles += "            <bundle CFBundleShortVersionString=\"" + xmlEscape(attribute(bundle, "CFBundleShortVersionString")) + "\" CFBundleVersion=\"" +
			xmlEscape(attribute(bundle, "CFBundleVersion")) + "\" id=\"" + xmlEscape(attribute(bundle, "id")) + "\" path=\"" + xmlEscape(bundlePath) + "\"/>\n";
	}
	return part;
}

static std::string bundleVersion(const Part& part)
{
	return part.bundles.empty() ? "        <bundle-version/>\n" : "        <bundle-version>\n" + part.bundles + "        </bundle-version>\n";
}

static std::string partReference(const Part& part)
{
	xmlChar* escaped = xmlURIEscapeStr((const xmlChar*) part.name.c_str(), nullptr);
	const std::string reference = std::string("#") + (const char*) escaped;
	xmlFree(escaped);
	return reference;
}

/* ---- a distribution that is made here ---- */

// The elements are those of Apple's Distribution XML Reference. QUIRK: which of them productbuild writes, and the bundle-version lists, are as
// in the products of Homebrew 4.4.6, Nudge 2.0.12 and Outset 4.1.2, made on macOS 12 to 15. Test: tests/package-tools.sh.

static Requirements readRequirements(const std::string& path)
{
	Requirements requirements;
	if (path.empty())
		return requirements;
	NSData* data = [NSData dataWithContentsOfFile: [NSString stringWithUTF8String: path.c_str()]];
	if (data == nil)
		failWithErrno(path);
	NSDictionary* values = [NSPropertyListSerialization propertyListWithData: data options: 0 format: nullptr error: nullptr];
	if (![values isKindOfClass: [NSDictionary class]])
		throw std::runtime_error(path + ": not a property list with requirements");

	auto list = [&](NSString* key, Class type) {
		NSArray* items = [values objectForKey: key];
		if (items != nil && ![items isKindOfClass: [NSArray class]])
			throw std::runtime_error(path + ": " + [key UTF8String] + " has to be an array");
		for (id item in items)
		{
			if (![item isKindOfClass: type])
				throw std::runtime_error(path + ": " + [key UTF8String] + " has an item of the wrong type");
		}
		return items;
	};
	for (NSString* key in values)
	{
		if ([key isEqualToString: @"os"])
		{
			for (NSString* version in [list(key, [NSString class]) sortedArrayUsingComparator: ^(id a, id b) { return [a compare: b options: NSNumericSearch]; }])
				requirements.systems.push_back([version UTF8String]);
		}
		else if ([key isEqualToString: @"arch"])
			requirements.architectures = [[list(key, [NSString class]) componentsJoinedByString: @","] UTF8String];
		else if ([key isEqualToString: @"ram"])
			requirements.ram = [[[values objectForKey: key] description] UTF8String];
		else if ([key isEqualToString: @"home"])
			requirements.home = [[values objectForKey: key] boolValue];
		else if ([key isEqualToString: @"all-bundles"])
			requirements.allBundles = [[values objectForKey: key] boolValue];
		else if ([key isEqualToString: @"bundle"])
		{
			for (NSDictionary* bundle in list(key, [NSDictionary class]))
			{
				if ([bundle objectForKey: @"id"] == nil || [bundle objectForKey: @"path"] == nil)
					throw std::runtime_error(path + ": a required bundle needs an id and a path");
				requirements.bundles += "            <bundle";
				for (NSString* name in @[ @"id", @"path", @"CFBundleShortVersionString" ])
				{
					if ([bundle objectForKey: name] != nil)
						requirements.bundles += std::string(" ") + [name UTF8String] + "=\"" + xmlEscape([[[bundle objectForKey: name] description] UTF8String]) + "\"";
				}
				if ([[bundle objectForKey: @"search"] boolValue])
					requirements.bundles += " search=\"true\"";
				requirements.bundles += "/>\n";
			}
		}
		else
			throw std::runtime_error(path + ": the requirement " + [key UTF8String] + " is not supported");
	}
	return requirements;
}

// The release that a version is an update of: 10.6 for 10.6.2, 12 for 12.3
static std::string releaseOf(const std::string& version)
{
	const size_t first = version.find('.');
	return version.substr(0, version.compare(0, 3, "10.") == 0 ? version.find('.', first + 1) : first);
}

static bool isOlder(const std::string& a, const std::string& b)
{
	return [[NSString stringWithUTF8String: a.c_str()] compare: [NSString stringWithUTF8String: b.c_str()] options: NSNumericSearch] == NSOrderedAscending;
}

// The product needs what each of its packages needs
static void raiseSystems(std::vector<std::string>& systems, const std::string& minimum)
{
	const bool any = systems.empty();
	bool replaces = false;
	while (!systems.empty() && isOlder(systems[0], minimum))
	{
		systems.erase(systems.begin());
		replaces = systems.empty() || isOlder(minimum, releaseOf(systems[0]));
	}
	if (any || replaces)
		systems.insert(systems.begin(), minimum);
}

static std::string synthesize(const std::vector<Part>& parts, Requirements requirements, const std::string& identifier, const std::string& version, const std::string& ui)
{
	std::stringstream xml;
	xml << "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<installer-gui-script minSpecVersion=\"1\">\n";
	if (!identifier.empty())
		xml << "    <product id=\"" << xmlEscape(identifier) << "\" version=\"" << xmlEscape(version.empty() ? "0" : version) << "\"/>\n";
	for (const Part& part : parts)
	{
		xml << "    <pkg-ref id=\"" << xmlEscape(part.identifier) << "\">\n" << bundleVersion(part) << "    </pkg-ref>\n";
		if (!part.minimumSystemVersion.empty())
			raiseSystems(requirements.systems, part.minimumSystemVersion);
	}
	if (requirements.home)
		xml << "    <domains enable_anywhere=\"false\" enable_currentUserHome=\"true\" enable_localSystem=\"true\"/>\n";
	xml << "    <options customize=\"never\" require-scripts=\"false\" hostArchitectures=\"" << xmlEscape(requirements.architectures) << "\"/>\n";
	if (!requirements.systems.empty())
	{
		xml << "    <volume-check>\n        <allowed-os-versions>\n";
		for (size_t i = 0; i < requirements.systems.size(); i++)
		{
			xml << "            <os-version min=\"" << xmlEscape(requirements.systems[i]) << '"';
			if (i + 1 < requirements.systems.size())
				xml << " before=\"" << xmlEscape(releaseOf(requirements.systems[i + 1])) << '"';
			xml << "/>\n";
		}
		xml << "        </allowed-os-versions>\n    </volume-check>\n";
	}
	if (!requirements.ram.empty() || !requirements.bundles.empty())
	{
		xml << "    <installation-check>\n";
		if (!requirements.ram.empty())
			xml << "        <ram min-gb=\"" << xmlEscape(requirements.ram) << "\"/>\n";
		if (!requirements.bundles.empty())
			xml << "        <required-bundles all=\"" << (requirements.allBundles ? "true" : "false") << "\">\n" << requirements.bundles << "        </required-bundles>\n";
		xml << "    </installation-check>\n";
	}
	xml << "    <choices-outline" << (ui.empty() ? "" : " ui=\"" + xmlEscape(ui) + "\"") << ">\n        <line choice=\"default\">\n";
	for (const Part& part : parts)
		xml << "            <line choice=\"" << xmlEscape(part.identifier) << "\"/>\n";
	xml << "        </line>\n    </choices-outline>\n    <choice id=\"default\"/>\n";
	for (const Part& part : parts)
	{
		xml << "    <choice id=\"" << xmlEscape(part.identifier) << "\" visible=\"false\"";
		if (!part.installLocation.empty())
			xml << " customLocation=\"" << xmlEscape(part.installLocation) << '"';
		xml << ">\n        <pkg-ref id=\"" << xmlEscape(part.identifier) << "\"/>\n    </choice>\n    <pkg-ref id=\"" << xmlEscape(part.identifier) << "\" version=\"" <<
			xmlEscape(part.version) << "\" onConclusion=\"none\" installKBytes=\"" << xmlEscape(part.kilobytes) << "\">" << xmlEscape(partReference(part)) << "</pkg-ref>\n";
	}
	xml << "</installer-gui-script>\n";
	return xml.str();
}

/* ---- a distribution that is given ---- */

static void setAttribute(xmlNodePtr node, const char* name, const std::string& value)
{
	if (attribute(node, name).empty())
		xmlSetProp(node, (const xmlChar*) name, (const xmlChar*) value.c_str());
}

// Puts the packages that the distribution refers to into the product, and makes the references point there
template <typename F> static void adoptDistribution(xmlDocPtr document, const std::string& directory, std::vector<std::string> searchPaths, F say)
{
	std::map<std::string, Part> parts;
	searchPaths.push_back(".");
	for (xmlNodePtr node : selectNodes(document, "//pkg-ref"))
	{
		xmlChar* content = xmlNodeGetContent(node);
		std::string reference = (const char*) content;
		xmlFree(content);
		const size_t first = reference.find_first_not_of(" \t\r\n");
		if (first == std::string::npos)
			continue;
		reference = reference.substr(first, reference.find_last_not_of(" \t\r\n") - first + 1);
		if (reference.compare(0, 5, "http:") == 0 || reference.compare(0, 6, "https:") == 0)
			continue;
		reference.erase(0, reference[0] == '#' ? 1 : reference.compare(0, 5, "file:") == 0 ? 5 : 0);
		char* decoded = xmlURIUnescapeString(reference.c_str(), 0, nullptr);
		const std::string relative = decoded;
		xmlFree(decoded);

		const std::string name = lastComponent(relative);
		if (parts.count(name) == 0)
		{
			std::string found;
			for (const std::string& path : searchPaths)
			{
				if (found.empty() && access((path + "/" + relative).c_str(), F_OK) == 0)
					found = path + "/" + relative;
			}
			if (found.empty())
				throw std::runtime_error("Cannot find the package " + relative + " of the distribution, use --package-path for its directory");
			say("Adding package at " + found);
			expandPackage(found, directory + "/" + name, Archives::None);
			parts[name] = describePart(directory, name);
		}
		const Part& part = parts[name];
		xmlChar* escaped = xmlEncodeSpecialChars(document, (const xmlChar*) partReference(part).c_str());
		// only the text is replaced, the reference can have elements too
		for (xmlNodePtr child = node->children; child != nullptr;)
		{
			xmlNodePtr next = child->next;
			if (child->type == XML_TEXT_NODE || child->type == XML_CDATA_SECTION_NODE)
			{
				xmlUnlinkNode(child);
				xmlFreeNode(child);
			}
			child = next;
		}
		xmlNodeAddContent(node, escaped);
		xmlFree(escaped);
		setAttribute(node, "packageIdentifier", part.identifier);
		setAttribute(node, "version", part.version);
		setAttribute(node, "installKBytes", part.kilobytes);

		xmlNodePtr versions = xmlNewChild(xmlDocGetRootElement(document), nullptr, (const xmlChar*) "pkg-ref", nullptr);
		xmlSetProp(versions, (const xmlChar*) "id", (const xmlChar*) attribute(node, "id").c_str());
		const std::string text = bundleVersion(part);
		xmlNodePtr parsed = nullptr;
		if (xmlParseBalancedChunkMemory(document, nullptr, nullptr, 0, (const xmlChar*) text.c_str(), &parsed) == 0)
			xmlAddChildList(versions, parsed);
	}
}

/* ---- the commands ---- */

static int runProductbuild(int argc, char** argv)
{
	Arguments arguments(argc, argv);
	SigningOptions signing;
	std::vector<Source> components;
	std::vector<std::string> searchPaths;
	std::string distribution, resources, scripts, plugins, product, identifier, version, ui, output;
	bool onlyDistribution = false, quiet = false;
	while (!arguments.empty())
	{
		const std::string option = arguments.next();
		auto value = [&] { return arguments.value(option); };
		// an install path is optional: what follows is one if it is absolute and not the output, which is the last argument
		auto installPath = [&] { return arguments.left() > 1 && arguments.peek()[0] == '/' ? arguments.next() : std::string(); };
		if (option == "--component")
		{
			const std::string path = value();
			components.push_back({ Source::Bundle, path, installPath() });
		}
		else if (option == "--package")
		{
			const std::string path = value();
			components.push_back({ Source::Package, path, installPath() });
		}
		else if (option == "--root")
		{
			const std::string path = value();
			components.push_back({ Source::Root, path, value() });
		}
		else if (option == "--distribution")
			distribution = value();
		else if (option == "--package-path")
			searchPaths.push_back(value());
		else if (option == "--resources")
			resources = value();
		else if (option == "--scripts")
			scripts = value();
		else if (option == "--plugins")
			plugins = value();
		else if (option == "--product")
			product = value();
		else if (option == "--identifier")
			identifier = value();
		else if (option == "--version")
			version = value();
		else if (option == "--ui")
			ui = value();
		else if (option == "--component-compression")
		{
			const std::string mode = value();
			// gzip is what "auto" chooses too, every version reads it
			if (mode != "legacy" && mode != "auto" && mode != "default")
				throw std::runtime_error("--component-compression " + mode + " is not supported");
		}
		else if (option == "--synthesize")
			onlyDistribution = true;
		else if (option == "--quiet")
			quiet = true;
		else if (signing.parse(option, value))
			;
		else if (option[0] == '-' || !output.empty())
		{
			fprintf(stderr, option[0] == '-' ? "productbuild: error: unknown or unsupported option %s\n" : "productbuild: error: more than one output path: %s\n", option.c_str());
			showUsage();
			return 1;
		}
		else
			output = option;
	}
	if (distribution.empty() == components.empty() || output.empty())
	{
		showUsage();
		return 1;
	}
	if (!distribution.empty() && (onlyDistribution || !ui.empty() || !product.empty()))
		throw std::runtime_error("--synthesize, --ui and --product are not for a distribution that is given");

	auto say = [quiet](const std::string& message) {
		if (!quiet)
			printf("productbuild: %s\n", message.c_str());
	};
	const std::unique_ptr<SigningIdentity> identity = signing.identity("productbuild", "product", quiet);
	TemporaryDirectory contents;
	std::vector<Part> parts;
	for (Source& component : components)
	{
		while (component.path.size() > 1 && component.path.back() == '/')
			component.path.pop_back();
		std::string name = lastComponent(component.path);
		say(std::string("Adding ") + (component.kind == Source::Package ? "package" : component.kind == Source::Root ? "root" : "component") + " at " + component.path);
		if (component.kind == Source::Package)
		{
			expandPackage(component.path, contents.path() + "/" + name, Archives::None);
			parts.push_back(describePart(contents.path(), name));
			parts.back().installLocation = component.installLocation;
			continue;
		}

		ComponentOptions options;
		BundleInfo bundle;
		options.version = version.empty() ? "0" : version;
		if (component.kind == Source::Bundle)
		{
			if (!readBundle(component.path, bundle))
				throw std::runtime_error("\"" + component.path + "\" is not a bundle with an identifier");
			options.components.push_back(component.path);
			options.identifier = bundle.identifier;
			if (!bundle.shortVersion.empty())
				options.version = bundle.shortVersion;
			options.installLocation = component.installLocation.empty() ? inferInstallLocation(component.path) : component.installLocation;
			if (identifier.empty())
				identifier = options.identifier;
			if (version.empty())
				version = options.version;
		}
		else
		{
			if (identifier.empty())
				throw std::runtime_error("--root needs an --identifier");
			options.root = component.path;
			options.identifier = identifier;
			options.installLocation = component.installLocation;
			options.bundles = findBundles(component.path);
			if (options.installLocation[0] != '/')
				throw std::runtime_error("The install path of a root has to be an absolute path");
		}
		name = options.identifier + ".pkg";
		if (mkdir((contents.path() + "/" + name).c_str(), 0755) != 0)
			throw std::runtime_error("Two components have the identifier " + options.identifier);
		buildComponent(options, contents.path() + "/" + name);
		parts.push_back(describePart(contents.path(), name));
		parts.back().installLocation.clear();
	}

	if (distribution.empty())
	{
		const std::string text = synthesize(parts, readRequirements(product), identifier, version, ui);
		if (onlyDistribution)
		{
			writeFile(output, text);
			say("Wrote synthesized distribution to " + output);
			return 0;
		}
		writeFile(contents.path() + "/Distribution", text);
	}
	else
	{
		const Document document = parseXml(distribution);
		adoptDistribution(document.get(), contents.path(), searchPaths, say);
		if (!identifier.empty() || !version.empty())
		{
			const std::vector<xmlNodePtr> present = selectNodes(document.get(), "/*/product");
			xmlNodePtr node = present.empty() ? xmlNewChild(xmlDocGetRootElement(document.get()), nullptr, (const xmlChar*) "product", nullptr) : present[0];
			if (!identifier.empty())
				xmlSetProp(node, (const xmlChar*) "id", (const xmlChar*) identifier.c_str());
			if (!version.empty())
				xmlSetProp(node, (const xmlChar*) "version", (const xmlChar*) version.c_str());
		}
		if (xmlSaveFormatFileEnc((contents.path() + "/Distribution").c_str(), document.get(), "utf-8", 1) < 0)
			throw std::runtime_error("Cannot write the distribution");
	}
	if (!resources.empty())
		copyContents(resources, contents.path() + "/Resources");
	// system.run() starts programs that are among the resources
	if (!scripts.empty())
		copyContents(scripts, contents.path() + "/Resources");
	if (!plugins.empty())
		copyContents(plugins, contents.path() + "/Plugins");

	flattenPackage(contents.path(), output, Archives::None, identity.get());
	say("Wrote product to " + output);
	return 0;
}

static int runProductsign(int argc, char** argv)
{
	Arguments arguments(argc, argv);
	SigningOptions signing;
	std::vector<std::string> paths;
	bool quiet = false;
	while (!arguments.empty())
	{
		const std::string option = arguments.next();
		if (option == "--quiet")
			quiet = true;
		else if (!signing.parse(option, [&] { return arguments.value(option); }))
		{
			if (option[0] == '-')
				throw std::runtime_error("unknown option " + option);
			paths.push_back(option);
		}
	}
	if (signing.name.empty() || paths.size() != 2)
	{
		fputs("Usage: productsign [--keychain path] [--cert name] --sign identity input-product-path output-product-path\n", stderr);
		return 1;
	}
	const std::unique_ptr<SigningIdentity> identity = signing.identity("productsign", "product", quiet);
	signPackage(paths[0], paths[1], *identity);
	if (!quiet)
		printf("productsign: Wrote signed product archive to %s\n", paths[1].c_str());
	return 0;
}

template <typename F> static int guarded(const char* program, F work)
{
	@autoreleasepool
	{
		try
		{
			return work();
		}
		catch (const std::exception& e)
		{
			fprintf(stderr, "%s: error: %s\n", program, e.what());
			return 1;
		}
	}
}

int main_productbuild(int argc, char** argv)
{
	return guarded("productbuild", [=] { return runProductbuild(argc, argv); });
}

int main_productsign(int argc, char** argv)
{
	return guarded("productsign", [=] { return runProductsign(argc, argv); });
}
