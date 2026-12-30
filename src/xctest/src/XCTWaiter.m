#import "XCTestPrivate.h"

@implementation XCTRunLoopLatch
{
	CFRunLoopRef _runLoop;
	CFRunLoopSourceRef _source;
}

static void perform(void *info) {}

- (instancetype)init
{
	self = [super init];
	if (self != nil)
	{
		// Sources with equal contexts are equal, and a run loop holds one of them: info tells this one from another latch's.
		CFRunLoopSourceContext context = { .info = (__bridge void *) self, .perform = perform };
		_runLoop = (CFRunLoopRef) CFRetain(CFRunLoopGetCurrent());
		_source = CFRunLoopSourceCreate(NULL, 0, &context);
		CFRunLoopAddSource(_runLoop, _source, kCFRunLoopDefaultMode);
	}
	return self;
}

- (void)dealloc
{
	CFRunLoopSourceInvalidate(_source);
	CFRelease(_source);
	CFRelease(_runLoop);
}

- (void)signal
{
	CFRunLoopSourceSignal(_source);
	CFRunLoopWakeUp(_runLoop);
}

- (BOOL)waitUntil:(BOOL (NS_NOESCAPE ^)(void))condition timeout:(NSTimeInterval)timeout
{
	NSTimeInterval deadline = [NSProcessInfo processInfo].systemUptime + timeout;

	for (;;)
	{
		@autoreleasepool
		{
			if (condition())
				return YES;
			NSTimeInterval left = deadline - [NSProcessInfo processInfo].systemUptime;
			if (left <= 0)
				return NO;
			CFRunLoopRunInMode(kCFRunLoopDefaultMode, MIN(left, 1e8), true);
		}
	}
}

@end

@implementation XCTWaiter
{
	XCTRunLoopLatch *_latch;
	NSArray<XCTestExpectation *> *_expectations;
	NSArray<XCTestExpectation *> *_fulfilled;
	XCTWaiter *_outer;
	BOOL _interrupted;
	NSTimeInterval _deadline;
}

@synthesize delegate = _delegate;

// The innermost waiter of the thread.
static _Thread_local __unsafe_unretained XCTWaiter *threadWaiter;

- (instancetype)init { return [self initWithDelegate:nil]; }

- (instancetype)initWithDelegate:(id<XCTWaiterDelegate>)delegate
{
	self = [super init];
	if (self != nil)
	{
		_delegate = delegate;
		_fulfilled = @[];
	}
	return self;
}

- (NSArray<XCTestExpectation *> *)fulfilledExpectations { @synchronized (self) { return _fulfilled; } }

- (void)xct_expectationDidChange { [_latch signal]; }

// The expectations that are fulfilled, in the order of their fulfillment.
- (NSArray<XCTestExpectation *> *)xct_fulfilledInOrder
{
	NSMutableArray<XCTestExpectation *> *fulfilled = [NSMutableArray new];
	for (XCTestExpectation *expectation in _expectations)
		if (expectation.xct_isFulfilled)
			[fulfilled addObject:expectation];
	[fulfilled sortUsingComparator:^NSComparisonResult(XCTestExpectation *left, XCTestExpectation *right) {
		return left.xct_fulfillmentToken < right.xct_fulfillmentToken ? NSOrderedAscending :
			left.xct_fulfillmentToken > right.xct_fulfillmentToken ? NSOrderedDescending : NSOrderedSame;
	}];
	return fulfilled;
}

// Returns 0 while the wait goes on.
- (XCTWaiterResult)xct_evaluate:(BOOL)enforceOrder atEnd:(BOOL)atEnd
{
	NSArray<XCTestExpectation *> *fulfilled = [self xct_fulfilledInOrder];
	NSUInteger next = 0, missing = 0, inverted = 0;
	id<XCTWaiterDelegate> delegate = self.delegate;

	@synchronized (self) { _fulfilled = fulfilled; }
	for (XCTestExpectation *expectation in fulfilled)
	{
		if (expectation.inverted)
		{
			if ([delegate respondsToSelector:@selector(waiter:didFulfillInvertedExpectation:)])
				[delegate waiter:self didFulfillInvertedExpectation:expectation];
			return XCTWaiterResultInvertedFulfillment;
		}
	}
	for (XCTestExpectation *expectation in _expectations)
	{
		if (expectation.inverted)
		{
			inverted++;
			continue;
		}
		if (enforceOrder && next < fulfilled.count && fulfilled[next] != expectation)
		{
			if ([delegate respondsToSelector:@selector(waiter:fulfillmentDidViolateOrderingConstraintsForExpectation:requiredExpectation:)])
				[delegate waiter:self fulfillmentDidViolateOrderingConstraintsForExpectation:fulfilled[next] requiredExpectation:expectation];
			return XCTWaiterResultIncorrectOrder;
		}
		next++;
		if (!expectation.xct_isFulfilled)
			missing++;
	}
	if (missing == 0 && (inverted == 0 || atEnd))
		return XCTWaiterResultCompleted;
	return 0;
}

