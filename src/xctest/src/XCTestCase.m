#import "XCTestPrivate.h"
#include <objc/runtime.h>

// A failure throws an instance to leave a test whose continueAfterFailure is NO.
@implementation _XCTInterruption
@end

/// XCTSkip in Objective-C throws an instance.
@interface XCTSkipException : NSException
@end
@implementation XCTSkipException
@end

@interface XCTActiveExpectedFailure : NSObject
@property (copy) NSString *reason;
@property XCTExpectedFailureOptions *options;
@property BOOL matched;
@end
@implementation XCTActiveExpectedFailure
@end

static XCTestCase *currentTestCase;

// Swift names the Objective-C methods of "func test() throws" and "func test() async" with these suffixes.
static NSString *const throwingSuffix = @"AndReturnError:";
static NSString *const asyncSuffix = @"WithCompletionHandler:";

typedef NS_ENUM(NSInteger, XCTMethodKind) {
	XCTMethodKindNone,
	XCTMethodKindPlain,
	XCTMethodKindThrowing,
	XCTMethodKindAsync,
	XCTMethodKindAsyncThrowing,
};

static XCTMethodKind methodKind(Method method)
{
	NSString *name = NSStringFromSelector(method_getName(method));
	const char *types = method_getTypeEncoding(method);

	if (![name hasPrefix:@"test"] || types == NULL)
		return XCTMethodKindNone;
	if (method_getNumberOfArguments(method) == 2)
		return types[0] == 'v' ? XCTMethodKindPlain : XCTMethodKindNone;
	if (method_getNumberOfArguments(method) != 3)
		return XCTMethodKindNone;
	if ([name hasSuffix:throwingSuffix] && types[0] == 'B')
		return XCTMethodKindThrowing;
	// The compiler encodes the signature of the block: with an error if the method throws.
	if ([name hasSuffix:asyncSuffix] && types[0] == 'v' && strstr(types, "@?<v@?") != NULL)
		return strstr(types, "@?<v@?@\"NSError\">") != NULL ? XCTMethodKindAsyncThrowing : XCTMethodKindAsync;
	return XCTMethodKindNone;
}

@implementation XCTestCase
{
	NSMutableArray *_teardownBlocks;
	NSMutableArray<XCTestExpectation *> *_expectations;
	NSMutableArray<XCTActiveExpectedFailure *> *_expectedFailures;
	BOOL _isAsync;
	// Performance
	NSArray<id<XCTMetric>> *_metrics;
	XCTPerformanceMeasurementTimestamp *_measureStart;
	XCTPerformanceMeasurementTimestamp *_measureStop;
}

@synthesize invocation = _invocation;
@synthesize continueAfterFailure = _continueAfterFailure;
@synthesize executionTimeAllowance = _executionTimeAllowance;

+ (XCTestCase *)xct_currentTestCase { @synchronized ([XCTestCase class]) { return currentTestCase; } }

+ (void)setUp {}
+ (void)tearDown {}

+ (instancetype)testCaseWithInvocation:(NSInvocation *)invocation { return [[self alloc] initWithInvocation:invocation]; }

- (instancetype)init { return [self initWithInvocation:nil]; }

- (instancetype)initWithInvocation:(NSInvocation *)invocation
{
	self = [super init];
	if (self != nil)
	{
		_invocation = invocation;
		_continueAfterFailure = YES;
		_executionTimeAllowance = 600;
		_teardownBlocks = [NSMutableArray new];
		_expectations = [NSMutableArray new];
		_expectedFailures = [NSMutableArray new];
	}
	return self;
}

+ (NSInvocation *)xct_invocationForSelector:(SEL)selector
{
	NSMethodSignature *signature = [self instanceMethodSignatureForSelector:selector];
	if (signature == nil)
		return nil;
	NSInvocation *invocation = [NSInvocation invocationWithMethodSignature:signature];
	invocation.selector = selector;
	return invocation;
}

- (instancetype)initWithSelector:(SEL)selector
{
	return [self initWithInvocation:[[self class] xct_invocationForSelector:selector]];
}

