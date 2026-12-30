#import <Foundation/NSObject.h>
#import <Foundation/NSNotification.h>
#import <Foundation/NSRange.h>
#import <Foundation/NSDate.h>
#import <CoreFoundation/CFCalendar.h>

#import <Foundation/NSArray.h>

NS_ASSUME_NONNULL_BEGIN

@class NSArray<ObjectType>, NSDate, NSString;

@class NSDateComponents, NSLocale, NSTimeZone, NSString;

typedef NS_OPTIONS(NSUInteger, NSCalendarUnit) {
    NSCalendarUnitEra               = kCFCalendarUnitEra,
    NSCalendarUnitYear              = kCFCalendarUnitYear,
    NSCalendarUnitMonth             = kCFCalendarUnitMonth,
    NSCalendarUnitDay               = kCFCalendarUnitDay,
    NSCalendarUnitHour              = kCFCalendarUnitHour,
    NSCalendarUnitMinute            = kCFCalendarUnitMinute,
    NSCalendarUnitSecond            = kCFCalendarUnitSecond,
    NSCalendarUnitWeekday           = kCFCalendarUnitWeekday,
    NSCalendarUnitWeekdayOrdinal    = kCFCalendarUnitWeekdayOrdinal,
    NSCalendarUnitQuarter           = kCFCalendarUnitQuarter,
    NSCalendarUnitWeekOfMonth       = kCFCalendarUnitWeekOfMonth,
    NSCalendarUnitWeekOfYear        = kCFCalendarUnitWeekOfYear,
    NSCalendarUnitYearForWeekOfYear = kCFCalendarUnitYearForWeekOfYear,
    NSCalendarUnitNanosecond        = (1 << 15),
    NSCalendarUnitCalendar          = (1 << 20),
    NSCalendarUnitTimeZone          = (1 << 21),

    // Legacy spellings, kept for existing Objective-C callers. NS_SWIFT_UNAVAILABLE takes them out of
    // the Clang importer's common-prefix computation: without it the longest prefix shared by every
    // enumerator is just "NS", and the modern names above import into Swift as .calendarUnitEra,
    // .calendarUnitYear, ... instead of macOS's .era, .year, ...
    NSEraCalendarUnit NS_SWIFT_UNAVAILABLE("Use NSCalendarUnitEra")                             = NSCalendarUnitEra,
    NSYearCalendarUnit NS_SWIFT_UNAVAILABLE("Use NSCalendarUnitYear")                           = NSCalendarUnitYear,
    NSMonthCalendarUnit NS_SWIFT_UNAVAILABLE("Use NSCalendarUnitMonth")                         = NSCalendarUnitMonth,
    NSDayCalendarUnit NS_SWIFT_UNAVAILABLE("Use NSCalendarUnitDay")                             = NSCalendarUnitDay,
    NSHourCalendarUnit NS_SWIFT_UNAVAILABLE("Use NSCalendarUnitHour")                           = NSCalendarUnitHour,
    NSMinuteCalendarUnit NS_SWIFT_UNAVAILABLE("Use NSCalendarUnitMinute")                       = NSCalendarUnitMinute,
    NSSecondCalendarUnit NS_SWIFT_UNAVAILABLE("Use NSCalendarUnitSecond")                       = NSCalendarUnitSecond,
    NSWeekCalendarUnit NS_SWIFT_UNAVAILABLE("Use NSCalendarUnitWeekOfYear")                     = kCFCalendarUnitWeek,
    NSWeekdayCalendarUnit NS_SWIFT_UNAVAILABLE("Use NSCalendarUnitWeekday")                     = NSCalendarUnitWeekday,
    NSWeekdayOrdinalCalendarUnit NS_SWIFT_UNAVAILABLE("Use NSCalendarUnitWeekdayOrdinal")       = NSCalendarUnitWeekdayOrdinal,
    NSQuarterCalendarUnit NS_SWIFT_UNAVAILABLE("Use NSCalendarUnitQuarter")                     = NSCalendarUnitQuarter,
    NSWeekOfMonthCalendarUnit NS_SWIFT_UNAVAILABLE("Use NSCalendarUnitWeekOfMonth")             = NSCalendarUnitWeekOfMonth,
    NSWeekOfYearCalendarUnit NS_SWIFT_UNAVAILABLE("Use NSCalendarUnitWeekOfYear")               = NSCalendarUnitWeekOfYear,
    NSYearForWeekOfYearCalendarUnit NS_SWIFT_UNAVAILABLE("Use NSCalendarUnitYearForWeekOfYear") = NSCalendarUnitYearForWeekOfYear,
    NSCalendarCalendarUnit NS_SWIFT_UNAVAILABLE("Use NSCalendarUnitCalendar")                   = NSCalendarUnitCalendar,
    NSTimeZoneCalendarUnit NS_SWIFT_UNAVAILABLE("Use NSCalendarUnitTimeZone")                   = NSCalendarUnitTimeZone,
};

