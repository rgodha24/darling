/* Copyright (C) 2026 Lubos Dolezel */

/*
 * scutil(8) for the network state Darling publishes: the dynamic store, the DNS and proxy configuration, reachability and
 * the names of the machine. Apple's scutil (scutil.tproj) needs the preferences, VPN and IP monitor services of the real
 * configd. Its output formats are kept; what Darling has no service for is refused with an error.
 */
#include <SystemConfiguration/SystemConfiguration.h>
#include <CoreFoundation/CFPreferences.h>

#include <arpa/inet.h>
#include <ctype.h>
#include <getopt.h>
#include <netdb.h>
#include <net/if.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sysexits.h>
#include <unistd.h>

#include "dnsinfo.h"

static CFStringRef copyString(const char *text)
{
    return CFStringCreateWithCString(NULL, text, kCFStringEncodingUTF8);
}

static void printString(CFStringRef string)
{
    CFIndex size = CFStringGetMaximumSizeForEncoding(CFStringGetLength(string), kCFStringEncodingUTF8) + 1;
    char *text = malloc(size);
    if (text && CFStringGetCString(string, text, size, kCFStringEncodingUTF8))
        fputs(text, stdout);
    free(text);
}

static CFComparisonResult compareKeys(const void *first, const void *second, void *context)
{
    return CFStringCompare(first, second, 0);
}

static CFArrayRef copySorted(CFArrayRef strings)
{
    CFIndex count = CFArrayGetCount(strings);
    CFMutableArrayRef sorted = CFArrayCreateMutableCopy(NULL, count, strings);
    CFArraySortValues(sorted, CFRangeMake(0, count), compareKeys, NULL);
    return sorted;
}

/* A property list in the format of _SCCopyDescription() (SCD.c): "<dictionary> {", sorted keys, two spaces a level */
static void printValue(CFTypeRef value, int depth)
{
    CFTypeID type = CFGetTypeID(value);
    if (type == CFStringGetTypeID()) {
        printString(value);
    } else if (type == CFBooleanGetTypeID()) {
        fputs(CFBooleanGetValue(value) ? "TRUE" : "FALSE", stdout);
    } else if (type == CFDataGetTypeID()) {
        const UInt8 *bytes = CFDataGetBytePtr(value);
        fputs("<data> 0x", stdout);
        for (CFIndex index = 0; index < CFDataGetLength(value); ++index)
            printf("%02x", bytes[index]);
    } else if (type == CFArrayGetTypeID()) {
        fputs("<array> {\n", stdout);
        for (CFIndex index = 0; index < CFArrayGetCount(value); ++index) {
            printf("%*s%ld : ", 2 * (depth + 1), "", (long)index);
            printValue(CFArrayGetValueAtIndex(value, index), depth + 1);
            putchar('\n');
        }
        printf("%*s}", 2 * depth, "");
    } else if (type == CFDictionaryGetTypeID()) {
        CFIndex count = CFDictionaryGetCount(value);
        const void **keys = calloc(count + 1, sizeof(*keys));
        CFDictionaryGetKeysAndValues(value, keys, NULL);
        CFArrayRef unsorted = CFArrayCreate(NULL, keys, count, &kCFTypeArrayCallBacks);
        CFArrayRef sorted = copySorted(unsorted);
        fputs("<dictionary> {\n", stdout);
        for (CFIndex index = 0; index < count; ++index) {
            CFStringRef key = CFArrayGetValueAtIndex(sorted, index);
            printf("%*s", 2 * (depth + 1), "");
            printString(key);
            fputs(" : ", stdout);
            printValue(CFDictionaryGetValue(value, key), depth + 1);
            putchar('\n');
        }
        printf("%*s}", 2 * depth, "");
        CFRelease(sorted);
        CFRelease(unsorted);
        free(keys);
    } else {
        CFStringRef description = CFStringCreateWithFormat(NULL, NULL, CFSTR("%@"), value);
        printString(description);
        CFRelease(description);
    }
}