+ (instancetype)testCaseWithSelector:(SEL)selector
{
	NSInvocation *invocation = [self xct_invocationForSelector:selector];
	return invocation != nil ? [self testCaseWithInvocation:invocation] : nil;
}

+ (NSArray<NSInvocation *> *)testInvocations
{
	NSMutableSet<NSString *> *names = [NSMutableSet new];

	for (Class testCaseClass = self; testCaseClass != [XCTestCase class] && testCaseClass != Nil; testCaseClass = class_getSuperclass(testCaseClass))
	{
		unsigned int count;
		Method *methods = class_copyMethodList(testCaseClass, &count);
		for (unsigned int i = 0; i < count; i++)
			if (methodKind(methods[i]) != XCTMethodKindNone)
				[names addObject:NSStringFromSelector(method_getName(methods[i]))];
		free(methods);
	}

	NSMutableArray<NSInvocation *> *invocations = [NSMutableArray new];
	for (NSString *name in [names.allObjects sortedArrayUsingSelector:@selector(compare:)])
		[invocations addObject:[self xct_invocationForSelector:NSSelectorFromString(name)]];
	return invocations;
}

+ (XCTestSuite *)defaultTestSuite { return [XCTestSuite testSuiteForTestCaseClass:self]; }

- (NSString *)xct_methodName
{
	if (_invocation == nil)
		return @"(null)";
	NSString *name = NSStringFromSelector(_invocation.selector);
	for (NSString *suffix in @[ throwingSuffix, asyncSuffix ])
		if ([name hasSuffix:suffix])
			return [name substringToIndex:name.length - suffix.length];
	return name;
}

- (NSString *)name { return [NSString stringWithFormat:@"-[%@ %@]", NSStringFromClass([self class]), self.xct_methodName]; }
- (NSUInteger)testCaseCount { return 1; }
- (Class)testRunClass { return [XCTestCaseRun class]; }

// MARK: Recording

- (void)recordIssue:(XCTIssue *)issue
{
	XCTestCaseRun *run = (XCTestCaseRun *) self.testRun;

	@synchronized (_expectedFailures)
	{
		for (XCTActiveExpectedFailure *expected in _expectedFailures.reverseObjectEnumerator)
		{
			if (expected.options.issueMatcher != nil && !expected.options.issueMatcher(issue))
				continue;
			expected.matched = YES;
			[[XCTestObservationCenter sharedTestObservationCenter] xct_testCase:self
				didRecordExpectedFailure:[[XCTExpectedFailure alloc] initWithReason:expected.reason issue:issue]];
			return;
		}
	}
	[run recordIssue:issue];
	// Only a synchronous test on this thread can be left with an exception.
	if (!_continueAfterFailure && !_isAsync && [NSThread isMainThread] && issue.type != XCTIssueTypeUncaughtException && issue.type != XCTIssueTypeThrownError)
		@throw [_XCTInterruption new];
}

- (void)xct_recordSkip:(NSString *)reason file:(NSString *)file line:(NSInteger)line
{
	((XCTestCaseRun *) self.testRun).hasBeenSkipped = YES;
	[[XCTestObservationCenter sharedTestObservationCenter] xct_testCase:self didSkip:reason file:file line:line];
}

- (void)xct_recordError:(NSError *)error
{
	if ([error.domain isEqualToString:XCTSkipErrorDomain])
	{
		[self xct_recordSkip:error.userInfo[XCTSkipReasonKey] file:error.userInfo[XCTSkipFileKey] line:[error.userInfo[XCTSkipLineKey] integerValue]];
		return;
	}
	XCTIssue *issue = [[XCTIssue alloc] initWithType:XCTIssueTypeThrownError
		compactDescription:[NSString stringWithFormat:@"failed: caught error: \"%@\"", error]
		detailedDescription:nil sourceCodeContext:[XCTSourceCodeContext new] associatedError:error attachments:@[]];
	[self recordIssue:issue];
}

- (void)xct_pushExpectedFailure:(NSString *)reason options:(XCTExpectedFailureOptions *)options
{
	XCTActiveExpectedFailure *expected = [XCTActiveExpectedFailure new];
	expected.reason = reason;
	expected.options = options;
	@synchronized (_expectedFailures) { [_expectedFailures addObject:expected]; }
}

