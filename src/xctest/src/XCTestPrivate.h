#import <XCTest/XCTest.h>

/// Between the framework and libXCTestSwiftSupport or the tools.

// Swift errors that end a test without a failure have this domain.
#define XCTSkipErrorDomain @"XCTSkipErrorDomain"
#define XCTSkipReasonKey @"XCTSkipReason"
#define XCTSkipFileKey @"XCTSkipFile"
#define XCTSkipLineKey @"XCTSkipLine"

XCT_EXPORT void _XCTRecordIssueWithCurrentTest(XCTIssueType type, NSString *description, NSString *file, NSInteger line, NSError *error);

/// Runs a suite with the observers of the framework and returns whether it succeeded.
XCT_EXPORT BOOL _XCTRunBundle(NSBundle *bundle, NSArray<NSString *> *specifiers);
/// The classes and methods of the tests in a bundle: { class name: [ method name ] }, in the order in which they run.
XCT_EXPORT NSArray<NSDictionary *> *_XCTListTests(NSBundle *bundle);

@interface XCTestCase ()
+ (XCTestCase *)xct_currentTestCase;
- (void)xct_addAsyncTeardownBlock:(void (^)(void (^completion)(NSError *error)))block;
- (void)xct_recordSkip:(NSString *)reason file:(NSString *)file line:(NSInteger)line;
- (void)xct_pushExpectedFailure:(NSString *)reason options:(XCTExpectedFailureOptions *)options;
- (void)xct_popExpectedFailure;
- (NSString *)xct_methodName;
@end

@interface XCTestCaseRun ()
@property (readwrite) BOOL hasBeenSkipped;
@end

@interface XCTestSuiteRun ()
/// Exceptions from the class methods setUp and tearDown.
@property (nonatomic) NSUInteger xct_ownFailureCount;
@end

@interface XCTestSuite ()
+ (instancetype)xct_suiteForBundle:(NSBundle *)bundle specifiers:(NSArray<NSString *> *)specifiers;
@property (nonatomic) Class xct_testCaseClass;
@end

@interface XCTExpectedFailure ()
- (instancetype)initWithReason:(NSString *)reason issue:(XCTIssue *)issue;
@end

@interface XCTestExpectation ()
/// Whether a test case created it, and has to wait for it.
@property BOOL xct_hasBeenWaitedOn;
@property (readonly) BOOL xct_isFulfilled;
@property (readonly) NSUInteger xct_fulfillmentToken;
- (void)xct_beginWaiting:(XCTWaiter *)waiter;
- (void)xct_endWaiting;
@end

@interface XCTWaiter ()
- (void)xct_expectationDidChange;
@end

/// Lets a thread run its run loop until something happens on another thread.
@interface XCTRunLoopLatch : NSObject
- (instancetype)init;
- (void)signal;
/// Returns whether the condition became true before the timeout. The condition is evaluated on the calling thread.
- (BOOL)waitUntil:(BOOL (NS_NOESCAPE ^)(void))condition timeout:(NSTimeInterval)timeout;
@end

@interface XCTestObservationCenter ()
- (void)xct_testBundleWillStart:(NSBundle *)bundle;
- (void)xct_testBundleDidFinish:(NSBundle *)bundle;
- (void)xct_testSuiteWillStart:(XCTestSuite *)suite;
- (void)xct_testSuite:(XCTestSuite *)suite didRecordIssue:(XCTIssue *)issue;
- (void)xct_testSuiteDidFinish:(XCTestSuite *)suite;
- (void)xct_testCaseWillStart:(XCTestCase *)testCase;
- (void)xct_testCase:(XCTestCase *)testCase didRecordIssue:(XCTIssue *)issue;
- (void)xct_testCase:(XCTestCase *)testCase didRecordExpectedFailure:(XCTExpectedFailure *)failure;
- (void)xct_testCase:(XCTestCase *)testCase didSkip:(NSString *)reason file:(NSString *)file line:(NSInteger)line;
- (void)xct_testCase:(XCTestCase *)testCase didMeasure:(NSString *)description;
- (void)xct_testCaseDidFinish:(XCTestCase *)testCase;
@end