static void reachabilityText(SCNetworkReachabilityFlags flags, char *text, size_t size)
{
    static const struct { SCNetworkReachabilityFlags flag; const char *name; } names[] = {
        { kSCNetworkReachabilityFlagsTransientConnection, "Transient Connection" },
        { kSCNetworkReachabilityFlagsConnectionRequired, "Connection Required" },
        { kSCNetworkReachabilityFlagsConnectionOnTraffic, "Automatic Connection On Traffic" },
        { kSCNetworkReachabilityFlagsConnectionOnDemand, "Automatic Connection On Demand" },
        { kSCNetworkReachabilityFlagsInterventionRequired, "Intervention Required" },
        { kSCNetworkReachabilityFlagsIsLocalAddress, "Local Address" },
        { kSCNetworkReachabilityFlagsIsDirect, "Directly Reachable Address" },
    };
    strlcpy(text, (flags & kSCNetworkReachabilityFlagsReachable) ? "Reachable" : "Not Reachable", size);
    for (size_t index = 0; index < sizeof(names) / sizeof(*names); ++index) {
        if (flags & names[index].flag) {
            strlcat(text, ",", size);
            strlcat(text, names[index].name, size);
        }
    }
}

/* As dnsinfo_logging.h prints it */
static int showDNS(void)
{
    dns_config_t *config = dns_configuration_copy();
    if (!config) {
        puts("No DNS configuration available");
        return 1;
    }
    puts("DNS configuration");
    for (int index = 0; index < config->n_resolver; ++index) {
        const dns_resolver_t *resolver = config->resolver[index];
        printf("\nresolver #%d\n", index + 1);
        if (resolver->domain)
            printf("  domain   : %s\n", resolver->domain);
        for (int search = 0; search < resolver->n_search; ++search)
            printf("  search domain[%d] : %s\n", search, resolver->search[search]);
        SCNetworkReachabilityFlags all = 0;
        for (int server = 0; server < resolver->n_nameserver; ++server) {
            const struct sockaddr *address = resolver->nameserver[server];
            char text[NI_MAXHOST] = "?";
            getnameinfo(address, address->sa_len, text, sizeof(text), NULL, 0, NI_NUMERICHOST);
            printf("  nameserver[%d] : %s\n", server, text);

            SCNetworkReachabilityFlags flags = 0;
            SCNetworkReachabilityRef target = SCNetworkReachabilityCreateWithAddress(NULL, address);
            if (target) {
                if (!SCNetworkReachabilityGetFlags(target, &flags))
                    flags = 0;
                CFRelease(target);
            }
            all = server == 0 ? flags : all & flags;
        }
        if (resolver->options)
            printf("  options  : %s\n", resolver->options);
        if (resolver->port)
            printf("  port     : %hu\n", resolver->port);
        if (resolver->timeout)
            printf("  timeout  : %u\n", resolver->timeout);
        Boolean v4 = (resolver->flags & DNS_RESOLVER_FLAGS_REQUEST_A_RECORDS) != 0;
        Boolean v6 = (resolver->flags & DNS_RESOLVER_FLAGS_REQUEST_AAAA_RECORDS) != 0;
        printf("  flags    : %s%s%s\n", v4 ? "Request A records" : "", v4 && v6 ? ", " : "",
            v6 ? "Request AAAA records" : "");
        char text[256];
        reachabilityText(all, text, sizeof(text));
        printf("  reach    : 0x%08x (%s)\n", all, text);
        if (resolver->search_order)
            printf("  order    : %u\n", resolver->search_order);
    }
    dns_configuration_free(config);
    return 0;
}

static int showProxies(void)
{
    CFDictionaryRef proxies = SCDynamicStoreCopyProxies(NULL);
    if (!proxies) {
        puts("No proxy configuration available");
        return 1;
    }
    printValue(proxies, 0);
    putchar('\n');
    CFRelease(proxies);
    return 0;
}

static int showReachability(int argc, char **argv)
{
    SCNetworkReachabilityRef target = NULL;
    struct sockaddr_in v4 = { .sin_len = sizeof(v4), .sin_family = AF_INET };
    struct sockaddr_in6 v6 = { .sin6_len = sizeof(v6), .sin6_family = AF_INET6 };
    if (argc != 1) {
        fputs("scutil: Darling checks one host name or address\n", stderr);
        return EX_UNAVAILABLE;
    }
    if (inet_pton(AF_INET, argv[0], &v4.sin_addr) == 1)
        target = SCNetworkReachabilityCreateWithAddress(NULL, (struct sockaddr *)&v4);
    else if (inet_pton(AF_INET6, argv[0], &v6.sin6_addr) == 1)
        target = SCNetworkReachabilityCreateWithAddress(NULL, (struct sockaddr *)&v6);
    else
        target = SCNetworkReachabilityCreateWithName(NULL, argv[0]);
    if (!target) {
        fprintf(stderr, "  Could not determine status: %s\n", SCErrorString(SCError()));
        return 1;
    }
    SCNetworkReachabilityFlags flags;
    if (SCNetworkReachabilityGetFlags(target, &flags)) {
        char text[256];
        reachabilityText(flags, text, sizeof(text));
        puts(text);
    } else {
        fprintf(stderr, "    could not determine reachability, %s\n", SCErrorString(SCError()));
    }
    CFRelease(target);
    return 0;
}

