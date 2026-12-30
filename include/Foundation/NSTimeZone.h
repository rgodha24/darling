#import <Foundation/NSObject.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSNotification.h>

NS_ASSUME_NONNULL_BEGIN

@class NSArray<ObjectType>, NSData, NSDate, NSDictionary<KeyType, ObjectType>, NSLocale, NSString;

@class NSString, NSArray<ObjectType>, NSDictionary<KeyType, ObjectType>, NSDate, NSData, NSLocale;

typedef NS_ENUM(NSInteger, NSTimeZoneNameStyle) {
    NSTimeZoneNameStyleStandard,
    NSTimeZoneNameStyleShortStandard,
    NSTimeZoneNameStyleDaylightSaving,
    NSTimeZoneNameStyleShortDaylightSaving,
    NSTimeZoneNameStyleGeneric,
    NSTimeZoneNameStyleShortGeneric
};

FOUNDATION_EXPORT NSNotificationName const NSSystemTimeZoneDidChangeNotification;

NS_SWIFT_SENDABLE
@interface NSTimeZone : NSObject <NSCopying, NSSecureCoding>

@property (readonly, copy) NSString *name;
@property (readonly, copy) NSData *data;
- (NSInteger)secondsFromGMTForDate:(NSDate *)aDate;
- (nullable NSString *)abbreviationForDate:(NSDate *)aDate;
- (BOOL)isDaylightSavingTimeForDate:(NSDate *)aDate;
- (NSTimeInterval)daylightSavingTimeOffsetForDate:(NSDate *)aDate;
- (nullable NSDate *)nextDaylightSavingTimeTransitionAfterDate:(NSDate *)aDate;

@end

@interface NSTimeZone (NSTimeZoneDocumented)

@property (readonly, getter=isDaylightSavingTime) BOOL daylightSavingTime;

@end

@interface NSTimeZone (NSExtendedTimeZone)

@property (class, readonly, strong) NSTimeZone *systemTimeZone;
+ (void)resetSystemTimeZone;
@property (class, strong) NSTimeZone *defaultTimeZone;
+ (void)setDefaultTimeZone:(NSTimeZone *)aTimeZone;
@property (class, readonly, strong) NSTimeZone *localTimeZone;
@property (class, readonly, copy) NSArray<NSString *> *knownTimeZoneNames;
@property (class, copy) NSDictionary<NSString *, NSString *> *abbreviationDictionary;
+ (void)setAbbreviationDictionary:(NSDictionary *)dict;
@property (class, readonly, copy) NSString *timeZoneDataVersion;
@property (readonly) NSInteger secondsFromGMT;
@property (readonly, nullable, copy) NSString *abbreviation;
@property (readonly) BOOL isDaylightSavingTime;
@property (readonly) NSTimeInterval daylightSavingTimeOffset;
@property (readonly, nullable, strong) NSDate *nextDaylightSavingTimeTransition;
@property (readonly, copy) NSString *description;
- (BOOL)isEqualToTimeZone:(NSTimeZone *)aTimeZone;
- (nullable NSString *)localizedName:(NSTimeZoneNameStyle)style locale:(nullable NSLocale *)locale;

@end

@interface NSTimeZone (NSTimeZoneCreation)

+ (nullable instancetype)timeZoneWithName:(NSString *)tzName;
+ (nullable instancetype)timeZoneWithName:(NSString *)tzName data:(nullable NSData *)aData;
+ (instancetype)timeZoneForSecondsFromGMT:(NSInteger)seconds;
+ (nullable instancetype)timeZoneWithAbbreviation:(NSString *)abbreviation;
- (nullable instancetype)initWithName:(NSString *)tzName;
- (nullable instancetype)initWithName:(NSString *)tzName data:(nullable NSData *)aData;

@end

NS_ASSUME_NONNULL_END