- (XCTWaiterResult)waitForExpectations:(NSArray<XCTestExpectation *> *)expectations timeout:(NSTimeInterval)seconds enforceOrder:(BOOL)enforceOrder
{
	__block XCTWaiterResult result = 0;

	if (_expectations != nil)
		[NSException raise:NSInternalInconsistencyException format:@"API violation - a waiter can wait only once at a time."];
	_expectations = [expectations copy];
	_latch = [XCTRunLoopLatch new];
	_outer = threadWaiter;
	_interrupted = NO;
	threadWaiter = self;
	_deadline = [NSProcessInfo processInfo].systemUptime + seconds;
	for (XCTestExpectation *expectation in _expectations)
		[expectation xct_beginWaiting:self];

	// An outer wait whose time is over ends the waits inside of it.
	NSTimeInterval limit = _deadline;
	XCTWaiter *limitingWaiter = nil;
	for (XCTWaiter *outer = _outer; outer != nil; outer = outer->_outer)
	{
		if (outer->_deadline < limit)
		{
			limit = outer->_deadline;
			limitingWaiter = outer;
		}
	}
	[_latch waitUntil:^BOOL {
		result = [self xct_evaluate:enforceOrder atEnd:NO];
		return result != 0;
	} timeout:limit - [NSProcessInfo processInfo].systemUptime];
	if (result == 0)
		result = [self xct_evaluate:enforceOrder atEnd:limitingWaiter == nil];

	id<XCTWaiterDelegate> delegate = self.delegate;
	if (result == 0 && limitingWaiter != nil)
	{
		result = XCTWaiterResultInterrupted;
		if ([delegate respondsToSelector:@selector(nestedWaiter:wasInterruptedByTimedOutWaiter:)])
			[delegate nestedWaiter:self wasInterruptedByTimedOutWaiter:limitingWaiter];
	}
	else if (result == 0)
	{
		result = XCTWaiterResultTimedOut;
		if ([delegate respondsToSelector:@selector(waiter:didTimeoutWithUnfulfilledExpectations:)])
		{
			NSMutableArray<XCTestExpectation *> *unfulfilled = [NSMutableArray new];
			for (XCTestExpectation *expectation in _expectations)
				if (!expectation.inverted && !expectation.xct_isFulfilled)
					[unfulfilled addObject:expectation];
			[delegate waiter:self didTimeoutWithUnfulfilledExpectations:unfulfilled];
		}
	}
	for (XCTestExpectation *expectation in _expectations)
		[expectation xct_endWaiting];
	threadWaiter = _outer;
	_outer = nil;
	_expectations = nil;
	return result;
}

- (XCTWaiterResult)waitForExpectations:(NSArray<XCTestExpectation *> *)expectations timeout:(NSTimeInterval)seconds
{
	return [self waitForExpectations:expectations timeout:seconds enforceOrder:NO];
}

- (XCTWaiterResult)waitForExpectations:(NSArray<XCTestExpectation *> *)expectations
{
	return [self waitForExpectations:expectations timeout:INFINITY enforceOrder:NO];
}

+ (XCTWaiterResult)waitForExpectations:(NSArray<XCTestExpectation *> *)expectations timeout:(NSTimeInterval)seconds enforceOrder:(BOOL)enforceOrder
{
	return [[self new] waitForExpectations:expectations timeout:seconds enforceOrder:enforceOrder];
}

+ (XCTWaiterResult)waitForExpectations:(NSArray<XCTestExpectation *> *)expectations timeout:(NSTimeInterval)seconds
{
	return [[self new] waitForExpectations:expectations timeout:seconds enforceOrder:NO];
}

+ (XCTWaiterResult)waitForExpectations:(NSArray<XCTestExpectation *> *)expectations
{
	return [[self new] waitForExpectations:expectations];
}

@end
