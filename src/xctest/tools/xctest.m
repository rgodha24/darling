// xctest [-XCTest <tests>] <bundle>: runs the tests of a test bundle. <tests> is "All", or a list of Class or
// Class/method separated by commas.
#import "XCTestPrivate.h"

static int usage(void)
{
	fputs("usage: xctest [-XCTest All | <TestCaseClassName/testMethodName>,...] <path of test bundle>\n", stderr);
	return 64;
}

int main(int argc, const char *argv[])
{
	@autoreleasepool
	{
		NSString *path = nil;
		NSArray<NSString *> *specifiers = nil;

		for (int i = 1; i < argc; i++)
		{
			if (strcmp(argv[i], "-XCTest") == 0)
			{
				if (++i == argc)
					return usage();
				if (strcasecmp(argv[i], "All") != 0 && strcasecmp(argv[i], "Self") != 0)
					specifiers = [@(argv[i]) componentsSeparatedByString:@","];
			}
			else if (argv[i][0] == '-' || path != nil)
				return usage();
			else
				path = @(argv[i]);
		}
		if (path == nil)
			return usage();

		NSError *error = nil;
		NSBundle *bundle = [NSBundle bundleWithPath:path];
		if (bundle == nil || ![bundle loadAndReturnError:&error])
		{
			fprintf(stderr, "xctest: error: The bundle “%s” couldn’t be loaded: %s\n", path.lastPathComponent.UTF8String,
				bundle == nil ? "it is not a bundle" : error.description.UTF8String);
			return 82;
		}
		BOOL succeeded = _XCTRunBundle(bundle, specifiers);
		return succeeded ? EXIT_SUCCESS : EXIT_FAILURE;
	}
}
