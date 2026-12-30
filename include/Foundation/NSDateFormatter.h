#import <Foundation/NSFormatter.h>
#import <CoreFoundation/CFDateFormatter.h>

NS_ASSUME_NONNULL_BEGIN

@class NSArray<ObjectType>, NSDate, NSLocale, NSString;

typedef NS_ENUM(NSUInteger, NSDateFormatterStyle) {
    NSDateFormatterNoStyle     = kCFDateFormatterNoStyle,
    NSDateFormatterShortStyle  = kCFDateFormatterShortStyle,
    NSDateFormatterMediumStyle = kCFDateFormatterMediumStyle,
    NSDateFormatterLongStyle   = kCFDateFormatterLongStyle,
    NSDateFormatterFullStyle   = kCFDateFormatterFullStyle
};

typedef NS_ENUM(NSUInteger, NSDateFormatterBehavior) {
    NSDateFormatterBehaviorDefault = 0,
    NSDateFormatterBehavior10_0    = 1000,
    NSDateFormatterBehavior10_4    = 1040,
};

@class NSLocale, NSDate, NSCalendar, NSTimeZone, NSError, NSArray<ObjectType>, NSMutableDictionary<KeyType, ObjectType>;

NS_SWIFT_SENDABLE
@interface NSDateFormatter : NSFormatter
{
    NSMutableDictionary *_attributes;
    struct __CFDateFormatter *_formatter;
}

+ (NSString *)localizedStringFromDate:(NSDate *)date dateStyle:(NSDateFormatterStyle)dstyle timeStyle:(NSDateFormatterStyle)tstyle;
+ (nullable NSString *)dateFormatFromTemplate:(NSString *)tmplate options:(NSUInteger)opts locale:(nullable NSLocale *)locale;
+ (NSDateFormatterBehavior)defaultFormatterBehavior;
+ (void)setDefaultFormatterBehavior:(NSDateFormatterBehavior)behavior;

- (id _Nonnull)init;
- (BOOL)getObjectValue:(out id _Nullable * _Nullable)obj forString:(NSString *)string range:(inout nullable NSRange *)rangep error:(out NSError **)error;
- (NSString *)stringFromDate:(NSDate *)date;
- (nullable NSDate *)dateFromString:(NSString *)string;
@property NSDateFormatterStyle dateStyle;
@property NSDateFormatterStyle timeStyle;
@property (null_resettable, retain) NSLocale *locale;
@property NSFormattingContext formattingContext;
@property BOOL generatesCalendarDates;
@property NSDateFormatterBehavior formatterBehavior;

// Set and get all CFDate formatter property keys except kCFDateFormatterCalendarName
@property (null_resettable, copy) NSString *dateFormat;
- (void)setLocalizedDateFormatFromTemplate:(NSString *)dateFormatTemplate;
@property (null_resettable, retain) NSTimeZone *timeZone;
@property (null_resettable, retain) NSCalendar *calendar;
@property (getter=isLenient) BOOL lenient;
@property (nullable, copy) NSDate *twoDigitStartDate;
@property (nullable, copy) NSDate *defaultDate;
@property (null_resettable, copy) NSArray<NSString *> *eraSymbols;
@property (null_resettable, copy) NSArray<NSString *> *monthSymbols;
@property (null_resettable, copy) NSArray<NSString *> *shortMonthSymbols;
@property (null_resettable, copy) NSArray<NSString *> *weekdaySymbols;
@property (null_resettable, copy) NSArray<NSString *> *shortWeekdaySymbols;
@property (null_resettable, copy) NSString *AMSymbol;
@property (null_resettable, copy) NSString *PMSymbol;
@property (null_resettable, copy) NSArray<NSString *> *longEraSymbols;
@property (null_resettable, copy) NSArray<NSString *> *veryShortMonthSymbols;
@property (null_resettable, copy) NSArray<NSString *> *standaloneMonthSymbols;
@property (null_resettable, copy) NSArray<NSString *> *shortStandaloneMonthSymbols;
@property (null_resettable, copy) NSArray<NSString *> *veryShortStandaloneMonthSymbols;
@property (null_resettable, copy) NSArray<NSString *> *veryShortWeekdaySymbols;
@property (null_resettable, copy) NSArray<NSString *> *standaloneWeekdaySymbols;
@property (null_resettable, copy) NSArray<NSString *> *shortStandaloneWeekdaySymbols;
@property (null_resettable, copy) NSArray<NSString *> *veryShortStandaloneWeekdaySymbols;
@property (null_resettable, copy) NSArray<NSString *> *quarterSymbols;
@property (null_resettable, copy) NSArray<NSString *> *shortQuarterSymbols;
@property (null_resettable, copy) NSArray<NSString *> *standaloneQuarterSymbols;
@property (null_resettable, copy) NSArray<NSString *> *shortStandaloneQuarterSymbols;
@property (nullable, copy) NSDate *gregorianStartDate;
@property BOOL doesRelativeDateFormatting;

@end

@interface NSDateFormatter (NSDateFormatterDeprecated)
- (instancetype)initWithDateFormat:(NSString *)format allowNaturalLanguage:(BOOL)flag;
- (BOOL)allowsNaturalLanguage;
@end

NS_ASSUME_NONNULL_END