enum {
    NSWrapCalendarComponents = kCFCalendarComponentsWrap,
};

typedef NS_OPTIONS(NSUInteger, NSCalendarOptions) {
    NSCalendarWrapComponents = kCFCalendarComponentsWrap,

    NSCalendarMatchStrictly   = (1ULL << 1),
    NSCalendarSearchBackwards = (1ULL << 2),

    NSCalendarMatchPreviousTimePreservingSmallerUnits = (1ULL << 8),
    NSCalendarMatchNextTimePreservingSmallerUnits     = (1ULL << 9),
    NSCalendarMatchNextTime                           = (1ULL << 10),

    NSCalendarMatchFirst = (1ULL << 12),
    NSCalendarMatchLast  = (1ULL << 13),
};

enum {
    NSDateComponentUndefined = NSIntegerMax,
    NSUndefinedDateComponent __attribute__((deprecated("use NSDateComponentUndefined"))) = NSDateComponentUndefined
};

typedef NSString *NSCalendarIdentifier NS_TYPED_EXTENSIBLE_ENUM;

FOUNDATION_EXPORT NSNotificationName const NSCalendarDayChangedNotification;

FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierGregorian;
FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierISO8601;
FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierBuddhist;
FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierChinese;
FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierCoptic;
FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierEthiopicAmeteAlem;
FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierEthiopicAmeteMihret;
FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierHebrew;
FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierIndian;
FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierIslamic;
FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierIslamicCivil;
FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierIslamicTabular;
FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierIslamicUmmAlQura;
FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierBangla;
FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierDangi;
FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierGujarati;
FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierKannada;
FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierMalayalam;
FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierMarathi;
FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierOdia;
FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierTamil;
FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierTelugu;
FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierVietnamese;
FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierVikram;
FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierJapanese;
FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierPersian;
FOUNDATION_EXPORT const NSCalendarIdentifier NSCalendarIdentifierRepublicOfChina;

@interface NSCalendar : NSObject <NSCopying, NSSecureCoding>

@property (class, readonly, strong) NSCalendar *currentCalendar;
@property (class, readonly, strong) NSCalendar *autoupdatingCurrentCalendar;
// Documented as optional (nil for an unknown identifier); not marked nullable because this header has no nullability annotations at all.
+ (nullable NSCalendar *)calendarWithIdentifier:(NSCalendarIdentifier)calendarIdentifierConstant API_AVAILABLE(macos(10.9), ios(8.0), watchos(2.0), tvos(9.0));

