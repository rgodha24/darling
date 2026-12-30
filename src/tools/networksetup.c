#include <CoreFoundation/CoreFoundation.h>
#include <SystemConfiguration/SystemConfiguration.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static CFStringRef copyCF(const char *text)
{
	return CFStringCreateWithCString(NULL, text, kCFStringEncodingUTF8);
}

static char *copyUTF8(CFStringRef string)
{
	if (!string || CFGetTypeID(string) != CFStringGetTypeID())
		return NULL;
	CFIndex size = CFStringGetMaximumSizeForEncoding(CFStringGetLength(string), kCFStringEncodingUTF8) + 1;
	char *text = malloc((size_t)size);
	if (!text)
		return NULL;
	if (!CFStringGetCString(string, text, size, kCFStringEncodingUTF8)) {
		free(text);
		return NULL;
	}
	return text;
}

static void printString(CFTypeRef value)
{
	if (!value)
		return;
	char *text = copyUTF8((CFStringRef)value);
	if (text) {
		fputs(text, stdout);
		free(text);
	}
}

static int numberValue(CFTypeRef value, int fallback)
{
	if (!value || CFGetTypeID(value) != CFNumberGetTypeID())
		return fallback;
	int number = fallback;
	if (!CFNumberGetValue((CFNumberRef)value, kCFNumberIntType, &number))
		return fallback;
	return number;
}

static void printStringArray(CFArrayRef array, const char *prefix)
{
	if (!array || CFGetTypeID(array) != CFArrayGetTypeID())
		return;
	for (CFIndex index = 0; index < CFArrayGetCount(array); ++index) {
		CFTypeRef item = CFArrayGetValueAtIndex(array, index);
		if (CFGetTypeID(item) != CFStringGetTypeID())
			continue;
		printf("%s", prefix);
		printString(item);
		putchar('\n');
	}
}

static CFArrayRef copyServiceIDs(void)
{
	CFStringRef pattern = CFSTR("Setup:/Network/Service/[^/]+$");
	return SCDynamicStoreCopyKeyList(NULL, pattern);
}

static CFStringRef copyServiceIDForName(const char *name)
{
	CFArrayRef keys = copyServiceIDs();
	if (!keys)
		return NULL;
	CFStringRef found = NULL;
	for (CFIndex index = 0; index < CFArrayGetCount(keys) && !found; ++index) {
		CFStringRef key = CFArrayGetValueAtIndex(keys, index);
		CFPropertyListRef dict = SCDynamicStoreCopyValue(NULL, key);
		if (!dict || CFGetTypeID(dict) != CFDictionaryGetTypeID()) {
			if (dict) CFRelease(dict);
			continue;
		}
		CFTypeRef user = CFDictionaryGetValue(dict, CFSTR("UserDefinedName"));
		char *text = user ? copyUTF8((CFStringRef)user) : NULL;
		if (text && !strcmp(text, name)) {
			/* keep only the service UUID, the last component of the Setup key */
			CFRange range = CFStringFind(key, CFSTR("/"), kCFCompareBackwards);
			if (range.location != kCFNotFound)
				found = CFStringCreateWithSubstring(NULL, key, CFRangeMake(range.location + 1, CFStringGetLength(key) - range.location - 1));
		}
		free(text);
		CFRelease(dict);
	}
	CFRelease(keys);
	return found;
}

static CFStringRef copyServiceName(CFStringRef serviceID)
{
	CFStringRef key = CFStringCreateWithFormat(NULL, NULL, CFSTR("Setup:/Network/Service/%@"), serviceID);
	CFPropertyListRef dict = key ? SCDynamicStoreCopyValue(NULL, key) : NULL;
	if (key) CFRelease(key);
	CFStringRef name = NULL;
	if (dict && CFGetTypeID(dict) == CFDictionaryGetTypeID()) {
		CFTypeRef value = CFDictionaryGetValue(dict, CFSTR("UserDefinedName"));
		if (value && CFGetTypeID(value) == CFStringGetTypeID())
			name = CFRetain(value);
	}
	if (dict) CFRelease(dict);
	return name;
}

