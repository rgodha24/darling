// swiftpm-xctest-helper <bundle> <output file>: writes the tests of a test bundle in the JSON format that
// "swift test" reads (TestSuite.parse in the Swift package manager).
#import "XCTestPrivate.h"

int main(int argc, const char *argv[])
{
	@autoreleasepool
	{
		if (argc != 3)
		{
			fputs("usage: swiftpm-xctest-helper <bundle path> <output file path>\n", stderr);
			return 64;
		}

		NSError *error = nil;
		NSString *path = @(argv[1]);
		NSBundle *bundle = [NSBundle bundleWithPath:path];
		if (bundle == nil || ![bundle loadAndReturnError:&error])
		{
			fprintf(stderr, "error: cannot load '%s': %s\n", argv[1], bundle == nil ? "it is not a bundle" : error.description.UTF8String);
			return EXIT_FAILURE;
		}

		NSMutableArray *classes = [NSMutableArray new];
		for (NSDictionary *testCase in _XCTListTests(bundle))
		{
			NSMutableArray *tests = [NSMutableArray new];
			for (NSString *name in testCase[@"tests"])
				[tests addObject:@{ @"name": name }];
			[classes addObject:@{ @"name": testCase[@"name"], @"tests": tests }];
		}
		NSDictionary *list = @{ @"name": @"All Tests", @"tests": @[ @{ @"name": path.lastPathComponent, @"tests": classes } ] };
		NSData *json = [NSJSONSerialization dataWithJSONObject:list options:0 error:&error];
		if (json == nil || ![json writeToFile:@(argv[2]) options:0 error:&error])
		{
			fprintf(stderr, "error: cannot write '%s': %s\n", argv[2], error.description.UTF8String);
			return EXIT_FAILURE;
		}
	}
	return EXIT_SUCCESS;
}
