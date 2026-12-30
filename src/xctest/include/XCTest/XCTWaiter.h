#import <XCTest/XCTestExpectation.h>

@class XCTWaiter;

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, XCTWaiterResult) {
	XCTWaiterResultCompleted = 1,
	XCTWaiterResultTimedOut,
	XCTWaiterResultIncorrectOrder,
	XCTWaiterResultInvertedFulfillment,
	XCTWaiterResultInterrupted,
} NS_SWIFT_NAME(XCTWaiter.Result);

@protocol XCTWaiterDelegate <NSObject>
@optional
- (void)waiter:(XCTWaiter *)waiter didTimeoutWithUnfulfilledExpectations:(NSArray<XCTestExpectation *> *)unfulfilledExpectations;
- (void)waiter:(XCTWaiter *)waiter fulfillmentDidViolateOrderingConstraintsForExpectation:(XCTestExpectation *)expectation requiredExpectation:(XCTestExpectation *)requiredExpectation;
- (void)waiter:(XCTWaiter *)waiter didFulfillInvertedExpectation:(XCTestExpectation *)expectation;
- (void)nestedWaiter:(XCTWaiter *)waiter wasInterruptedByTimedOutWaiter:(XCTWaiter *)outerWaiter;
@end

/// Runs the current thread's run loop until expectations are fulfilled.
@interface XCTWaiter : NSObject

- (instancetype)initWithDelegate:(nullable id<XCTWaiterDelegate>)delegate NS_DESIGNATED_INITIALIZER;
- (instancetype)init;
@property (nullable, weak) id<XCTWaiterDelegate> delegate;
@property (readonly) NSArray<XCTestExpectation *> *fulfilledExpectations;

- (XCTWaiterResult)waitForExpectations:(NSArray<XCTestExpectation *> *)expectations NS_SWIFT_NAME(wait(for:));
- (XCTWaiterResult)waitForExpectations:(NSArray<XCTestExpectation *> *)expectations timeout:(NSTimeInterval)seconds NS_SWIFT_NAME(wait(for:timeout:));
- (XCTWaiterResult)waitForExpectations:(NSArray<XCTestExpectation *> *)expectations timeout:(NSTimeInterval)seconds enforceOrder:(BOOL)enforceOrderOfFulfillment NS_SWIFT_NAME(wait(for:timeout:enforceOrder:));
+ (XCTWaiterResult)waitForExpectations:(NSArray<XCTestExpectation *> *)expectations NS_SWIFT_NAME(wait(for:));
+ (XCTWaiterResult)waitForExpectations:(NSArray<XCTestExpectation *> *)expectations timeout:(NSTimeInterval)seconds NS_SWIFT_NAME(wait(for:timeout:));
+ (XCTWaiterResult)waitForExpectations:(NSArray<XCTestExpectation *> *)expectations timeout:(NSTimeInterval)seconds enforceOrder:(BOOL)enforceOrderOfFulfillment NS_SWIFT_NAME(wait(for:timeout:enforceOrder:));

@end

NS_ASSUME_NONNULL_END
