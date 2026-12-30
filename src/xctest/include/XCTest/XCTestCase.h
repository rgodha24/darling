#import <XCTest/XCAbstractTest.h>
#import <XCTest/XCTestExpectation.h>
#import <XCTest/XCTWaiter.h>
#import <XCTest/XCTMetric.h>
#import <XCTest/XCTActivity.h>

@class XCTestSuite, XCTIssue, XCTAttachment;

NS_ASSUME_NONNULL_BEGIN

typedef void (^XCWaitCompletionHandler)(NSError *_Nullable error);

/// The base class of test cases. Each method that begins with "test" and takes no arguments is a test, which runs in
/// an instance of its own.
// Swift exposes the methods of the subclasses of a class with this annotation to Objective-C.
__attribute__((annotate("swift_objc_members")))
@interface XCTestCase : XCTest <XCTWaiterDelegate>

- (instancetype)init;
- (instancetype)initWithInvocation:(nullable NSInvocation *)invocation NS_DESIGNATED_INITIALIZER;
+ (instancetype)testCaseWithInvocation:(nullable NSInvocation *)invocation;
- (instancetype)initWithSelector:(SEL)selector;
+ (nullable instancetype)testCaseWithSelector:(SEL)selector;

@property (strong, nullable) NSInvocation *invocation;
@property (class, readonly, copy) NSArray<NSInvocation *> *testInvocations;
/// Calls the methods for setup, the test and the methods for teardown.
- (void)invokeTest;
/// Whether the test goes on after a failure.
@property BOOL continueAfterFailure;
- (void)recordIssue:(XCTIssue *)issue NS_SWIFT_NAME(record(_:));
@property NSTimeInterval executionTimeAllowance;

/// Adds a block that runs after the test and before tearDown. The last one added runs first.
- (void)addTeardownBlock:(void (^)(void))block;

@end

@interface XCTestCase (XCTestSuiteExtensions)
@property (class, readonly) XCTestSuite *defaultTestSuite;
+ (void)setUp;
+ (void)tearDown;
@end

@interface XCTestCase (XCTActivity) <XCTActivity>
- (void)addAttachment:(XCTAttachment *)attachment NS_SWIFT_NAME(add(_:));
@end

@interface XCTestCase (XCTestAsynchronousTesting)

- (XCTestExpectation *)expectationWithDescription:(NSString *)description NS_SWIFT_NAME(expectation(description:));
/// Waits for the expectations that the methods of this class created.
- (void)waitForExpectationsWithTimeout:(NSTimeInterval)timeout handler:(nullable XCWaitCompletionHandler)handler NS_SWIFT_NAME(waitForExpectations(timeout:handler:));
- (void)waitForExpectations:(NSArray<XCTestExpectation *> *)expectations NS_SWIFT_NAME(wait(for:));
- (void)waitForExpectations:(NSArray<XCTestExpectation *> *)expectations timeout:(NSTimeInterval)seconds NS_SWIFT_NAME(wait(for:timeout:));
- (void)waitForExpectations:(NSArray<XCTestExpectation *> *)expectations timeout:(NSTimeInterval)seconds enforceOrder:(BOOL)enforceOrderOfFulfillment NS_SWIFT_NAME(wait(for:timeout:enforceOrder:));
- (XCTestExpectation *)keyValueObservingExpectationForObject:(id)object keyPath:(NSString *)keyPath expectedValue:(nullable id)expectedValue NS_SWIFT_NAME(keyValueObservingExpectation(for:keyPath:expectedValue:));
- (XCTestExpectation *)keyValueObservingExpectationForObject:(id)object keyPath:(NSString *)keyPath handler:(nullable XCTKVOExpectationHandler)handler NS_SWIFT_NAME(keyValueObservingExpectation(for:keyPath:handler:));
- (XCTestExpectation *)expectationForNotification:(NSNotificationName)notificationName object:(nullable id)object handler:(nullable XCTNSNotificationExpectationHandler)handler NS_SWIFT_NAME(expectation(forNotification:object:handler:));
- (XCTestExpectation *)expectationForNotification:(NSNotificationName)notificationName object:(nullable id)object notificationCenter:(NSNotificationCenter *)notificationCenter handler:(nullable XCTNSNotificationExpectationHandler)handler NS_SWIFT_NAME(expectation(forNotification:object:notificationCenter:handler:));
- (XCTestExpectation *)expectationForPredicate:(NSPredicate *)predicate evaluatedWithObject:(nullable id)object handler:(nullable XCTNSPredicateExpectationHandler)handler NS_SWIFT_NAME(expectation(for:evaluatedWith:handler:));

@end

@interface XCTestCase (XCTPerformanceAnalysis)

@property (class, readonly, copy) NSArray<XCTPerformanceMetric> *defaultPerformanceMetrics;
@property (class, readonly, copy) NSArray<id<XCTMetric>> *defaultMetrics;
@property (class, readonly, copy) XCTMeasureOptions *defaultMeasureOptions;
/// Runs the block ten times and reports the time that it took.
- (void)measureBlock:(void (NS_NOESCAPE ^)(void))block NS_SWIFT_NAME(measure(_:));
- (void)measureMetrics:(NSArray<XCTPerformanceMetric> *)metrics automaticallyStartMeasuring:(BOOL)automaticallyStartMeasuring forBlock:(void (NS_NOESCAPE ^)(void))block NS_SWIFT_NAME(measureMetrics(_:automaticallyStartMeasuring:for:));
- (void)measureWithMetrics:(NSArray<id<XCTMetric>> *)metrics block:(void (NS_NOESCAPE ^)(void))block NS_SWIFT_NAME(measure(metrics:block:));
- (void)measureWithOptions:(XCTMeasureOptions *)options block:(void (NS_NOESCAPE ^)(void))block NS_SWIFT_NAME(measure(options:block:));
- (void)measureWithMetrics:(NSArray<id<XCTMetric>> *)metrics options:(XCTMeasureOptions *)options block:(void (NS_NOESCAPE ^)(void))block NS_SWIFT_NAME(measure(metrics:options:block:));
- (void)startMeasuring;
- (void)stopMeasuring;

@end

NS_ASSUME_NONNULL_END
