#import "XCTestPrivate.h"
#include <stdatomic.h>

@implementation XCTestExpectation
{
	NSUInteger _count;
	NSUInteger _token;
	BOOL _finished;
	__weak XCTWaiter *_waiter;
}

@synthesize expectationDescription = _expectationDescription;
@synthesize inverted = _inverted;
@synthesize expectedFulfillmentCount = _expectedFulfillmentCount;
@synthesize assertForOverFulfill = _assertForOverFulfill;
@synthesize xct_hasBeenWaitedOn = _hasBeenWaitedOn;

- (instancetype)initWithDescription:(NSString *)expectationDescription
{
	self = [super init];
	if (self != nil)
	{
		_expectationDescription = [expectationDescription copy];
		_expectedFulfillmentCount = 1;
	}
	return self;
}

- (NSString *)description { return self.expectationDescription; }

- (void)setExpectedFulfillmentCount:(NSUInteger)count
{
	if (count == 0)
		[NSException raise:NSInvalidArgumentException format:@"API violation - fulfillment count must be greater than 0."];
	@synchronized (self) { _expectedFulfillmentCount = count; }
}

- (BOOL)xct_isFulfilled { @synchronized (self) { return _count >= _expectedFulfillmentCount; } }
- (NSUInteger)xct_fulfillmentToken { @synchronized (self) { return _token; } }

- (void)fulfill
{
	static atomic_ulong nextToken;
	XCTWaiter *waiter;

	@synchronized (self)
	{
		// A test that did not wait long enough is over; its expectations no longer matter.
		if (_finished && !_assertForOverFulfill)
			return;
		if (_count >= _expectedFulfillmentCount && _assertForOverFulfill)
			[NSException raise:NSInternalInconsistencyException format:@"API violation - multiple calls made to -[XCTestExpectation fulfill] for %@.", _expectationDescription];
		_count++;
		if (_count == _expectedFulfillmentCount)
			_token = atomic_fetch_add(&nextToken, 1) + 1;
		waiter = _waiter;
	}
	[waiter xct_expectationDidChange];
}

- (void)xct_beginWaiting:(XCTWaiter *)waiter
{
	@synchronized (self)
	{
		if (_waiter != nil)
			[NSException raise:NSInternalInconsistencyException format:@"API violation - expectations can only be waited on once, %@ has already been waited on.", _expectationDescription];
		_waiter = waiter;
		_hasBeenWaitedOn = YES;
	}
}

- (void)xct_endWaiting
{
	@synchronized (self)
	{
		_waiter = nil;
		_finished = YES;
	}
}

@end

static char kvoContext;

@implementation XCTKVOExpectation
{
	BOOL _observing;
}

@synthesize keyPath = _keyPath;
@synthesize observedObject = _observedObject;
@synthesize expectedValue = _expectedValue;
@synthesize options = _options;
@synthesize handler = _handler;

- (instancetype)initWithKeyPath:(NSString *)keyPath object:(id)object expectedValue:(id)expectedValue options:(NSKeyValueObservingOptions)options
{
	self = [super initWithDescription:[NSString stringWithFormat:@"Expect value of '%@' of %@%@", keyPath, object,
		expectedValue != nil ? [NSString stringWithFormat:@" to be '%@'", expectedValue] : @""]];
	if (self != nil)
	{
		_keyPath = [keyPath copy];
		_observedObject = object;
		_expectedValue = expectedValue;
		_options = options;
		_observing = YES;
		[object addObserver:self forKeyPath:keyPath options:options context:&kvoContext];
	}
	return self;
}

- (instancetype)initWithKeyPath:(NSString *)keyPath object:(id)object expectedValue:(id)expectedValue
{
	return [self initWithKeyPath:keyPath object:object expectedValue:expectedValue options:NSKeyValueObservingOptionNew | NSKeyValueObservingOptionOld | NSKeyValueObservingOptionInitial];
}

- (instancetype)initWithKeyPath:(NSString *)keyPath object:(id)object
{
	return [self initWithKeyPath:keyPath object:object expectedValue:nil options:NSKeyValueObservingOptionNew | NSKeyValueObservingOptionOld];
}

