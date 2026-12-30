// CFBundleGetFunctionPointerForName() and CFBundleGetDataPointerForName() take the C name without its underscore; a
// symbol the bundle does not define gives NULL. Built without linking the bundle.
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <stdio.h>
int main(void)
{
	dlopen("/System/Library/Frameworks/ApplicationServices.framework/Versions/A/ApplicationServices", RTLD_LAZY | RTLD_LOCAL);
	CFBundleRef b = CFBundleGetBundleWithIdentifier(CFSTR("com.apple.LaunchServices"));
	const char* names[] = { "_LSGetCurrentApplicationASN", "_LSSetApplicationInformationItem", "_LSApplicationCheckIn",
		"_LSSetApplicationLaunchServicesServerConnectionStatus", "_kLSDisplayNameKey", "LSOpenCFURLRef", "no_such_symbol" };
	printf("bundle %p\n", b);
	for (int i = 0; b && i < 7; i++) {
		CFStringRef s = CFStringCreateWithCString(NULL, names[i], kCFStringEncodingUTF8);
		void* f = CFBundleGetFunctionPointerForName(b, s); void* d = CFBundleGetDataPointerForName(b, s);
		printf("%s f=%d d=%d *d=%p\n", names[i], f != NULL, d != NULL, i == 4 && d ? *(void**) d : 0);
	}
}
