#import <XCTest/XCTestDefines.h>

@class XCTest, XCTIssue;

NS_ASSUME_NONNULL_BEGIN

/// Records one execution of a test.
@interface XCTestRun : NSObject

+ (instancetype)testRunWithTest:(XCTest *)test;
- (instancetype)initWithTest:(XCTest *)test NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

@property (readonly, strong) XCTest *test;
- (void)start;
- (void)stop;
@property (readonly, copy, nullable) NSDate *startDate;
@property (readonly, copy, nullable) NSDate *stopDate;
/// Seconds between start and stop.
@property (readonly) NSTimeInterval totalDuration;
/// Seconds spent in test cases.
@property (readonly) NSTimeInterval testDuration;
@property (readonly) NSUInteger testCaseCount;
@property (readonly) NSUInteger executionCount;
@property (readonly) NSUInteger skipCount;
@property (readonly) NSUInteger failureCount;
@property (readonly) NSUInteger unexpectedExceptionCount;
@property (readonly) NSUInteger totalFailureCount;
@property (readonly) BOOL hasSucceeded;
@property (readonly) BOOL hasBeenSkipped;

@end

@interface XCTestCaseRun : XCTestRun
- (void)recordIssue:(XCTIssue *)issue NS_SWIFT_NAME(record(_:));
@end

@interface XCTestSuiteRun : XCTestRun
@property (readonly, copy) NSArray<__kindof XCTestRun *> *testRuns;
- (void)addTestRun:(XCTestRun *)testRun;
@end

NS_ASSUME_NONNULL_END
