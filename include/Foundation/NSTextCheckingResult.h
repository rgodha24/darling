#import <Foundation/NSObject.h>
#import <Foundation/NSRange.h>
#import <Foundation/NSDate.h>

#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>

NS_ASSUME_NONNULL_BEGIN

typedef NSString *NSTextCheckingKey NS_TYPED_EXTENSIBLE_ENUM;

@class NSArray<ObjectType>, NSDictionary<KeyType, ObjectType>, NSString;

@class NSString, NSArray<ObjectType>, NSDictionary<KeyType, ObjectType>, NSDate, NSTimeZone, NSOrthography, NSURL, NSRegularExpression;

FOUNDATION_EXPORT NSTextCheckingKey const NSTextCheckingNameKey;
FOUNDATION_EXPORT NSTextCheckingKey const NSTextCheckingJobTitleKey;
FOUNDATION_EXPORT NSTextCheckingKey const NSTextCheckingOrganizationKey;
FOUNDATION_EXPORT NSTextCheckingKey const NSTextCheckingStreetKey;
FOUNDATION_EXPORT NSTextCheckingKey const NSTextCheckingCityKey;
FOUNDATION_EXPORT NSTextCheckingKey const NSTextCheckingStateKey;
FOUNDATION_EXPORT NSTextCheckingKey const NSTextCheckingZIPKey;
FOUNDATION_EXPORT NSTextCheckingKey const NSTextCheckingCountryKey;
FOUNDATION_EXPORT NSTextCheckingKey const NSTextCheckingPhoneKey;
FOUNDATION_EXPORT NSTextCheckingKey const NSTextCheckingAirlineKey;
FOUNDATION_EXPORT NSTextCheckingKey const NSTextCheckingFlightKey;

typedef NS_OPTIONS(uint64_t, NSTextCheckingType) {
    NSTextCheckingTypeOrthography        = 1ULL << 0,
    NSTextCheckingTypeSpelling           = 1ULL << 1,
    NSTextCheckingTypeGrammar            = 1ULL << 2,
    NSTextCheckingTypeDate               = 1ULL << 3,
    NSTextCheckingTypeAddress            = 1ULL << 4,
    NSTextCheckingTypeLink               = 1ULL << 5,
    NSTextCheckingTypeQuote              = 1ULL << 6,
    NSTextCheckingTypeDash               = 1ULL << 7,
    NSTextCheckingTypeReplacement        = 1ULL << 8,
    NSTextCheckingTypeCorrection         = 1ULL << 9,
    NSTextCheckingTypeRegularExpression  = 1ULL << 10,
    NSTextCheckingTypePhoneNumber        = 1ULL << 11,
    NSTextCheckingTypeTransitInformation = 1ULL << 12
};

typedef uint64_t NSTextCheckingTypes;
enum : NSTextCheckingTypes {
    NSTextCheckingAllSystemTypes = 0xffffffffULL,
    NSTextCheckingAllCustomTypes = 0xffffffffULL << 32,
    NSTextCheckingAllTypes       = (NSTextCheckingAllSystemTypes | NSTextCheckingAllCustomTypes)
};

NS_SWIFT_SENDABLE
@interface NSTextCheckingResult : NSObject <NSCopying, NSSecureCoding>

@property (readonly) NSTextCheckingType resultType;
@property (readonly) NSRange range;

@end

@interface NSTextCheckingResult (NSTextCheckingResultOptional)

@property (nullable, readonly) NSOrthography *orthography;
@property (nullable, readonly) NSArray<NSDictionary<NSString *, id> *> *grammarDetails;
@property (nullable, readonly) NSDate *date;
@property (nullable, readonly) NSTimeZone *timeZone;
@property (readonly) NSTimeInterval duration;
@property (nullable, readonly) NSDictionary<NSTextCheckingKey, NSString *> *components;
@property (nullable, readonly) NSURL *URL;
@property (nullable, readonly) NSString *replacementString;
@property (nullable, readonly) NSRegularExpression *regularExpression;
@property (nullable, readonly) NSString *phoneNumber;
@property (nullable, readonly) NSDictionary<NSTextCheckingKey, NSString *> *addressComponents;
@property (readonly) NSUInteger numberOfRanges;

- (NSRange)rangeAtIndex:(NSUInteger)idx;
- (NSRange)rangeWithName:(NSString *)name;
- (NSTextCheckingResult *)resultByAdjustingRangesWithOffset:(NSInteger)offset;

@end

@interface NSTextCheckingResult (NSTextCheckingResultCreation)

+ (NSTextCheckingResult *)orthographyCheckingResultWithRange:(NSRange)range orthography:(NSOrthography *)orthography;
+ (NSTextCheckingResult *)spellCheckingResultWithRange:(NSRange)range;
+ (NSTextCheckingResult *)grammarCheckingResultWithRange:(NSRange)range details:(NSArray<NSDictionary<NSString *, id> *> *)details;
+ (NSTextCheckingResult *)dateCheckingResultWithRange:(NSRange)range date:(NSDate *)date;
+ (NSTextCheckingResult *)dateCheckingResultWithRange:(NSRange)range date:(NSDate *)date timeZone:(NSTimeZone *)timeZone duration:(NSTimeInterval)duration;
+ (NSTextCheckingResult *)addressCheckingResultWithRange:(NSRange)range components:(NSDictionary<NSTextCheckingKey, NSString *> *)components;
+ (NSTextCheckingResult *)linkCheckingResultWithRange:(NSRange)range URL:(NSURL *)url;
+ (NSTextCheckingResult *)quoteCheckingResultWithRange:(NSRange)range replacementString:(NSString *)replacementString;
+ (NSTextCheckingResult *)dashCheckingResultWithRange:(NSRange)range replacementString:(NSString *)replacementString;
+ (NSTextCheckingResult *)replacementCheckingResultWithRange:(NSRange)range replacementString:(NSString *)replacementString;
+ (NSTextCheckingResult *)correctionCheckingResultWithRange:(NSRange)range replacementString:(NSString *)replacementString;
+ (NSTextCheckingResult *)regularExpressionCheckingResultWithRanges:(NSRangePointer)ranges count:(NSUInteger)count regularExpression:(NSRegularExpression *)regularExpression;
+ (NSTextCheckingResult *)phoneNumberCheckingResultWithRange:(NSRange)range phoneNumber:(NSString *)phoneNumber;
+ (NSTextCheckingResult *)transitInformationCheckingResultWithRange:(NSRange)range components:(NSDictionary<NSTextCheckingKey, NSString *> *)components;

@end

NS_ASSUME_NONNULL_END