- (void)xct_popExpectedFailure
{
	XCTActiveExpectedFailure *expected;
	@synchronized (_expectedFailures)
	{
		expected = _expectedFailures.lastObject;
		[_expectedFailures removeLastObject];
	}
	if (expected != nil && !expected.matched && expected.options.strict)
		[self recordIssue:[[XCTIssue alloc] initWithType:XCTIssueTypeUnmatchedExpectedFailure compactDescription:
			expected.reason != nil ? [NSString stringWithFormat:@"Expected failure '%@' but none recorded.", expected.reason] :
			@"Expected failure but none recorded."]];
}

// MARK: Running

// Runs a part of the test and returns whether it ended without an exception and an error.
- (BOOL)xct_guard:(NSError *(NS_NOESCAPE ^)(void))part
{
	@try
	{
		NSError *error = part();
		if (error != nil)
			[self xct_recordError:error];
		return error == nil;
	}
	@catch (_XCTInterruption *interruption)
	{
	}
	@catch (XCTSkipException *skip)
	{
		[self xct_recordSkip:skip.reason file:skip.userInfo[XCTSkipFileKey] line:[skip.userInfo[XCTSkipLineKey] integerValue]];
	}
	@catch (NSException *exception)
	{
		NSString *description = [NSString stringWithFormat:@"failed: caught \"%@\", \"%@\"", exception.name, exception.reason];
		[self recordIssue:[[XCTIssue alloc] initWithType:XCTIssueTypeUncaughtException compactDescription:description
			detailedDescription:[NSString stringWithFormat:@"%@\n%@", description, exception.callStackSymbols]
			sourceCodeContext:[XCTSourceCodeContext new] associatedError:nil attachments:@[]]];
	}
	return NO;
}

// Starts asynchronous work and runs the run loop until it calls the completion handler.
- (NSError *)xct_await:(void (NS_NOESCAPE ^)(void (^completion)(NSError *error)))work
{
	XCTRunLoopLatch *latch = [XCTRunLoopLatch new];
	__block NSError *result = nil;
	__block BOOL finished = NO;
	BOOL wasAsync = _isAsync;

	_isAsync = YES;
	work(^(NSError *error) {
		@synchronized (latch)
		{
			result = error;
			finished = YES;
		}
		[latch signal];
	});
	[latch waitUntil:^BOOL { @synchronized (latch) { return finished; } } timeout:INFINITY];
	_isAsync = wasAsync;
	@synchronized (latch) { return result; }
}

- (NSError *)xct_performInvocation
{
	NSInvocation *invocation = _invocation;
	Method method = class_getInstanceMethod([self class], invocation.selector);

	switch (methodKind(method))
	{
		case XCTMethodKindThrowing:
		{
			__autoreleasing NSError *error = nil;
			NSError *__autoreleasing *errorPointer = &error;
			BOOL succeeded = YES;
			[invocation setArgument:&errorPointer atIndex:2];
			[invocation invokeWithTarget:self];
			[invocation getReturnValue:&succeeded];
			return succeeded ? nil : (error ?: [NSError errorWithDomain:XCTestErrorDomain code:XCTestErrorCodeFailureWhileWaiting userInfo:nil]);
		}
		case XCTMethodKindAsync:
			return [self xct_await:^(void (^completion)(NSError *)) {
				void (^handler)(void) = ^{ completion(nil); };
				[invocation setArgument:&handler atIndex:2];
				[invocation retainArguments];
				[invocation invokeWithTarget:self];
			}];
		case XCTMethodKindAsyncThrowing:
			return [self xct_await:^(void (^completion)(NSError *)) {
				[invocation setArgument:&completion atIndex:2];
				[invocation retainArguments];
				[invocation invokeWithTarget:self];
			}];
		default:
			[invocation invokeWithTarget:self];
			return nil;
	}
}

