#include <unistd.h>
#include <sys/types.h>
#include <stdlib.h>
#include <pwd.h>
#include <sys/utsname.h>

#include <CoreFoundation/CFString.h>
#include <CoreFoundation/CFPreferences.h>
#include <SystemConfiguration/SCDynamicStoreCopySpecific.h>

#define MAX_PASSENTRY_LENGTH 4096

static CFStringRef copyStoredName(CFStringRef key)
{
	CFStringRef value = (CFStringRef)CFPreferencesCopyValue(key, CFSTR("com.apple.SystemConfiguration"),
		kCFPreferencesAnyUser, kCFPreferencesCurrentHost);
	if (value == nullptr)
		value = (CFStringRef)CFPreferencesCopyValue(key, CFSTR("com.apple.SystemConfiguration"),
			kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
	if (value != nullptr && CFGetTypeID(value) != CFStringGetTypeID()) {
		CFRelease(value);
		value = nullptr;
	}
	return value;
}

CFStringRef SCDynamicStoreCopyComputerName (SCDynamicStoreRef store, CFStringEncoding *nameEncoding)
{
	if (nameEncoding)
		*nameEncoding = kCFStringEncodingUTF8;
	CFStringRef stored = copyStoredName(CFSTR("ComputerName"));
	if (stored != nullptr)
		return stored;
	char hostname[100];
	if (gethostname(hostname, sizeof(hostname)) != 0)
		return nullptr;
	hostname[sizeof(hostname)-1] = '\0';

	return CFStringCreateWithCString(nullptr, hostname, kCFStringEncodingUTF8);
}

CFStringRef SCDynamicStoreCopyConsoleUser (SCDynamicStoreRef store, uid_t *uid, gid_t *gid){
	struct passwd pwent, *pwentp;
	char buffer[MAX_PASSENTRY_LENGTH];
	char *user;

	if (uid) *uid = getuid();
	if (gid) *gid = getgid();

	user = getenv("USER");
	if (user)
		return CFStringCreateWithCString(NULL, user, kCFStringEncodingUTF8);

	if (getpwuid_r(getuid(), &pwent, buffer, MAX_PASSENTRY_LENGTH, &pwentp))
		return CFStringCreateWithCString(NULL, pwentp->pw_name, kCFStringEncodingUTF8);

	return NULL;
}

CFStringRef SCDynamicStoreCopyLocalHostName (SCDynamicStoreRef store){
	CFStringRef stored = copyStoredName(CFSTR("LocalHostName"));
	if (stored != nullptr)
		return stored;
	struct utsname info;

	if (uname(&info) != 0)
		return NULL;

	return CFStringCreateWithCString(NULL, info.nodename, kCFStringEncodingUTF8);
}

CFStringRef SCDynamicStoreCopyLocation (SCDynamicStoreRef store){
	//LOG << "fixme: SCDynamicStoreCopyLocation() - stub" << std::endl;
	return NULL;
}