static int listAllNetworkServices(void)
{
	puts("An asterisk (*) denotes that a network service is disabled.");
	CFArrayRef keys = copyServiceIDs();
	if (!keys)
		return 0;
	for (CFIndex index = 0; index < CFArrayGetCount(keys); ++index) {
		CFStringRef key = CFArrayGetValueAtIndex(keys, index);
		CFRange range = CFStringFind(key, CFSTR("/"), kCFCompareBackwards);
		CFStringRef serviceID = CFStringCreateWithSubstring(NULL, key,
			CFRangeMake(range.location + 1, CFStringGetLength(key) - range.location - 1));
		CFStringRef name = copyServiceName(serviceID);
		if (name) {
			printString(name);
			putchar('\n');
			CFRelease(name);
		}
		CFRelease(serviceID);
	}
	CFRelease(keys);
	return 0;
}

static int listAllHardwarePorts(void)
{
	CFArrayRef interfaces = SCNetworkInterfaceCopyAll();
	if (!interfaces)
		return 1;
	for (CFIndex index = 0; index < CFArrayGetCount(interfaces); ++index) {
		SCNetworkInterfaceRef interface = CFArrayGetValueAtIndex(interfaces, index);
		CFStringRef name = SCNetworkInterfaceGetLocalizedDisplayName(interface);
		CFStringRef device = SCNetworkInterfaceGetBSDName(interface);
		CFStringRef address = SCNetworkInterfaceGetHardwareAddressString(interface);
		fputs("Hardware Port: ", stdout);
		if (name) printString(name);
		fputs("\nDevice: ", stdout);
		if (device) printString(device);
		if (address) {
			fputs("\nEthernet Address: ", stdout);
			printString(address);
		}
		fputs("\n\n", stdout);
	}
	CFRelease(interfaces);
	return 0;
}

static int getInfo(const char *name)
{
	CFStringRef serviceID = copyServiceIDForName(name);
	if (!serviceID) {
		fprintf(stderr, "** Error: %s is not a recognized network service.\n", name);
		return 1;
	}
	CFStringRef serviceName = copyServiceName(serviceID);
	CFStringRef ifaceKey = CFStringCreateWithFormat(NULL, NULL, CFSTR("Setup:/Network/Service/%@/Interface"), serviceID);
	CFPropertyListRef iface = ifaceKey ? SCDynamicStoreCopyValue(NULL, ifaceKey) : NULL;
	if (ifaceKey) CFRelease(ifaceKey);
	CFTypeRef device = (iface && CFGetTypeID(iface) == CFDictionaryGetTypeID()) ?
		CFDictionaryGetValue(iface, CFSTR("DeviceName")) : NULL;

	fputs("UserDefinedName: ", stdout);
	printString(serviceName ? serviceName : (CFStringRef)CFSTR(""));
	fputs("\n\nInterface: ", stdout);
	if (device) printString(device);
	putchar('\n');

	for (int version = 4; version <= 6; version += 2) {
		CFStringRef key = CFStringCreateWithFormat(NULL, NULL, CFSTR("State:/Network/Service/%@/IPv%d"), serviceID, version);
		CFPropertyListRef state = key ? SCDynamicStoreCopyValue(NULL, key) : NULL;
		if (key) CFRelease(key);
		if (!state || CFGetTypeID(state) != CFDictionaryGetTypeID())
			continue;
		CFArrayRef addresses = CFDictionaryGetValue(state, CFSTR("Addresses"));
		CFArrayRef masks = CFDictionaryGetValue(state, CFSTR("SubnetMasks"));
		CFTypeRef router = CFDictionaryGetValue(state, CFSTR("Router"));
		if (addresses && CFArrayGetCount(addresses)) {
			printf("\nIPv%d Address: ", version);
			printString(CFArrayGetValueAtIndex(addresses, 0));
			if (version == 4 && masks && CFArrayGetCount(masks)) {
				fputs("\nSubnet mask: ", stdout);
				printString(CFArrayGetValueAtIndex(masks, 0));
			}
			if (version == 4 && router) {
				fputs("\nRouter: ", stdout);
				printString(router);
			}
			putchar('\n');
		}
		CFRelease(state);
	}
	if (iface) CFRelease(iface);
	if (serviceName) CFRelease(serviceName);
	CFRelease(serviceID);
	return 0;
}