static int waitForKey(const char *name, int timeout)
{
    CFStringRef key = copyString(name);
    /* the store has no change notifications to wait for */
    for (int tenths = 0; timeout <= 0 || tenths <= timeout * 10; ++tenths) {
        CFPropertyListRef value = SCDynamicStoreCopyValue(NULL, key);
        if (value) {
            CFRelease(value);
            CFRelease(key);
            return 0;
        }
        usleep(100000);
    }
    CFRelease(key);
    return 1;
}

static const char *const names[] = { "ComputerName", "LocalHostName", "HostName" };

static Boolean isName(const char *name)
{
    for (size_t index = 0; index < sizeof(names) / sizeof(*names); ++index) {
        if (!strcmp(name, names[index]))
            return true;
    }
    return false;
}

#define NAME_DOMAIN CFSTR("com.apple.SystemConfiguration")

/* The names scutil --set stores, system-wide when it can write them, else for this user. */
static CFStringRef copyStoredName(const char *name)
{
    CFStringRef key = copyString(name);
    if (!key)
        return NULL;
    CFStringRef value = CFPreferencesCopyValue(key, NAME_DOMAIN, kCFPreferencesAnyUser, kCFPreferencesCurrentHost);
    if (!value)
        value = CFPreferencesCopyValue(key, NAME_DOMAIN, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFRelease(key);
    return value;
}

static int getName(const char *name)
{
    CFStringRef value = NULL;
    if (!strcmp(name, "HostName"))
        value = copyStoredName(name);
    else if (!strcmp(name, "ComputerName"))
        value = SCDynamicStoreCopyComputerName(NULL, NULL);
    else if (!strcmp(name, "LocalHostName"))
        value = SCDynamicStoreCopyLocalHostName(NULL);
    if (!value) {
        printf("%s: not set\n", name);
        return 1;
    }
    printString(value);
    putchar('\n');
    CFRelease(value);
    return 0;
}

static int setName(const char *name, const char *text)
{
    CFStringRef key = copyString(name);
    CFStringRef value = text ? copyString(text) : NULL;
    if (!key || (text && !value)) {
        if (key) CFRelease(key);
        if (value) CFRelease(value);
        fputs("scutil: out of memory\n", stderr);
        return 1;
    }
    CFPreferencesSetValue(key, value, NAME_DOMAIN, kCFPreferencesAnyUser, kCFPreferencesCurrentHost);
    Boolean ok = CFPreferencesSynchronize(NAME_DOMAIN, kCFPreferencesAnyUser, kCFPreferencesCurrentHost);
    if (!ok) {
        /* a user without the right to write the system preference keeps it in their own */
        CFPreferencesSetValue(key, value, NAME_DOMAIN, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
        ok = CFPreferencesSynchronize(NAME_DOMAIN, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    }
    CFRelease(key);
    if (value) CFRelease(value);
    if (!ok || (text && !copyStoredName(name))) {
        fprintf(stderr, "scutil: could not save %s\n", name);
        return 1;
    }
    return 0;
}

static void printKeys(const char *pattern)
{
    CFStringRef string = copyString(pattern);
    CFArrayRef keys = SCDynamicStoreCopyKeyList(NULL, string);
    CFRelease(string);
    if (!keys) {
        printf("  %s\n", SCErrorString(SCError()));
        return;
    }
    if (!CFArrayGetCount(keys))
        puts("  no keys.");
    CFArrayRef sorted = copySorted(keys);
    for (CFIndex index = 0; index < CFArrayGetCount(sorted); ++index) {
        printf("  subKey [%ld] = ", (long)index);
        printString(CFArrayGetValueAtIndex(sorted, index));
        putchar('\n');
    }
    CFRelease(sorted);
    CFRelease(keys);
}

static CFPropertyListRef copyValue(const char *name, Boolean isPattern)
{
    CFStringRef key = copyString(name);
    CFPropertyListRef value;
    if (isPattern) {
        CFArrayRef patterns = CFArrayCreate(NULL, (const void **)&key, 1, &kCFTypeArrayCallBacks);
        value = SCDynamicStoreCopyMultiple(NULL, NULL, patterns);
        CFRelease(patterns);
    } else {
        value = SCDynamicStoreCopyValue(NULL, key);
    }
    CFRelease(key);
    if (!value)
        printf("  %s\n", SCErrorString(SCError()));
    return value;
}

/* The commands read from standard input that look at the store */
static int runCommands(void)
{
    static const struct { const char *name; int least, most; } commands[] = {
        { "help", 0, 0 }, { "quit", 0, 0 }, { "q", 0, 0 }, { "exit", 0, 0 }, { "open", 0, 0 }, { "close", 0, 0 },
        { "d.init", 0, 0 }, { "d.show", 0, 0 }, { "list", 0, 1 }, { "get", 1, 1 }, { "show", 1, 2 },
    };
    Boolean terminal = isatty(STDIN_FILENO);
    CFPropertyListRef value = CFDictionaryCreate(NULL, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks,
        &kCFTypeDictionaryValueCallBacks);
    char *line = NULL;
    size_t size = 0;
    for (;;) {
        if (terminal)
            fputs("> ", stdout);
        fflush(stdout);
        if (getline(&line, &size, stdin) < 0)
            break;

        char *words[4], *cursor = line, *word;
        int count = 0;
        while ((word = strsep(&cursor, " \t\r\n")) != NULL) {
            if (*word && count < 4)
                words[count++] = word;
        }
        if (!count || words[0][0] == '#')
            continue;

        size_t index = 0, total = sizeof(commands) / sizeof(*commands);
        while (index < total && strcasecmp(words[0], commands[index].name))
            ++index;
        const char *command = index < total ? commands[index].name : "";
        if (index == total) {
            printf("%s: unknown, type \"help\" for command info\n", words[0]);
        } else if (count - 1 < commands[index].least) {
            printf("%s: too few arguments\n", command);
        } else if (count - 1 > commands[index].most) {
            printf("%s: too many arguments\n", command);
        } else if (!strcmp(command, "quit") || !strcmp(command, "q") || !strcmp(command, "exit")) {
            break;
        } else if (!strcmp(command, "help")) {
            puts("\nAvailable commands:\n\n"
                " help                          : list available commands\n"
                " quit                          : quit\n\n"
                " d.init                        : initialize (empty) dictionary\n"
                " d.show                        : show dictionary contents\n\n"
                " list [pattern]                : list keys in data store\n"
                " get key                       : get dict from data store w/key\n"
                " show key [\"pattern\"]          : show values in data store w/key\n");
        } else if (!strcmp(command, "list")) {
            printKeys(count > 1 ? words[1] : ".*");
        } else if (!strcmp(command, "get")) {
            CFPropertyListRef found = copyValue(words[1], false);
            if (found) {
                if (value)
                    CFRelease(value);
                value = found;
            }
        } else if (!strcmp(command, "show")) {
            CFPropertyListRef found = copyValue(words[1], count > 2);
            if (found) {
                printValue(found, 0);
                putchar('\n');
                CFRelease(found);
            }
        } else if (!strcmp(command, "d.show")) {
            printValue(value, 0);
            putchar('\n');
        } else if (!strcmp(command, "d.init")) {
            CFRelease(value);
            value = CFDictionaryCreate(NULL, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        }
    }
    CFRelease(value);
    free(line);
    return 0;
}

static void printInterfaceValue(CFStringRef key)
{
    CFPropertyListRef value = SCDynamicStoreCopyValue(NULL, key);
    if (!value)
        return;
    printf("   ");
    printString(key);
    fputs(" : ", stdout);
    printValue(value, 0);
    putchar('\n');
    CFRelease(value);
}

static int showNetworkInfo(void)
{
    puts("Network information\n");

    struct sockaddr_in zero = { .sin_len = sizeof(zero), .sin_family = AF_INET };
    SCNetworkReachabilityRef target = SCNetworkReachabilityCreateWithAddress(NULL, (struct sockaddr *)&zero);
    SCNetworkReachabilityFlags flags = 0;
    if (target) {
        SCNetworkReachabilityGetFlags(target, &flags);
        CFRelease(target);
    }
    char reach[256];
    reachabilityText(flags, reach, sizeof(reach));
    printf("   REACH : flags 0x%08x (%s)\n", flags, reach);

    for (int family = 4; family <= 6; family += 2) {
        printf("\n   IPv%d network interface information\n", family);
        CFStringRef pattern = CFStringCreateWithFormat(NULL, NULL, CFSTR("State:/Network/Interface/.*/IPv%d$"), family);
        CFArrayRef keys = pattern ? SCDynamicStoreCopyKeyList(NULL, pattern) : NULL;
        if (pattern) CFRelease(pattern);
        if (!keys || !CFArrayGetCount(keys)) {
            puts("        n/a");
        } else {
            CFArrayRef sorted = copySorted(keys);
            for (CFIndex index = 0; index < CFArrayGetCount(sorted); ++index)
                printInterfaceValue(CFArrayGetValueAtIndex(sorted, index));
            CFRelease(sorted);
        }
        if (keys) CFRelease(keys);
    }
    return 0;
}

static int usage(void)
{
    fputs("usage: scutil\n"
        "\tinteractive access to the dynamic store.\n\n"
        "   or: scutil -r nodename | address\n"
        "\tcheck reachability of node or address.\n\n"
        "   or: scutil -w dynamic-store-key [ -t timeout ]\n"
        "\t-w\twait for presence of dynamic store key\n"
        "\t-t\ttime to wait for key\n\n"
        "   or: scutil --get pref\n"
        "   or: scutil --set pref [newval]\n"
        "\tpref\tdisplay (or set) the specified preference.  Valid preferences\n"
        "\t\tinclude:\n"
        "\t\t\tComputerName, LocalHostName, HostName\n\n"
        "   or: scutil --dns\n"
        "\tshow DNS configuration.\n\n"
        "   or: scutil --proxy\n"
        "\tshow \"proxy\" configuration.\n\n"
        "   or: scutil --nwi\n"
        "\tshow network information.\n\n"
        "   or: scutil --error err#\n"
        "\tdisplay a descriptive message for the given error code\n", stderr);
    return EX_USAGE;
}

int main(int argc, char **argv)
{
    enum { kDNS = 256, kProxy, kGet, kSet, kError, kNwi, kUnsupported };
    static const struct option options[] = {
        { "dns", no_argument, NULL, kDNS },
        { "proxy", no_argument, NULL, kProxy },
        { "get", required_argument, NULL, kGet },
        { "set", required_argument, NULL, kSet },
        { "error", required_argument, NULL, kError },
        { "help", no_argument, NULL, '?' },
        { "nc", required_argument, NULL, kUnsupported },
        { "nwi", no_argument, NULL, kNwi },
        { "prefs", no_argument, NULL, kUnsupported },
        { "renew", required_argument, NULL, kUnsupported },
        { NULL, 0, NULL, 0 },
    };
    const char *argument = NULL;
    int action = 0, option, index = 0, timeout = 15;
    while ((option = getopt_long(argc, argv, "rt:w:W", options, &index)) != -1) {
        if (option == '?')
            return usage();
        if (option == kUnsupported || option == 'W') {
            fprintf(stderr, "scutil: %s%s is not supported by Darling\n", option == 'W' ? "-W" : "--",
                option == 'W' ? "" : options[index].name);
            return EX_UNAVAILABLE;
        }
        if (option == 't') {
            timeout = atoi(optarg);
            continue;
        }
        if (action)
            return usage(); // more than one type of request
        action = option;
        argument = optarg;
    }
    argc -= optind;
    argv += optind;

    switch (action) {
    case kDNS:
        return showDNS();
    case kProxy:
        return showProxies();
    case kGet:
        return isName(argument) && argc == 0 ? getName(argument) : usage();
    case kNwi:
        return showNetworkInfo();
    case kSet:
        if (!isName(argument) || argc > 1)
            return usage();
        return setName(argument, argc == 1 ? argv[0] : NULL);
    case kError:
        printf("Error: 0x%08d %d %s\n", atoi(argument), atoi(argument), SCErrorString(atoi(argument)));
        return 0;
    case 'r':
        return argc ? showReachability(argc, argv) : usage();
    case 'w':
        return waitForKey(argument, timeout);
    default:
        return runCommands();
    }
}
