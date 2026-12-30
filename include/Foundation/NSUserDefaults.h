#import <Foundation/NSObject.h>
#import <Foundation/NSNotification.h>
#if !DARLING_NO_LIBDISPATCH
#import <dispatch/dispatch.h>
#endif

NS_ASSUME_NONNULL_BEGIN

@class NSArray<ObjectType>, NSData, NSDictionary<KeyType, ObjectType>, NSString, NSURL;

@class NSArray<ObjectType>, NSData, NSDictionary<KeyType, ObjectType>, NSMutableDictionary<KeyType, ObjectType>, NSString, NSURL;

FOUNDATION_EXPORT NSString * const NSGlobalDomain;
FOUNDATION_EXPORT NSString * const NSArgumentDomain;
FOUNDATION_EXPORT NSString * const NSRegistrationDomain;
FOUNDATION_EXPORT NSNotificationName const NSUserDefaultsDidChangeNotification;

// The keys of the locale dictionaries of the early releases of Mac OS X (formats, names of months and days, separators,
// currency formats). Each constant is a string equal to its own name.
FOUNDATION_EXPORT NSString * const NSTimeDateFormatString;
FOUNDATION_EXPORT NSString * const NSShortTimeDateFormatString;
FOUNDATION_EXPORT NSString * const NSTimeFormatString;
FOUNDATION_EXPORT NSString * const NSDateFormatString;
FOUNDATION_EXPORT NSString * const NSShortDateFormatString;
FOUNDATION_EXPORT NSString * const NSMonthNameArray;
FOUNDATION_EXPORT NSString * const NSShortMonthNameArray;
FOUNDATION_EXPORT NSString * const NSWeekDayNameArray;
FOUNDATION_EXPORT NSString * const NSShortWeekDayNameArray;
FOUNDATION_EXPORT NSString * const NSAMPMDesignation;
FOUNDATION_EXPORT NSString * const NSDecimalSeparator;
FOUNDATION_EXPORT NSString * const NSThousandsSeparator;
FOUNDATION_EXPORT NSString * const NSDecimalDigits;
FOUNDATION_EXPORT NSString * const NSCurrencySymbol;
FOUNDATION_EXPORT NSString * const NSEarlierTimeDesignations;
FOUNDATION_EXPORT NSString * const NSLaterTimeDesignations;
FOUNDATION_EXPORT NSString * const NSThisDayDesignations;
FOUNDATION_EXPORT NSString * const NSNextDayDesignations;
FOUNDATION_EXPORT NSString * const NSNextNextDayDesignations;
FOUNDATION_EXPORT NSString * const NSPriorDayDesignations;
FOUNDATION_EXPORT NSString * const NSDateTimeOrdering;
FOUNDATION_EXPORT NSString * const NSInternationalCurrencyString;
FOUNDATION_EXPORT NSString * const NSNegativeCurrencyFormatString;
FOUNDATION_EXPORT NSString * const NSPositiveCurrencyFormatString;
FOUNDATION_EXPORT NSString * const NSYearMonthWeekDesignations;
FOUNDATION_EXPORT NSString * const NSHourNameDesignations;

// The type resides in CF

NS_SWIFT_SENDABLE
@interface NSUserDefaults : NSObject
{
    NSString *_suiteName;
    NSMutableDictionary *_volatileDomains;

#if !DARLING_NO_LIBDISPATCH
    dispatch_source_t _synchronizeTimer;
#endif /* !DARLING_NO_LIBDISPATCH */
}

#undef PREFS_TYPE

@end

// The actual methods are defined in a category and
// implemented inside Foundation

@interface NSUserDefaults (NSUserDefaults)

@property (class, readonly, retain) NSUserDefaults * _Nonnull standardUserDefaults;
+ (void)resetStandardUserDefaults;

- (id)init;
- (nullable id)initWithSuiteName:(nullable NSString *)suiteName;
- (nullable id)initWithUser:(NSString *)username;

- (nullable id)objectForKey:(NSString *)key;
- (void)setObject:(nullable id)value forKey:(NSString *)key;
- (void)removeObjectForKey:(NSString *)key;
- (nullable NSString *)stringForKey:(NSString *)key;
- (nullable NSArray *)arrayForKey:(NSString *)key;
- (nullable NSDictionary<NSString *, id> *)dictionaryForKey:(NSString *)key;
- (nullable NSData *)dataForKey:(NSString *)key;
- (nullable NSArray<NSString *> *)stringArrayForKey:(NSString *)key;
- (NSInteger)integerForKey:(NSString *)key;
- (float)floatForKey:(NSString *)key;
- (double)doubleForKey:(NSString *)key;
- (BOOL)boolForKey:(NSString *)key;
- (nullable NSURL *)URLForKey:(NSString *)key;
- (void)setInteger:(NSInteger)value forKey:(NSString *)key;
- (void)setFloat:(float)value forKey:(NSString *)key;
- (void)setDouble:(double)value forKey:(NSString *)key;
- (void)setBool:(BOOL)value forKey:(NSString *)key;
- (void)setURL:(nullable NSURL *)URL forKey:(NSString *)key;
- (void)registerDefaults:(NSDictionary<NSString *, id> *)registrationDictionary;
- (void)addSuiteNamed:(NSString *)suiteName;
- (void)removeSuiteNamed:(NSString *)suiteName;
- (NSDictionary<NSString *, id> *)dictionaryRepresentation;
@property (readonly, copy) NSArray<NSString *> *volatileDomainNames;
- (NSDictionary<NSString *, id> *)volatileDomainForName:(NSString *)domainName;
- (void)setVolatileDomain:(NSDictionary<NSString *, id> *)domain forName:(NSString *)domainName;
- (void)removeVolatileDomainForName:(NSString *)domainName;
- (NSArray *)persistentDomainNames;
- (nullable NSDictionary<NSString *, id> *)persistentDomainForName:(NSString *)domainName;
- (void)setPersistentDomain:(NSDictionary<NSString *, id> *)domain forName:(NSString *)domainName;
- (void)removePersistentDomainForName:(NSString *)domainName;
- (BOOL)synchronize;
- (BOOL)objectIsForcedForKey:(NSString *)key;
- (BOOL)objectIsForcedForKey:(NSString *)key inDomain:(NSString *)domain;

@end

NS_ASSUME_NONNULL_END