- (void)invokeTest
{
	BOOL ready = [self xct_guard:^{ return [self xct_await:^(void (^completion)(NSError *)) { [self setUpWithCompletionHandler:completion]; }]; }];
	ready = ready && [self xct_guard:^NSError * {
		NSError *error = nil;
		return [self setUpWithError:&error] ? nil : error;
	}];
	ready = ready && [self xct_guard:^NSError * { [self setUp]; return nil; }];
	if (ready && _invocation != nil)
		[self xct_guard:^{ return [self xct_performInvocation]; }];

	for (;;)
	{
		void (^block)(void (^)(NSError *));
		@synchronized (_teardownBlocks)
		{
			block = _teardownBlocks.lastObject;
			if (block == nil)
				break;
			[_teardownBlocks removeLastObject];
		}
		[self xct_guard:^{ return [self xct_await:block]; }];
	}
	[self xct_guard:^NSError * { [self tearDown]; return nil; }];
	[self xct_guard:^NSError * {
		NSError *error = nil;
		return [self tearDownWithError:&error] ? nil : error;
	}];
	[self xct_guard:^{ return [self xct_await:^(void (^completion)(NSError *)) { [self tearDownWithCompletionHandler:completion]; }]; }];

	for (XCTestExpectation *expectation in _expectations)
		if (!expectation.xct_hasBeenWaitedOn)
			[self xct_guard:^NSError * {
				[self recordIssue:[[XCTIssue alloc] initWithType:XCTIssueTypeAssertionFailure compactDescription:
					[NSString stringWithFormat:@"Failed due to unwaited expectation '%@'.", expectation.expectationDescription]]];
				return nil;
			}];
	[_expectations removeAllObjects];
	while (_expectedFailures.count > 0)
		[self xct_guard:^NSError * { [self xct_popExpectedFailure]; return nil; }];
}

- (void)performTest:(XCTestRun *)run
{
	XCTestObservationCenter *center = [XCTestObservationCenter sharedTestObservationCenter];
	XCTestCase *outer;

	@synchronized ([XCTestCase class])
	{
		outer = currentTestCase;
		currentTestCase = self;
	}
	[center xct_testCaseWillStart:self];
	[run start];
	@autoreleasepool
	{
		[self invokeTest];
	}
	[run stop];
	[center xct_testCaseDidFinish:self];
	@synchronized ([XCTestCase class]) { currentTestCase = outer; }
}

- (void)addTeardownBlock:(void (^)(void))block
{
	[self xct_addAsyncTeardownBlock:^(void (^completion)(NSError *)) {
		block();
		completion(nil);
	}];
}

- (void)xct_addAsyncTeardownBlock:(void (^)(void (^)(NSError *)))block
{
	@synchronized (_teardownBlocks) { [_teardownBlocks addObject:[block copy]]; }
}

// MARK: Attachments

- (void)addAttachment:(XCTAttachment *)attachment {} // There is no result bundle to keep it in.

// MARK: Expectations

- (void)xct_recordWaitFailure:(NSString *)description
{
	[self recordIssue:[[XCTIssue alloc] initWithType:XCTIssueTypeAssertionFailure compactDescription:description]];
}

static NSString *descriptions(NSArray<XCTestExpectation *> *expectations)
{
	NSMutableArray<NSString *> *names = [NSMutableArray new];
	for (XCTestExpectation *expectation in expectations)
		[names addObject:[NSString stringWithFormat:@"\"%@\"", expectation.expectationDescription]];
	return [names componentsJoinedByString:@", "];
}

// Waits and returns the description of the failure.
- (NSString *)xct_wait:(NSArray<XCTestExpectation *> *)expectations timeout:(NSTimeInterval)seconds enforceOrder:(BOOL)enforceOrder
{
	XCTWaiter *waiter = [[XCTWaiter alloc] initWithDelegate:nil];
	XCTWaiterResult result = [waiter waitForExpectations:expectations timeout:seconds enforceOrder:enforceOrder];
	NSMutableArray<XCTestExpectation *> *relevant = [NSMutableArray new];

	switch (result)
	{
		case XCTWaiterResultCompleted:
			return nil;
		case XCTWaiterResultTimedOut:
			for (XCTestExpectation *expectation in expectations)
				if (!expectation.inverted && !expectation.xct_isFulfilled)
					[relevant addObject:expectation];
			return [NSString stringWithFormat:@"Asynchronous wait failed: Exceeded timeout of %g seconds, with unfulfilled expectations: %@.", seconds, descriptions(relevant)];
		case XCTWaiterResultInvertedFulfillment:
			for (XCTestExpectation *expectation in expectations)
				if (expectation.inverted && expectation.xct_isFulfilled)
					[relevant addObject:expectation];
			return [NSString stringWithFormat:@"Asynchronous wait failed: Fulfilled inverted expectation %@.", descriptions(relevant)];
		case XCTWaiterResultIncorrectOrder:
			return [NSString stringWithFormat:@"Asynchronous wait failed: Failed to fulfill expectations in the required order: %@.", descriptions(expectations)];
		case XCTWaiterResultInterrupted:
			return @"Asynchronous wait failed: Interrupted by the timeout of an outer waiter.";
	}
}