- (nullable id)initWithCalendarIdentifier:(NSCalendarIdentifier)ident;
@property (readonly, copy) NSCalendarIdentifier calendarIdentifier;
@property (nullable, copy) NSLocale *locale;
@property (copy) NSTimeZone *timeZone;
@property NSUInteger firstWeekday;
@property NSUInteger minimumDaysInFirstWeek;
- (NSRange)minimumRangeOfUnit:(NSCalendarUnit)unit;
- (NSRange)maximumRangeOfUnit:(NSCalendarUnit)unit;
- (NSRange)rangeOfUnit:(NSCalendarUnit)smaller inUnit:(NSCalendarUnit)larger forDate:(NSDate *)date;
- (NSUInteger)ordinalityOfUnit:(NSCalendarUnit)smaller inUnit:(NSCalendarUnit)larger forDate:(NSDate *)date;
- (BOOL)rangeOfUnit:(NSCalendarUnit)unit startDate:(NSDate ** _Nullable)datep interval:(nullable NSTimeInterval *)tip forDate:(NSDate *)date;
- (nullable NSDate *)dateFromComponents:(NSDateComponents *)comps;
- (NSDateComponents *)components:(NSCalendarUnit)unitFlags fromDate:(NSDate *)date;
- (NSInteger)component:(NSCalendarUnit)unit fromDate:(NSDate *)date;
- (nullable NSDate *)dateByAddingComponents:(NSDateComponents *)comps toDate:(NSDate *)date options:(NSCalendarOptions)opts;
- (nullable NSDate *)dateByAddingUnit:(NSCalendarUnit)unit value:(NSInteger)value toDate:(NSDate *)date options:(NSCalendarOptions)options;
- (NSDateComponents *)components:(NSCalendarUnit)unitFlags fromDate:(NSDate *)startingDate toDate:(NSDate *)resultDate options:(NSCalendarOptions)opts;
// Documented as optional (nil for values that make no date); not marked nullable, see +calendarWithIdentifier:.
- (nullable NSDate *)dateWithEra:(NSInteger)era year:(NSInteger)year month:(NSInteger)month day:(NSInteger)day hour:(NSInteger)hour minute:(NSInteger)minute second:(NSInteger)second nanosecond:(NSInteger)nanosecond API_AVAILABLE(macos(10.9), ios(8.0), watchos(2.0), tvos(9.0));

@property (readonly, copy) NSArray<NSString *> *eraSymbols;
@property (readonly, copy) NSArray<NSString *> *longEraSymbols;
@property (readonly, copy) NSArray<NSString *> *monthSymbols;
@property (readonly, copy) NSArray<NSString *> *shortMonthSymbols;
@property (readonly, copy) NSArray<NSString *> *veryShortMonthSymbols;
@property (readonly, copy) NSArray<NSString *> *standaloneMonthSymbols;
@property (readonly, copy) NSArray<NSString *> *shortStandaloneMonthSymbols;
@property (readonly, copy) NSArray<NSString *> *veryShortStandaloneMonthSymbols;
@property (readonly, copy) NSArray<NSString *> *weekdaySymbols;
@property (readonly, copy) NSArray<NSString *> *shortWeekdaySymbols;
@property (readonly, copy) NSArray<NSString *> *veryShortWeekdaySymbols;
@property (readonly, copy) NSArray<NSString *> *standaloneWeekdaySymbols;
@property (readonly, copy) NSArray<NSString *> *shortStandaloneWeekdaySymbols;
@property (readonly, copy) NSArray<NSString *> *veryShortStandaloneWeekdaySymbols;
@property (readonly, copy) NSArray<NSString *> *quarterSymbols;
@property (readonly, copy) NSArray<NSString *> *shortQuarterSymbols;
@property (readonly, copy) NSArray<NSString *> *standaloneQuarterSymbols;
@property (readonly, copy) NSArray<NSString *> *shortStandaloneQuarterSymbols;
@property (readonly, copy) NSString *AMSymbol;
@property (readonly, copy) NSString *PMSymbol;
- (void)getEra:(nullable NSInteger *)eraValuePointer year:(nullable NSInteger *)yearValuePointer month:(nullable NSInteger *)monthValuePointer day:(nullable NSInteger *)dayValuePointer fromDate:(NSDate *)date;
- (void)getEra:(nullable NSInteger *)eraValuePointer yearForWeekOfYear:(nullable NSInteger *)yearValuePointer weekOfYear:(nullable NSInteger *)weekValuePointer weekday:(nullable NSInteger *)weekdayValuePointer fromDate:(NSDate *)date;
- (void)getHour:(nullable NSInteger *)hourValuePointer minute:(nullable NSInteger *)minuteValuePointer second:(nullable NSInteger *)secondValuePointer nanosecond:(nullable NSInteger *)nanosecondValuePointer fromDate:(NSDate *)date;
- (nullable NSDate *)dateWithEra:(NSInteger)eraValue yearForWeekOfYear:(NSInteger)yearValue weekOfYear:(NSInteger)weekValue weekday:(NSInteger)weekdayValue hour:(NSInteger)hourValue minute:(NSInteger)minuteValue second:(NSInteger)secondValue nanosecond:(NSInteger)nanosecondValue;
- (NSDate *)startOfDayForDate:(NSDate *)date;
- (NSDateComponents *)componentsInTimeZone:(NSTimeZone *)timezone fromDate:(NSDate *)date;
- (NSComparisonResult)compareDate:(NSDate *)date1 toDate:(NSDate *)date2 toUnitGranularity:(NSCalendarUnit)unit;
- (BOOL)isDate:(NSDate *)date1 equalToDate:(NSDate *)date2 toUnitGranularity:(NSCalendarUnit)unit;
- (BOOL)isDate:(NSDate *)date1 inSameDayAsDate:(NSDate *)date2;
- (BOOL)isDateInToday:(NSDate *)date;
- (BOOL)isDateInYesterday:(NSDate *)date;
- (BOOL)isDateInTomorrow:(NSDate *)date;
- (BOOL)isDateInWeekend:(NSDate *)date;
- (BOOL)rangeOfWeekendStartDate:(NSDate ** _Nullable)datep interval:(nullable NSTimeInterval *)tip containingDate:(NSDate *)date;
- (BOOL)nextWeekendStartDate:(NSDate ** _Nullable)datep interval:(nullable NSTimeInterval *)tip options:(NSCalendarOptions)options afterDate:(NSDate *)date;
- (NSDateComponents *)components:(NSCalendarUnit)unitFlags fromDateComponents:(NSDateComponents *)startingDateComp toDateComponents:(NSDateComponents *)resultDateComp options:(NSCalendarOptions)options;
#if __BLOCKS__
- (void)enumerateDatesStartingAfterDate:(NSDate *)start matchingComponents:(NSDateComponents *)comps options:(NSCalendarOptions)opts usingBlock:(void (^)(NSDate *date, BOOL exactMatch, BOOL *stop))block;
#endif /* __BLOCKS__ */
- (nullable NSDate *)nextDateAfterDate:(NSDate *)date matchingComponents:(NSDateComponents *)comps options:(NSCalendarOptions)options;
- (nullable NSDate *)nextDateAfterDate:(NSDate *)date matchingUnit:(NSCalendarUnit)unit value:(NSInteger)value options:(NSCalendarOptions)options;
- (nullable NSDate *)nextDateAfterDate:(NSDate *)date matchingHour:(NSInteger)hourValue minute:(NSInteger)minuteValue second:(NSInteger)secondValue options:(NSCalendarOptions)options;
- (nullable NSDate *)dateBySettingUnit:(NSCalendarUnit)unit value:(NSInteger)v ofDate:(NSDate *)date options:(NSCalendarOptions)opts;
- (nullable NSDate *)dateBySettingHour:(NSInteger)h minute:(NSInteger)m second:(NSInteger)s ofDate:(NSDate *)date options:(NSCalendarOptions)opts;
- (BOOL)date:(NSDate *)date matchesComponents:(NSDateComponents *)components;