static int getDNSServers(const char *name)
{
	CFStringRef serviceID = copyServiceIDForName(name);
	if (!serviceID) {
		fprintf(stderr, "** Error: %s is not a recognized network service.\n", name);
		return 1;
	}
	CFStringRef key = CFStringCreateWithFormat(NULL, NULL, CFSTR("State:/Network/Service/%@/DNS"), serviceID);
	CFPropertyListRef dns = key ? SCDynamicStoreCopyValue(NULL, key) : NULL;
	if (key) CFRelease(key);
	if (!dns)
		dns = SCDynamicStoreCopyValue(NULL, CFSTR("State:/Network/Global/DNS"));
	CFArrayRef servers = dns && CFGetTypeID(dns) == CFDictionaryGetTypeID() ?
		CFDictionaryGetValue(dns, kSCPropNetDNSServerAddresses) : NULL;
	if (!servers || !CFArrayGetCount(servers)) {
		printf("There aren't any DNS Servers set on %s.\n", name);
		if (dns) CFRelease(dns);
		CFRelease(serviceID);
		return 0;
	}
	printStringArray(servers, "");
	if (dns) CFRelease(dns);
	CFRelease(serviceID);
	return 0;
}

static int getWebProxy(const char *name)
{
	CFStringRef serviceID = copyServiceIDForName(name);
	if (!serviceID) {
		fprintf(stderr, "** Error: %s is not a recognized network service.\n", name);
		return 1;
	}
	CFRelease(serviceID);
	CFDictionaryRef proxies = SCDynamicStoreCopyProxies(NULL);
	int enabled = 0, port = 0;
	CFStringRef server = NULL;
	if (proxies) {
		enabled = numberValue(CFDictionaryGetValue(proxies, kSCPropNetProxiesHTTPEnable), 0);
		CFTypeRef host = CFDictionaryGetValue(proxies, kSCPropNetProxiesHTTPProxy);
		if (host && CFGetTypeID(host) == CFStringGetTypeID())
			server = CFRetain(host);
		port = numberValue(CFDictionaryGetValue(proxies, kSCPropNetProxiesHTTPPort), 0);
	}
	printf("Enabled: %s\n", enabled ? "Yes" : "No");
	fputs("Server: ", stdout);
	if (server) {
		printString(server);
		CFRelease(server);
	}
	printf("\nPort: %d\n", port);
	puts("Authenticated Proxy Enabled: 0");
	if (proxies) CFRelease(proxies);
	return 0;
}

static void usage(FILE *out)
{
	fputs("usage: networksetup -listallnetworkservices | -listallhardwareports | -getinfo <service> |\n"
	      "                   -getdnsservers <service> | -getwebproxy <service>\n", out);
}

int main(int argc, char **argv)
{
	if (argc < 2) {
		usage(stderr);
		return 1;
	}
	const char *option = argv[1];
	if (!strcmp(option, "-listallnetworkservices"))
		return listAllNetworkServices();
	if (!strcmp(option, "-listallhardwareports"))
		return listAllHardwarePorts();
	if (!strcmp(option, "-getinfo"))
		return argc == 3 ? getInfo(argv[2]) : (usage(stderr), 1);
	if (!strcmp(option, "-getdnsservers"))
		return argc == 3 ? getDNSServers(argv[2]) : (usage(stderr), 1);
	if (!strcmp(option, "-getwebproxy"))
		return argc == 3 ? getWebProxy(argv[2]) : (usage(stderr), 1);
	if (!strcmp(option, "-help")) {
		usage(stdout);
		return 0;
	}
	if (!strncmp(option, "-set", 4) || !strncmp(option, "-create", 7) ||
	    !strncmp(option, "-delete", 7) || !strncmp(option, "-remove", 7) ||
	    !strncmp(option, "-enable", 7) || !strncmp(option, "-disable", 8) ||
	    !strncmp(option, "-order", 6) || !strncmp(option, "-rename", 7) ||
	    !strncmp(option, "-duplicate", 10) || !strncmp(option, "-detectnewhardware", 18)) {
		fprintf(stderr, "networksetup: %s is not supported: Darling reads the host's network configuration and cannot change it\n", option);
		return 1;
	}
	fprintf(stderr, "networksetup: unknown option %s\n", option);
	usage(stderr);
	return 1;
}
