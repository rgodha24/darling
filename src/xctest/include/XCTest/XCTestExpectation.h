#import <XCTest/XCTestDefines.h>

NS_ASSUME_NONNULL_BEGIN

/// An outcome that a test waits for.
NS_SWIFT_SENDABLE
@interface XCTestExpectation : NSObject

- (instancetype)initWithDescription:(NSString *)expectationDescription NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

@property (copy) NSString *expectationDescription;
/// The outcome must not happen while the test waits.
@property (getter=isInverted) BOOL inverted;
@property (nonatomic) NSUInteger expectedFulfillmentCount;
/// Whether a call of fulfill after the last expected one raises an exception.
@property (nonatomic) BOOL assertForOverFulfill;
- (void)fulfill;

@end

typedef BOOL (^XCTKVOExpectationHandler)(id observedObject, NSDictionary *change) NS_SWIFT_NAME(XCTKVOExpectation.Handler);

@interface XCTKVOExpectation : XCTestExpectation
- (instancetype)initWithKeyPath:(NSString *)keyPath object:(id)object expectedValue:(nullable id)expectedValue options:(NSKeyValueObservingOptions)options NS_DESIGNATED_INITIALIZER;
- (instancetype)initWithKeyPath:(NSString *)keyPath object:(id)object expectedValue:(nullable id)expectedValue;
- (instancetype)initWithKeyPath:(NSString *)keyPath object:(id)object;
- (instancetype)initWithDescription:(NSString *)expectationDescription NS_UNAVAILABLE;
@property (readonly, copy) NSString *keyPath;
@property (readonly, strong) id observedObject;
@property (readonly, strong, nullable) id expectedValue;
@property (readonly) NSKeyValueObservingOptions options;
@property (copy, nullable) XCTKVOExpectationHandler handler;
@end

typedef BOOL (^XCTNSNotificationExpectationHandler)(NSNotification *notification) NS_SWIFT_NAME(XCTNSNotificationExpectation.Handler);

@interface XCTNSNotificationExpectation : XCTestExpectation
- (instancetype)initWithName:(NSNotificationName)notificationName object:(nullable id)object notificationCenter:(NSNotificationCenter *)notificationCenter NS_DESIGNATED_INITIALIZER;
- (instancetype)initWithName:(NSNotificationName)notificationName object:(nullable id)object;
- (instancetype)initWithName:(NSNotificationName)notificationName;
- (instancetype)initWithDescription:(NSString *)expectationDescription NS_UNAVAILABLE;
@property (readonly, copy) NSNotificationName notificationName;
@property (readonly, strong, nullable) id observedObject;
@property (readonly, strong) NSNotificationCenter *notificationCenter;
@property (copy, nullable) XCTNSNotificationExpectationHandler handler;
@end

typedef BOOL (^XCTNSPredicateExpectationHandler)(void) NS_SWIFT_NAME(XCTNSPredicateExpectation.Handler);

@interface XCTNSPredicateExpectation : XCTestExpectation
- (instancetype)initWithPredicate:(NSPredicate *)predicate object:(nullable id)object NS_DESIGNATED_INITIALIZER;
- (instancetype)initWithDescription:(NSString *)expectationDescription NS_UNAVAILABLE;
@property (readonly, copy) NSPredicate *predicate;
@property (readonly, strong, nullable) id object;
@property (copy, nullable) XCTNSPredicateExpectationHandler handler;
@end

NS_ASSUME_NONNULL_END
