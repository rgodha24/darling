#import <XCTest/XCTestDefines.h>

@class XCTestRun;

NS_ASSUME_NONNULL_BEGIN

/// The base of test cases and test suites.
@interface XCTest : NSObject

/// The number of test cases that run when the receiver runs.
@property (readonly) NSUInteger testCaseCount;
@property (readonly, copy) NSString *name;
/// The class whose instance records a run of the receiver.
@property (readonly, nullable) Class testRunClass;
@property (readonly, nullable) XCTestRun *testRun;

- (void)performTest:(XCTestRun *)run NS_SWIFT_NAME(perform(_:));
/// Creates an instance of testRunClass and calls performTest: with it.
- (void)runTest NS_SWIFT_NAME(run());

- (void)setUpWithCompletionHandler:(void (^ NS_SWIFT_SENDABLE)(NSError *_Nullable error))completion NS_SWIFT_ASYNC_NAME(setUp());
- (BOOL)setUpWithError:(NSError **)error;
- (void)setUp;
- (void)tearDown;
- (BOOL)tearDownWithError:(NSError **)error;
- (void)tearDownWithCompletionHandler:(void (^ NS_SWIFT_SENDABLE)(NSError *_Nullable error))completion NS_SWIFT_ASYNC_NAME(tearDown());

@end

NS_ASSUME_NONNULL_END