- (void)waitForExpectations:(NSArray<XCTestExpectation *> *)expectations timeout:(NSTimeInterval)seconds enforceOrder:(BOOL)enforceOrder
{
	NSString *failure = [self xct_wait:expectations timeout:seconds enforceOrder:enforceOrder];
	if (failure != nil)
		[self xct_recordWaitFailure:failure];
}

- (void)waitForExpectations:(NSArray<XCTestExpectation *> *)expectations timeout:(NSTimeInterval)seconds
{
	[self waitForExpectations:expectations timeout:seconds enforceOrder:NO];
}

- (void)waitForExpectations:(NSArray<XCTestExpectation *> *)expectations
{
	[self waitForExpectations:expectations timeout:self.executionTimeAllowance enforceOrder:NO];
}

- (void)waitForExpectationsWithTimeout:(NSTimeInterval)timeout handler:(XCWaitCompletionHandler)handler
{
	NSMutableArray<XCTestExpectation *> *expectations = [NSMutableArray new];
	for (XCTestExpectation *expectation in _expectations)
		if (!expectation.xct_hasBeenWaitedOn)
			[expectations addObject:expectation];
	if (expectations.count == 0)
		[NSException raise:NSInternalInconsistencyException format:@"API violation - call made to wait without any expectations having been set."];

	NSString *failure = [self xct_wait:expectations timeout:timeout enforceOrder:NO];
	if (handler != nil)
	{
		BOOL timedOut = NO;
		for (XCTestExpectation *expectation in expectations)
			timedOut = timedOut || (!expectation.inverted && !expectation.xct_isFulfilled);
		handler(failure == nil ? nil : [NSError errorWithDomain:XCTestErrorDomain
			code:timedOut ? XCTestErrorCodeTimeoutWhileWaiting : XCTestErrorCodeFailureWhileWaiting
			userInfo:@{ NSLocalizedDescriptionKey: failure }]);
	}
	if (failure != nil)
		[self xct_recordWaitFailure:failure];
}

- (XCTestExpectation *)xct_add:(XCTestExpectation *)expectation
{
	expectation.assertForOverFulfill = YES;
	@synchronized (_expectations) { [_expectations addObject:expectation]; }
	return expectation;
}

- (XCTestExpectation *)expectationWithDescription:(NSString *)description
{
	return [self xct_add:[[XCTestExpectation alloc] initWithDescription:description]];
}

- (XCTestExpectation *)keyValueObservingExpectationForObject:(id)object keyPath:(NSString *)keyPath expectedValue:(id)expectedValue
{
	XCTestExpectation *expectation = [self xct_add:[[XCTKVOExpectation alloc] initWithKeyPath:keyPath object:object expectedValue:expectedValue]];
	expectation.assertForOverFulfill = NO;
	return expectation;
}

- (XCTestExpectation *)keyValueObservingExpectationForObject:(id)object keyPath:(NSString *)keyPath handler:(XCTKVOExpectationHandler)handler
{
	XCTKVOExpectation *expectation = [[XCTKVOExpectation alloc] initWithKeyPath:keyPath object:object];
	expectation.handler = handler;
	[self xct_add:expectation].assertForOverFulfill = NO;
	return expectation;
}

- (XCTestExpectation *)expectationForNotification:(NSNotificationName)notificationName object:(id)object handler:(XCTNSNotificationExpectationHandler)handler
{
	return [self expectationForNotification:notificationName object:object notificationCenter:[NSNotificationCenter defaultCenter] handler:handler];
}

