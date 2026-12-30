#import <Foundation/NSObject.h>
#import <Foundation/NSNotification.h>

NS_ASSUME_NONNULL_BEGIN

@class NSString, NSTimeZone;

@class NSString;

FOUNDATION_EXPORT NSNotificationName const NSSystemClockDidChangeNotification;

typedef double NSTimeInterval;

#define NSTimeIntervalSince1970 978307200.0

NS_SWIFT_SENDABLE
@interface NSDate : NSObject <NSCopying, NSSecureCoding>

@property (readonly) NSTimeInterval timeIntervalSinceReferenceDate;

@end

@interface NSDate (NSExtendedDate)

@property (class, readonly) NSTimeInterval timeIntervalSinceReferenceDate;
- (NSTimeInterval)timeIntervalSinceDate:(NSDate *)other;
@property (readonly) NSTimeInterval timeIntervalSinceNow;
@property (readonly) NSTimeInterval timeIntervalSince1970;
- (id)addTimeInterval:(NSTimeInterval)seconds;
- (id)dateByAddingTimeInterval:(NSTimeInterval)ti;
- (NSDate *)earlierDate:(NSDate *)other;
- (NSDate *)laterDate:(NSDate *)other;
- (NSComparisonResult)compare:(NSDate *)other;
- (BOOL)isEqualToDate:(NSDate *)other;
@property (readonly, copy) NSString *description;
- (NSString *)descriptionWithLocale:(nullable id)locale;

@end

@interface NSDate (NSDateCreation)

+ (instancetype)date;
@property (class, readonly, copy) NSDate *now;
+ (instancetype)dateWithTimeIntervalSinceNow:(NSTimeInterval)ti;

+ (instancetype)dateWithTimeIntervalSinceReferenceDate:(NSTimeInterval)ti;
+ (instancetype)dateWithTimeIntervalSince1970:(NSTimeInterval)ti;
+ (instancetype)dateWithTimeInterval:(NSTimeInterval)ti sinceDate:(NSDate *)date;
@property (class, readonly, copy) NSDate *distantFuture;
@property (class, readonly, copy) NSDate *distantPast;
- (instancetype)init;
- (instancetype)initWithTimeIntervalSinceNow:(NSTimeInterval)ti;
- (instancetype)initWithTimeIntervalSinceReferenceDate:(NSTimeInterval)ti;
- (instancetype)initWithTimeIntervalSince1970:(NSTimeInterval)ti;
- (instancetype)initWithTimeInterval:(NSTimeInterval)ti sinceDate:(NSDate *)other;

@end

@class NSCalendarDate, NSTimeZone;
@interface NSDate (NSDateDeprecatedStrings)
+ (instancetype)dateWithString:(NSString *)description;
- (nullable instancetype)initWithString:(NSString *)description;
+ (nullable instancetype)dateWithNaturalLanguageString:(NSString *)string;
+ (nullable instancetype)dateWithNaturalLanguageString:(NSString *)string locale:(nullable id)locale;
- (NSCalendarDate *)dateWithCalendarFormat:(nullable NSString *)format timeZone:(nullable NSTimeZone *)aTimeZone;
- (nullable NSString *)descriptionWithCalendarFormat:(nullable NSString *)format timeZone:(nullable NSTimeZone *)aTimeZone locale:(nullable id)locale;
@end

NS_ASSUME_NONNULL_END
