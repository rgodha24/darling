#import <XCTest/XCTestDefines.h>

@class XCTMeasureOptions;

NS_ASSUME_NONNULL_BEGIN

typedef NSString *XCTPerformanceMetric NS_TYPED_EXTENSIBLE_ENUM;
XCT_EXPORT XCTPerformanceMetric const XCTPerformanceMetric_WallClockTime NS_SWIFT_NAME(XCTPerformanceMetric.wallClockTime);

@interface XCTPerformanceMeasurementTimestamp : NSObject <NSCopying>
- (instancetype)initWithAbsoluteTime:(uint64_t)absoluteTime date:(NSDate *)date NS_DESIGNATED_INITIALIZER;
- (instancetype)init;
@property (readonly) uint64_t absoluteTime;
@property (readonly) uint64_t absoluteTimeNanoSeconds;
@property (readonly, copy) NSDate *date;
@end

@interface XCTPerformanceMeasurement : NSObject
- (instancetype)initWithIdentifier:(NSString *)identifier displayName:(NSString *)displayName doubleValue:(double)doubleValue unitSymbol:(NSString *)unitSymbol NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;
@property (readonly, copy) NSString *identifier;
@property (readonly, copy) NSString *displayName;
@property (readonly) double doubleValue;
@property (readonly, copy) NSString *unitSymbol;
@end

@protocol XCTMetric <NSCopying, NSObject>
- (nullable NSArray<XCTPerformanceMeasurement *> *)reportMeasurementsFromStartTime:(XCTPerformanceMeasurementTimestamp *)startTime toEndTime:(XCTPerformanceMeasurementTimestamp *)endTime error:(NSError **)error NS_SWIFT_NAME(reportMeasurements(from:to:));
@optional
- (void)willBeginMeasuring;
- (void)didStopMeasuring;
@end

@interface XCTClockMetric : NSObject <XCTMetric>
- (instancetype)init;
@end

/// The processor time of the current process.
@interface XCTCPUMetric : NSObject <XCTMetric>
- (instancetype)init;
@end

/// The physical memory of the current process.
@interface XCTMemoryMetric : NSObject <XCTMetric>
- (instancetype)init;
@end

/// The bytes that the current process writes to disk.
@interface XCTStorageMetric : NSObject <XCTMetric>
- (instancetype)init;
@end

typedef NS_OPTIONS(NSUInteger, XCTMeasurementInvocationOptions) {
	XCTMeasurementInvocationNone = 0,
	/// The block calls startMeasuring.
	XCTMeasurementInvocationManuallyStart = 1 << 0,
	/// The block calls stopMeasuring.
	XCTMeasurementInvocationManuallyStop = 1 << 1,
} NS_SWIFT_NAME(XCTMeasureOptions.InvocationOptions);

@interface XCTMeasureOptions : NSObject <NSCopying>
@property (class, readonly) XCTMeasureOptions *defaultOptions;
@property XCTMeasurementInvocationOptions invocationOptions;
@property (nonatomic) NSUInteger iterationCount;
@end

NS_ASSUME_NONNULL_END
