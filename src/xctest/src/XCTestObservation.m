#import "XCTestPrivate.h"

static NSString *timestamp(NSDate *date)
{
	static NSDateFormatter *formatter;
	static dispatch_once_t once;
	dispatch_once(&once, ^{
		formatter = [NSDateFormatter new];
		formatter.locale = [NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"];
		formatter.dateFormat = @"yyyy-MM-dd HH:mm:ss.SSS";
	});
	return [formatter stringFromDate:date];
}

static void print(NSString *format, ...) NS_FORMAT_FUNCTION(1, 2);
static void print(NSString *format, ...)
{
	va_list args;
	va_start(args, format);
	NSString *line = [[[NSString alloc] initWithFormat:format arguments:args] stringByAppendingString:@"\n"];
	va_end(args);
	fflush(stdout);
	fputs(line.UTF8String, stderr);
}

static NSString *place(NSString *file, NSInteger line)
{
	return file != nil ? [NSString stringWithFormat:@"%@:%ld", file, (long) line] : @"<unknown>:0";
}

/// Writes the progress of the tests to standard error, in the format that tools which read the output of xctest know.
@interface XCTestLog : NSObject <XCTestObservation>
@end

@implementation XCTestLog

- (void)testSuiteWillStart:(XCTestSuite *)suite
{
	print(@"Test Suite '%@' started at %@.", suite.name, timestamp(suite.testRun.startDate));
}

- (void)testSuite:(XCTestSuite *)suite didRecordIssue:(XCTIssue *)issue
{
	print(@"%@: error: %@ : %@", place(nil, 0), suite.name, issue.compactDescription);
}

- (void)testSuiteDidFinish:(XCTestSuite *)suite
{
	XCTestRun *run = suite.testRun;
	NSString *skipped = run.skipCount == 0 ? @"" :
		[NSString stringWithFormat:@"%lu test%s skipped and ", (unsigned long) run.skipCount, run.skipCount == 1 ? "" : "s"];

	print(@"Test Suite '%@' %@ at %@.", suite.name, run.hasSucceeded ? @"passed" : @"failed", timestamp(run.stopDate));
	print(@"\t Executed %lu test%s, with %@%lu failure%s (%lu unexpected) in %.3f (%.3f) seconds",
		(unsigned long) run.executionCount, run.executionCount == 1 ? "" : "s", skipped,
		(unsigned long) run.totalFailureCount, run.totalFailureCount == 1 ? "" : "s", (unsigned long) run.unexpectedExceptionCount,
		run.testDuration, run.totalDuration);
}

- (void)testCaseWillStart:(XCTestCase *)testCase { print(@"Test Case '%@' started.", testCase.name); }

- (void)testCase:(XCTestCase *)testCase didRecordIssue:(XCTIssue *)issue
{
	XCTSourceCodeLocation *location = issue.sourceCodeContext.location;
	print(@"%@: error: %@ : %@", place(location.fileURL.path, location.lineNumber), testCase.name, issue.compactDescription);
}

- (void)testCase:(XCTestCase *)testCase didRecordExpectedFailure:(XCTExpectedFailure *)failure
{
	XCTSourceCodeLocation *location = failure.issue.sourceCodeContext.location;
	print(@"%@: %@ : Expected failure%@: %@", place(location.fileURL.path, location.lineNumber), testCase.name,
		failure.failureReason != nil ? [@" but " stringByAppendingString:failure.failureReason] : @"", failure.issue.compactDescription);
}

- (void)testCaseDidFinish:(XCTestCase *)testCase
{
	XCTestRun *run = testCase.testRun;
	print(@"Test Case '%@' %@ (%.3f seconds).", testCase.name,
		!run.hasSucceeded ? @"failed" : run.hasBeenSkipped ? @"skipped" : @"passed", run.totalDuration);
}

@end

@implementation XCTestObservationCenter
{
	XCTestLog *_log;
	NSMutableArray<id<XCTestObservation>> *_observers;
}

+ (XCTestObservationCenter *)sharedTestObservationCenter
{
	static XCTestObservationCenter *center;
	static dispatch_once_t once;
	dispatch_once(&once, ^{ center = [XCTestObservationCenter new]; });
	return center;
}

- (instancetype)init
{
	self = [super init];
	if (self != nil)
	{
		_log = [XCTestLog new];
		_observers = [NSMutableArray arrayWithObject:_log];
	}
	return self;
}

- (void)addTestObserver:(id<XCTestObservation>)observer
{
	@synchronized (self)
	{
		if ([_observers indexOfObjectIdenticalTo:observer] == NSNotFound)
			[_observers addObject:observer];
	}
}

- (void)removeTestObserver:(id<XCTestObservation>)observer
{
	@synchronized (self) { [_observers removeObjectIdenticalTo:observer]; }
}

- (void)xct_tell:(SEL)selector with:(void (NS_NOESCAPE ^)(id<XCTestObservation> observer))block
{
	NSArray<id<XCTestObservation>> *observers;
	@synchronized (self) { observers = [_observers copy]; }
	for (id<XCTestObservation> observer in observers)
		if ([observer respondsToSelector:selector])
			block(observer);
}

#define TELL(name, message) [self xct_tell:@selector(name) with:^(id<XCTestObservation> observer) { [observer message]; }]

- (void)xct_testBundleWillStart:(NSBundle *)bundle { TELL(testBundleWillStart:, testBundleWillStart:bundle); }
- (void)xct_testBundleDidFinish:(NSBundle *)bundle { TELL(testBundleDidFinish:, testBundleDidFinish:bundle); }
- (void)xct_testSuiteWillStart:(XCTestSuite *)suite { TELL(testSuiteWillStart:, testSuiteWillStart:suite); }
- (void)xct_testSuiteDidFinish:(XCTestSuite *)suite { TELL(testSuiteDidFinish:, testSuiteDidFinish:suite); }
- (void)xct_testCaseWillStart:(XCTestCase *)testCase { TELL(testCaseWillStart:, testCaseWillStart:testCase); }
- (void)xct_testCaseDidFinish:(XCTestCase *)testCase { TELL(testCaseDidFinish:, testCaseDidFinish:testCase); }

- (void)xct_testSuite:(XCTestSuite *)suite didRecordIssue:(XCTIssue *)issue
{
	[self xct_tell:@selector(testSuite:didRecordIssue:) with:^(id<XCTestObservation> observer) {
		[observer testSuite:suite didRecordIssue:issue];
	}];
}

- (void)xct_testCase:(XCTestCase *)testCase didRecordIssue:(XCTIssue *)issue
{
	XCTSourceCodeLocation *location = issue.sourceCodeContext.location;
	[self xct_tell:@selector(testCase:didRecordIssue:) with:^(id<XCTestObservation> observer) {
		[observer testCase:testCase didRecordIssue:issue];
	}];
	[self xct_tell:@selector(testCase:didFailWithDescription:inFile:atLine:) with:^(id<XCTestObservation> observer) {
		if (![observer respondsToSelector:@selector(testCase:didRecordIssue:)])
			[observer testCase:testCase didFailWithDescription:issue.compactDescription inFile:location.fileURL.path atLine:location.lineNumber];
	}];
}

- (void)xct_testCase:(XCTestCase *)testCase didRecordExpectedFailure:(XCTExpectedFailure *)failure
{
	[self xct_tell:@selector(testCase:didRecordExpectedFailure:) with:^(id<XCTestObservation> observer) {
		[observer testCase:testCase didRecordExpectedFailure:failure];
	}];
}

- (void)xct_testCase:(XCTestCase *)testCase didSkip:(NSString *)reason file:(NSString *)file line:(NSInteger)line
{
	print(@"%@: %@ : %@", place(file, line), testCase.name, reason);
}

- (void)xct_testCase:(XCTestCase *)testCase didMeasure:(NSString *)description
{
	print(@"%@: Test Case '%@' %@", place(nil, 0), testCase.name, description);
}

@end

BOOL _XCTRunBundle(NSBundle *bundle, NSArray<NSString *> *specifiers)
{
	XCTestObservationCenter *center = [XCTestObservationCenter sharedTestObservationCenter];
	XCTestSuite *suite = [XCTestSuite xct_suiteForBundle:bundle specifiers:specifiers];

	// The principal class of a test bundle is created before its tests run, to add observers.
	static id principal __attribute__((unused));
	if ([bundle objectForInfoDictionaryKey:@"NSPrincipalClass"] != nil)
		principal = [[bundle principalClass] new];
	[center xct_testBundleWillStart:bundle];
	[suite runTest];
	[center xct_testBundleDidFinish:bundle];
	return suite.testRun.hasSucceeded;
}

NSArray<NSDictionary *> *_XCTListTests(NSBundle *bundle)
{
	NSMutableArray<NSDictionary *> *classes = [NSMutableArray new];

	for (XCTestSuite *suite in [XCTestSuite testSuiteForBundlePath:bundle.bundlePath].tests)
	{
		NSMutableArray<NSString *> *methods = [NSMutableArray new];
		for (XCTest *test in suite.tests)
			if ([test isKindOfClass:[XCTestCase class]])
				[methods addObject:[(XCTestCase *) test xct_methodName]];
		if (suite.xct_testCaseClass != Nil)
			[classes addObject:@{ @"name": NSStringFromClass(suite.xct_testCaseClass), @"tests": methods }];
	}
	return classes;
}