- (XCTestExpectation *)expectationForNotification:(NSNotificationName)notificationName object:(id)object notificationCenter:(NSNotificationCenter *)notificationCenter handler:(XCTNSNotificationExpectationHandler)handler
{
	XCTNSNotificationExpectation *expectation = [[XCTNSNotificationExpectation alloc] initWithName:notificationName object:object notificationCenter:notificationCenter];
	expectation.handler = handler;
	[self xct_add:expectation].assertForOverFulfill = NO;
	return expectation;
}

- (XCTestExpectation *)expectationForPredicate:(NSPredicate *)predicate evaluatedWithObject:(id)object handler:(XCTNSPredicateExpectationHandler)handler
{
	XCTNSPredicateExpectation *expectation = [[XCTNSPredicateExpectation alloc] initWithPredicate:predicate object:object];
	expectation.handler = handler;
	[self xct_add:expectation].assertForOverFulfill = NO;
	return expectation;
}

// MARK: Performance

+ (NSArray<XCTPerformanceMetric> *)defaultPerformanceMetrics { return @[ XCTPerformanceMetric_WallClockTime ]; }
+ (NSArray<id<XCTMetric>> *)defaultMetrics { return @[ [XCTClockMetric new] ]; }
+ (XCTMeasureOptions *)defaultMeasureOptions { return [XCTMeasureOptions defaultOptions]; }

- (void)measureBlock:(void (NS_NOESCAPE ^)(void))block
{
	XCTMeasureOptions *options = [[self class] defaultMeasureOptions];
	options.iterationCount = 10;
	[self measureWithMetrics:[[self class] defaultMetrics] options:options block:block];
}

- (void)measureMetrics:(NSArray<XCTPerformanceMetric> *)metrics automaticallyStartMeasuring:(BOOL)automaticallyStartMeasuring forBlock:(void (NS_NOESCAPE ^)(void))block
{
	XCTMeasureOptions *options = [[self class] defaultMeasureOptions];
	options.iterationCount = 10;
	if (!automaticallyStartMeasuring)
		options.invocationOptions = XCTMeasurementInvocationManuallyStart;
	for (XCTPerformanceMetric metric in metrics)
		if (![metric isEqualToString:XCTPerformanceMetric_WallClockTime])
			[NSException raise:NSInvalidArgumentException format:@"Unknown metric: %@", metric];
	[self measureWithMetrics:@[ [XCTClockMetric new] ] options:options block:block];
}

- (void)measureWithMetrics:(NSArray<id<XCTMetric>> *)metrics block:(void (NS_NOESCAPE ^)(void))block
{
	[self measureWithMetrics:metrics options:[[self class] defaultMeasureOptions] block:block];
}

- (void)measureWithOptions:(XCTMeasureOptions *)options block:(void (NS_NOESCAPE ^)(void))block
{
	[self measureWithMetrics:[[self class] defaultMetrics] options:options block:block];
}

- (void)startMeasuring
{
	if (_metrics == nil || _measureStart != nil)
		[NSException raise:NSInternalInconsistencyException format:@"startMeasuring was called outside of a measured block or twice in it"];
	for (id<XCTMetric> metric in _metrics)
		if ([metric respondsToSelector:@selector(willBeginMeasuring)])
			[metric willBeginMeasuring];
	_measureStart = [XCTPerformanceMeasurementTimestamp new];
}

- (void)stopMeasuring
{
	if (_measureStart == nil || _measureStop != nil)
		[NSException raise:NSInternalInconsistencyException format:@"stopMeasuring was called without startMeasuring or twice"];
	_measureStop = [XCTPerformanceMeasurementTimestamp new];
	for (id<XCTMetric> metric in _metrics)
		if ([metric respondsToSelector:@selector(didStopMeasuring)])
			[metric didStopMeasuring];
}

