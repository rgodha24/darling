#import "XCTestPrivate.h"
#include <objc/runtime.h>

static int compareClassNames(const void *left, const void *right)
{
	return strcmp(class_getName(*(Class const *) left), class_getName(*(Class const *) right));
}

// The test case classes of an image, or of every image, sorted by name. The superclass chain is walked with the runtime
// because a message to an arbitrary class can run its +initialize.
static NSArray<Class> *testCaseClasses(NSString *image)
{
	NSMutableArray<Class> *result = [NSMutableArray new];
	Class base = [XCTestCase class];
	unsigned int count;
	Class *classes = objc_copyClassList(&count);
	NSString *realImage = image.stringByResolvingSymlinksInPath;

	qsort(classes, count, sizeof(Class), compareClassNames);
	for (unsigned int i = 0; i < count; i++)
	{
		Class superclass = class_getSuperclass(classes[i]);
		while (superclass != Nil && superclass != base)
			superclass = class_getSuperclass(superclass);
		if (superclass == Nil)
			continue;
		if (realImage != nil)
		{
			const char *path = class_getImageName(classes[i]);
			if (path == NULL || ![@(path).stringByResolvingSymlinksInPath isEqualToString:realImage])
				continue;
		}
		[result addObject:classes[i]];
	}
	free(classes);
	return result;
}

@implementation XCTestSuite
{
	NSString *_name;
	NSMutableArray<XCTest *> *_tests;
}

@synthesize xct_testCaseClass = _testCaseClass;

+ (instancetype)testSuiteWithName:(NSString *)name
{
	return [[self alloc] initWithName:name];
}

- (instancetype)initWithName:(NSString *)name
{
	self = [super init];
	if (self != nil)
	{
		_name = [name copy];
		_tests = [NSMutableArray new];
	}
	return self;
}

+ (XCTestSuite *)defaultTestSuite
{
	XCTestSuite *all = [self testSuiteWithName:@"All tests"];
	NSMutableDictionary<NSString *, XCTestSuite *> *suites = [NSMutableDictionary new];

	for (Class testCaseClass in testCaseClasses(nil))
	{
		NSBundle *bundle = [NSBundle bundleForClass:testCaseClass];
		XCTestSuite *suite = suites[bundle.bundlePath];
		if (suite == nil)
		{
			suite = [self testSuiteWithName:bundle.bundlePath.lastPathComponent];
			suites[bundle.bundlePath] = suite;
			[all addTest:suite];
		}
		[suite addTest:[testCaseClass defaultTestSuite]];
	}
	return all;
}

+ (instancetype)testSuiteForBundlePath:(NSString *)bundlePath
{
	XCTestSuite *suite = [self testSuiteWithName:bundlePath.lastPathComponent];
	NSBundle *bundle = [NSBundle bundleWithPath:bundlePath];

	if (bundle.executablePath != nil)
	{
		for (Class testCaseClass in testCaseClasses(bundle.executablePath))
			[suite addTest:[testCaseClass defaultTestSuite]];
	}
	return suite;
}

+ (instancetype)testSuiteForTestCaseClass:(Class)testCaseClass
{
	XCTestSuite *suite = [self testSuiteWithName:NSStringFromClass(testCaseClass).pathExtension.length > 0 ?
		NSStringFromClass(testCaseClass).pathExtension : NSStringFromClass(testCaseClass)];
	suite.xct_testCaseClass = testCaseClass;
	for (NSInvocation *invocation in [testCaseClass testInvocations])
		[suite addTest:[testCaseClass testCaseWithInvocation:invocation]];
	return suite;
}

// "Class" or "Class/method", where Class can be without its Swift module.
static BOOL selects(NSString *specifier, NSString *className, NSString *methodName)
{
	NSRange slash = [specifier rangeOfString:@"/"];
	NSString *selectedClass = slash.location == NSNotFound ? specifier : [specifier substringToIndex:slash.location];

	if (![selectedClass isEqualToString:className] && ![selectedClass isEqualToString:className.pathExtension])
		return NO;
	return slash.location == NSNotFound || [[specifier substringFromIndex:NSMaxRange(slash)] isEqualToString:methodName];
}