- (void)xct_stop
{
	@synchronized (self)
	{
		if (!_observing)
			return;
		_observing = NO;
	}
	[_observedObject removeObserver:self forKeyPath:_keyPath context:&kvoContext];
}

- (void)observeValueForKeyPath:(NSString *)keyPath ofObject:(id)object change:(NSDictionary *)change context:(void *)context
{
	if (context != &kvoContext)
	{
		[super observeValueForKeyPath:keyPath ofObject:object change:change context:context];
		return;
	}
	XCTKVOExpectationHandler handler = self.handler;
	BOOL met = handler != nil ? handler(object, change) :
		_expectedValue == nil || [_expectedValue isEqual:[object valueForKeyPath:keyPath]];
	if (met && !self.xct_isFulfilled)
		[self fulfill];
}

- (void)xct_endWaiting
{
	[self xct_stop];
	[super xct_endWaiting];
}

- (void)dealloc { [self xct_stop]; }

@end

@implementation XCTNSNotificationExpectation
{
	id _token;
}

@synthesize notificationName = _notificationName;
@synthesize observedObject = _observedObject;
@synthesize notificationCenter = _notificationCenter;
@synthesize handler = _handler;

- (instancetype)initWithName:(NSNotificationName)name object:(id)object notificationCenter:(NSNotificationCenter *)center
{
	self = [super initWithDescription:[NSString stringWithFormat:@"Expect notification '%@' from %@", name, object ?: @"any object"]];
	if (self != nil)
	{
		_notificationName = [name copy];
		_observedObject = object;
		_notificationCenter = center;
		__weak XCTNSNotificationExpectation *weakSelf = self;
		_token = [center addObserverForName:name object:object queue:nil usingBlock:^(NSNotification *notification) {
			XCTNSNotificationExpectation *expectation = weakSelf;
			XCTNSNotificationExpectationHandler handler = expectation.handler;
			if (expectation != nil && !expectation.xct_isFulfilled && (handler == nil || handler(notification)))
				[expectation fulfill];
		}];
	}
	return self;
}

- (instancetype)initWithName:(NSNotificationName)name object:(id)object
{
	return [self initWithName:name object:object notificationCenter:[NSNotificationCenter defaultCenter]];
}

- (instancetype)initWithName:(NSNotificationName)name { return [self initWithName:name object:nil]; }

- (void)xct_endWaiting
{
	[_notificationCenter removeObserver:_token];
	[super xct_endWaiting];
}

- (void)dealloc { [_notificationCenter removeObserver:_token]; }

@end

@implementation XCTNSPredicateExpectation
{
	CFRunLoopTimerRef _timer;
}

@synthesize predicate = _predicate;
@synthesize object = _object;
@synthesize handler = _handler;

- (instancetype)initWithPredicate:(NSPredicate *)predicate object:(id)object
{
	self = [super initWithDescription:[NSString stringWithFormat:@"Expect predicate `%@` for object %@", predicate, object]];
	if (self != nil)
	{
		_predicate = predicate;
		_object = object;
	}
	return self;
}

- (void)xct_evaluatePredicate
{
	XCTNSPredicateExpectationHandler handler = self.handler;
	if (!self.xct_isFulfilled && [_predicate evaluateWithObject:_object] && (handler == nil || handler()))
		[self fulfill];
}

- (void)xct_beginWaiting:(XCTWaiter *)waiter
{
	[super xct_beginWaiting:waiter];
	__weak XCTNSPredicateExpectation *weakSelf = self;
	_timer = CFRunLoopTimerCreateWithHandler(NULL, CFAbsoluteTimeGetCurrent(), 0.1, 0, 0, ^(CFRunLoopTimerRef timer) {
		[weakSelf xct_evaluatePredicate];
	});
	CFRunLoopAddTimer(CFRunLoopGetCurrent(), _timer, kCFRunLoopDefaultMode);
}

- (void)xct_endWaiting
{
	CFRunLoopTimerInvalidate(_timer);
	CFRelease(_timer);
	_timer = NULL;
	[super xct_endWaiting];
}

@end
