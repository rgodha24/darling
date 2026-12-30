#import "XCTestPrivate.h"

@implementation XCTestRun

@synthesize test = _test;
@synthesize startDate = _startDate;
@synthesize stopDate = _stopDate;

+ (instancetype)testRunWithTest:(XCTest *)test
{
	return [[self alloc] initWithTest:test];
}

- (instancetype)initWithTest:(XCTest *)test
{
	self = [super init];
	if (self != nil)
		_test = test;
	return self;
}

- (void)start
{
	if (_startDate != nil)
		[NSException raise:NSInternalInconsistencyException format:@"Invalid attempt to start a test run that has already been started: %@", self];
	_startDate = [NSDate date];
}

- (void)stop
{
	if (_startDate == nil)
		[NSException raise:NSInternalInconsistencyException format:@"Invalid attempt to stop a test run that has not been started: %@", self];
	if (_stopDate != nil)
		[NSException raise:NSInternalInconsistencyException format:@"Invalid attempt to stop a test run that has already been stopped: %@", self];
	_stopDate = [NSDate date];
}

- (NSTimeInterval)totalDuration
{
	return _stopDate != nil ? [_stopDate timeIntervalSinceDate:_startDate] : 0;
}

- (NSTimeInterval)testDuration { return self.totalDuration; }
- (NSUInteger)testCaseCount { return _test.testCaseCount; }
- (NSUInteger)executionCount { return 0; }
- (NSUInteger)skipCount { return 0; }
- (NSUInteger)failureCount { return 0; }
- (NSUInteger)unexpectedExceptionCount { return 0; }
- (NSUInteger)totalFailureCount { return self.failureCount + self.unexpectedExceptionCount; }
- (BOOL)hasSucceeded { return _stopDate != nil && self.totalFailureCount == 0; }
- (BOOL)hasBeenSkipped { return NO; }

@end

@implementation XCTestCaseRun
{
	NSUInteger _failures;
	NSUInteger _unexpected;
}

@synthesize hasBeenSkipped = _skipped;

- (void)recordIssue:(XCTIssue *)issue
{
	if (self.startDate == nil || self.stopDate != nil)
		[NSException raise:NSInternalInconsistencyException format:@"An issue was recorded for %@ while it was not running: %@", self.test.name, issue.compactDescription];

	BOOL expected = issue.type == XCTIssueTypeAssertionFailure || issue.type == XCTIssueTypePerformanceRegression ||
		issue.type == XCTIssueTypeUnmatchedExpectedFailure;
	@synchronized (self)
	{
		if (expected)
			_failures++;
		else
			_unexpected++;
	}
	[[XCTestObservationCenter sharedTestObservationCenter] xct_testCase:(XCTestCase *) self.test didRecordIssue:issue];
}

- (NSUInteger)executionCount { return self.startDate != nil ? 1 : 0; }
- (NSUInteger)skipCount { return _skipped ? 1 : 0; }
- (NSUInteger)failureCount { @synchronized (self) { return _failures; } }
- (NSUInteger)unexpectedExceptionCount { @synchronized (self) { return _unexpected; } }

@end

@implementation XCTestSuiteRun
{
	NSMutableArray<XCTestRun *> *_runs;
}

- (instancetype)initWithTest:(XCTest *)test
{
	self = [super initWithTest:test];
	if (self != nil)
		_runs = [NSMutableArray new];
	return self;
}

- (NSArray *)testRuns { return [_runs copy]; }
- (void)addTestRun:(XCTestRun *)testRun { [_runs addObject:testRun]; }

- (NSUInteger)xct_sum:(NSUInteger (^)(XCTestRun *run))value
{
	NSUInteger sum = 0;
	for (XCTestRun *run in _runs)
		sum += value(run);
	return sum;
}

- (NSTimeInterval)testDuration
{
	NSTimeInterval sum = 0;
	for (XCTestRun *run in _runs)
		sum += run.testDuration;
	return sum;
}

- (NSUInteger)executionCount { return [self xct_sum:^(XCTestRun *run) { return run.executionCount; }]; }
- (NSUInteger)skipCount { return [self xct_sum:^(XCTestRun *run) { return run.skipCount; }]; }
- (NSUInteger)failureCount { return [self xct_sum:^(XCTestRun *run) { return run.failureCount; }]; }
- (NSUInteger)unexpectedExceptionCount
{
	return _xct_ownFailureCount + [self xct_sum:^(XCTestRun *run) { return run.unexpectedExceptionCount; }];
}
- (BOOL)hasBeenSkipped { return _runs.count > 0 && self.skipCount == self.executionCount; }

@end