- (void)measureWithMetrics:(NSArray<id<XCTMetric>> *)metrics options:(XCTMeasureOptions *)options block:(void (NS_NOESCAPE ^)(void))block
{
	if (_metrics != nil)
		[NSException raise:NSInternalInconsistencyException format:@"A block is measured already"];

	NSMutableArray<NSString *> *identifiers = [NSMutableArray new];
	NSMutableDictionary<NSString *, NSMutableArray<XCTPerformanceMeasurement *> *> *measurements = [NSMutableDictionary new];
	NSMutableArray *copies = [NSMutableArray new];
	for (id<XCTMetric> metric in metrics)
		[copies addObject:[metric copyWithZone:NULL]];
	_metrics = copies;
	@try
	{
		// The first iteration warms up and does not count.
		for (NSUInteger iteration = 0; iteration <= options.iterationCount; iteration++)
		{
			_measureStart = nil;
			_measureStop = nil;
			if (!(options.invocationOptions & XCTMeasurementInvocationManuallyStart))
				[self startMeasuring];
			block();
			if (_measureStart == nil)
				[NSException raise:NSInternalInconsistencyException format:@"The measured block did not call startMeasuring"];
			if (_measureStop == nil)
				[self stopMeasuring];
			if (iteration == 0)
				continue;
			for (id<XCTMetric> metric in _metrics)
			{
				NSError *error = nil;
				NSArray<XCTPerformanceMeasurement *> *reported = [metric reportMeasurementsFromStartTime:_measureStart toEndTime:_measureStop error:&error];
				if (reported == nil)
				{
					[self recordIssue:[[XCTIssue alloc] initWithType:XCTIssueTypeSystem compactDescription:
						[NSString stringWithFormat:@"Failed to report measurements: %@", error]]];
					return;
				}
				for (XCTPerformanceMeasurement *measurement in reported)
				{
					if (measurements[measurement.identifier] == nil)
					{
						measurements[measurement.identifier] = [NSMutableArray new];
						[identifiers addObject:measurement.identifier];
					}
					[measurements[measurement.identifier] addObject:measurement];
				}
			}
		}
	}
	@finally
	{
		_metrics = nil;
		_measureStart = nil;
		_measureStop = nil;
	}

	for (NSString *identifier in identifiers)
	{
		NSArray<XCTPerformanceMeasurement *> *values = measurements[identifier];
		NSMutableArray<NSString *> *texts = [NSMutableArray new];
		double sum = 0, squares = 0;
		for (XCTPerformanceMeasurement *value in values)
		{
			sum += value.doubleValue;
			[texts addObject:[NSString stringWithFormat:@"%f", value.doubleValue]];
		}
		double average = sum / values.count;
		for (XCTPerformanceMeasurement *value in values)
			squares += (value.doubleValue - average) * (value.doubleValue - average);
		double deviation = average != 0 ? sqrt(squares / values.count) / fabs(average) * 100 : 0;
		[[XCTestObservationCenter sharedTestObservationCenter] xct_testCase:self didMeasure:
			[NSString stringWithFormat:@"measured [%@, %@] average: %.3f, relative standard deviation: %.3f%%, values: [%@]",
				values.firstObject.displayName, values.firstObject.unitSymbol, average, deviation, [texts componentsJoinedByString:@", "]]];
	}
}

@end

// MARK: Functions of the assertions

static NSString *withMessage(NSString *failure, NSString *message)
{
	return message.length > 0 ? [NSString stringWithFormat:@"%@ - %@", failure, message] : failure;
}

void _XCTRecordIssueWithCurrentTest(XCTIssueType type, NSString *description, NSString *file, NSInteger line, NSError *error)
{
	XCTestCase *testCase = [XCTestCase xct_currentTestCase];
	XCTSourceCodeLocation *location = file != nil ? [[XCTSourceCodeLocation alloc] initWithFilePath:file lineNumber:line] : nil;

	if (testCase == nil)
	{
		// There is no test that could fail.
		NSLog(@"XCTest: failure outside of a test: %@:%ld: %@", file, (long) line, description);
		return;
	}
	[testCase recordIssue:[[XCTIssue alloc] initWithType:type compactDescription:description detailedDescription:nil
		sourceCodeContext:[[XCTSourceCodeContext alloc] initWithLocation:location] associatedError:error attachments:@[]]];
}

#define FORMAT_MESSAGE(message, format) \
	va_list args; \
	va_start(args, format); \
	NSString *message = format != nil ? [[NSString alloc] initWithFormat:format arguments:args] : nil; \
	va_end(args)

