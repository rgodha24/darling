#import <XCTest/XCTestDefines.h>

@class XCTestSuite, XCTestCase, XCTIssue, XCTExpectedFailure;

NS_ASSUME_NONNULL_BEGIN

@protocol XCTestObservation <NSObject>
@optional
- (void)testBundleWillStart:(NSBundle *)testBundle;
- (void)testBundleDidFinish:(NSBundle *)testBundle;
- (void)testSuiteWillStart:(XCTestSuite *)testSuite;
- (void)testSuite:(XCTestSuite *)testSuite didRecordIssue:(XCTIssue *)issue NS_SWIFT_NAME(testSuite(_:didRecord:));
- (void)testSuite:(XCTestSuite *)testSuite didRecordExpectedFailure:(XCTExpectedFailure *)expectedFailure NS_SWIFT_NAME(testSuite(_:didRecord:));
- (void)testSuiteDidFinish:(XCTestSuite *)testSuite;
- (void)testCaseWillStart:(XCTestCase *)testCase;
- (void)testCase:(XCTestCase *)testCase didRecordIssue:(XCTIssue *)issue NS_SWIFT_NAME(testCase(_:didRecord:));
- (void)testCase:(XCTestCase *)testCase didRecordExpectedFailure:(XCTExpectedFailure *)expectedFailure NS_SWIFT_NAME(testCase(_:didRecord:));
/// Called when the observer does not implement testCase:didRecordIssue:.
- (void)testCase:(XCTestCase *)testCase didFailWithDescription:(NSString *)description inFile:(nullable NSString *)filePath atLine:(NSUInteger)lineNumber;
- (void)testCaseDidFinish:(XCTestCase *)testCase;
@end

/// Tells its observers about the progress of the tests. The main thread uses it.
@interface XCTestObservationCenter : NSObject
@property (class, readonly) XCTestObservationCenter *sharedTestObservationCenter NS_SWIFT_NAME(shared);
- (void)addTestObserver:(id<XCTestObservation>)testObserver;
- (void)removeTestObserver:(id<XCTestObservation>)testObserver;
@end

NS_ASSUME_NONNULL_END