@end

@interface NSDateComponents : NSObject <NSCopying, NSSecureCoding>

@property (nullable, copy) NSCalendar *calendar;
@property (nullable, copy) NSTimeZone *timeZone;
@property NSInteger era;
@property NSInteger year;
@property NSInteger month;
@property NSInteger day;
@property NSInteger hour;
@property NSInteger minute;
@property NSInteger second;
@property NSInteger nanosecond;
- (NSInteger)week;
@property NSInteger weekday;
@property NSInteger weekdayOrdinal;
- (NSInteger)valueForComponent:(NSCalendarUnit)unit;
- (void)setValue:(NSInteger)value forComponent:(NSCalendarUnit)unit;
@property NSInteger quarter;
@property NSInteger weekOfMonth;
@property NSInteger weekOfYear;
@property NSInteger yearForWeekOfYear;
@property (getter=isLeapMonth) BOOL leapMonth;
- (void)setWeek:(NSInteger)week;
@property (nullable, readonly, copy) NSDate *date;

@end

@interface NSDateComponents (NSDateComponentsDocumented)

@property (readonly, getter=isValidDate) BOOL validDate;
- (BOOL) isValidDateInCalendar:(NSCalendar *)calendar;
@property NSInteger dayOfYear;
@property (getter=isRepeatedDay) BOOL repeatedDay;

@end

NS_ASSUME_NONNULL_END