void _XCTRecordAssertionFailure(const char *file, NSUInteger line, NSString *failure, NSString *format, ...)
{
	FORMAT_MESSAGE(message, format);
	_XCTRecordIssueWithCurrentTest(XCTIssueTypeAssertionFailure, withMessage(failure, message), @(file), line, nil);
}

void _XCTRecordCaughtException(const char *file, NSUInteger line, NSString *assertion, id exception, NSString *format, ...)
{
	FORMAT_MESSAGE(message, format);
	NSString *text = [exception isKindOfClass:[NSException class]] ?
		[NSString stringWithFormat:@"%@ failed: throwing \"%@\"", assertion, [exception reason]] :
		[NSString stringWithFormat:@"%@ failed: throwing an object that is not an NSException", assertion];
	_XCTRecordIssueWithCurrentTest(XCTIssueTypeUncaughtException, withMessage(text, message), @(file), line, nil);
}

void _XCTSkipTest(const char *file, NSUInteger line, NSString *explanation, NSString *format, ...)
{
	FORMAT_MESSAGE(message, format);
	NSString *reason = explanation != nil ? [@"Test skipped: " stringByAppendingString:explanation] : @"Test skipped";
	@throw [[XCTSkipException alloc] initWithName:@"XCTSkip" reason:withMessage(reason, message)
		userInfo:@{ XCTSkipFileKey: @(file), XCTSkipLineKey: @(line) }];
}

NSString *_XCTDescribeValue(const void *value, const char *type)
{
	while (*type == 'r' || *type == 'A')
		type++;
	switch (*type)
	{
#define DESCRIBE(code, valueType, format) case code: return [NSString stringWithFormat:format, *(const valueType *) value];
		DESCRIBE('c', signed char, @"%d")
		DESCRIBE('C', unsigned char, @"%u")
		DESCRIBE('s', short, @"%d")
		DESCRIBE('S', unsigned short, @"%u")
		DESCRIBE('i', int, @"%d")
		DESCRIBE('I', unsigned int, @"%u")
		DESCRIBE('l', int, @"%d")
		DESCRIBE('L', unsigned int, @"%u")
		DESCRIBE('q', long long, @"%lld")
		DESCRIBE('Q', unsigned long long, @"%llu")
		DESCRIBE('f', float, @"%.9g")
		DESCRIBE('d', double, @"%.17g")
		DESCRIBE('D', long double, @"%.21Lg")
		DESCRIBE('*', char *, @"%s")
		DESCRIBE('^', void *, @"%p")
#undef DESCRIBE
		case 'B': return *(const bool *) value ? @"YES" : @"NO";
		case ':': return NSStringFromSelector(*(const SEL *) value);
		case '#': return NSStringFromClass(*(const Class *) value);
		case '@': return [*(const __unsafe_unretained id *) value description] ?: @"nil";
		default: return [[NSValue valueWithBytes:value objCType:type] description];
	}
}

static void expectFailure(NSString *reason, XCTExpectedFailureOptions *options, void (NS_NOESCAPE ^block)(void))
{
	XCTestCase *testCase = [XCTestCase xct_currentTestCase];
	BOOL enabled = testCase != nil && options.enabled;

	if (enabled)
		[testCase xct_pushExpectedFailure:reason options:options];
	if (block != nil)
	{
		@try { block(); }
		@finally
		{
			if (enabled)
				[testCase xct_popExpectedFailure];
		}
	}
}

void XCTExpectFailure(NSString *reason) { expectFailure(reason, [XCTExpectedFailureOptions new], nil); }
void XCTExpectFailureWithOptions(NSString *reason, XCTExpectedFailureOptions *options) { expectFailure(reason, options, nil); }
void XCTExpectFailureInBlock(NSString *reason, void (NS_NOESCAPE ^block)(void)) { expectFailure(reason, [XCTExpectedFailureOptions new], block); }
void XCTExpectFailureWithOptionsInBlock(NSString *reason, XCTExpectedFailureOptions *options, void (NS_NOESCAPE ^block)(void)) { expectFailure(reason, options, block); }