+ (instancetype)testSuiteForTestCaseWithName:(NSString *)name
{
	XCTestSuite *suite = [self testSuiteWithName:name];
	for (Class testCaseClass in testCaseClasses(nil))
		for (XCTest *test in [testCaseClass defaultTestSuite].tests)
			if ([test isKindOfClass:[XCTestCase class]] &&
				selects(name, NSStringFromClass(testCaseClass), [(XCTestCase *) test xct_methodName]))
				[suite addTest:test];
	return suite;
}

+ (instancetype)xct_suiteForBundle:(NSBundle *)bundle specifiers:(NSArray<NSString *> *)specifiers
{
	XCTestSuite *all = [self testSuiteWithName:specifiers == nil ? @"All tests" : @"Selected tests"];
	XCTestSuite *suite = [self testSuiteForBundlePath:bundle.bundlePath];

	if (specifiers != nil)
	{
		XCTestSuite *selected = [self testSuiteWithName:suite.name];
		for (XCTestSuite *classSuite in suite.tests)
		{
			XCTestSuite *selectedClassSuite = [self testSuiteWithName:classSuite.name];
			selectedClassSuite.xct_testCaseClass = classSuite.xct_testCaseClass;
			NSString *className = NSStringFromClass(classSuite.xct_testCaseClass);
			for (XCTest *test in classSuite.tests)
			{
				NSString *method = [test isKindOfClass:[XCTestCase class]] ? [(XCTestCase *) test xct_methodName] : test.name;
				for (NSString *specifier in specifiers)
				{
					if (className != nil && selects(specifier, className, method))
					{
						[selectedClassSuite addTest:test];
						break;
					}
				}
			}
			if (selectedClassSuite.tests.count > 0)
				[selected addTest:selectedClassSuite];
		}
		suite = selected;
	}
	[all addTest:suite];
	return all;
}

- (void)addTest:(XCTest *)test { [_tests addObject:test]; }
- (NSArray *)tests { return [_tests copy]; }
- (NSString *)name { return _name; }
- (Class)testRunClass { return [XCTestSuiteRun class]; }

- (NSUInteger)testCaseCount
{
	NSUInteger count = 0;
	for (XCTest *test in _tests)
		count += test.testCaseCount;
	return count;
}

- (void)xct_performClassMethod:(SEL)selector run:(XCTestSuiteRun *)run
{
	@try
	{
		if (selector == @selector(setUp))
			[_testCaseClass setUp];
		else
			[_testCaseClass tearDown];
	}
	@catch (NSException *exception)
	{
		XCTIssue *issue = [[XCTIssue alloc] initWithType:XCTIssueTypeUncaughtException compactDescription:
			[NSString stringWithFormat:@"+%@ raised \"%@\", \"%@\"", NSStringFromSelector(selector), exception.name, exception.reason]];
		[[XCTestObservationCenter sharedTestObservationCenter] xct_testSuite:self didRecordIssue:issue];
		run.xct_ownFailureCount++;
	}
}

- (void)performTest:(XCTestRun *)run
{
	XCTestObservationCenter *center = [XCTestObservationCenter sharedTestObservationCenter];
	XCTestSuiteRun *suiteRun = (XCTestSuiteRun *) run;

	[run start];
	[center xct_testSuiteWillStart:self];
	[self setUp];
	if (_testCaseClass != Nil)
		[self xct_performClassMethod:@selector(setUp) run:suiteRun];
	for (XCTest *test in _tests)
	{
		@autoreleasepool
		{
			[test runTest];
			if (test.testRun != nil)
				[suiteRun addTestRun:test.testRun];
		}
	}
	if (_testCaseClass != Nil)
		[self xct_performClassMethod:@selector(tearDown) run:suiteRun];
	[self tearDown];
	[run stop];
	[center xct_testSuiteDidFinish:self];
}

@end
