#import <Foundation/NSObject.h>

@class NSString, NSCharacterSet, NSDictionary<KeyType, ObjectType>;

NS_ASSUME_NONNULL_BEGIN

@interface NSScanner : NSObject <NSCopying>

@property (readonly, copy) NSString *string;
@property NSUInteger scanLocation;
@property (nullable, copy) NSCharacterSet *charactersToBeSkipped;
@property BOOL caseSensitive;
@property (nullable, retain) id locale;

- (instancetype)initWithString:(NSString *)string;

@end

NS_ASSUME_NONNULL_END

@interface NSScanner (NSExtendedScanner)

+ (id)scannerWithString:(NSString *)string;
+ (nonnull id)localizedScannerWithString:(nonnull NSString *)string;
- (BOOL)scanInt:(int *)value;
- (BOOL)scanInteger:(NSInteger *)value;
- (BOOL)scanHexLongLong:(unsigned long long *)result;
- (BOOL)scanHexFloat:(float *)result;
- (BOOL)scanHexDouble:(double *)result;
- (BOOL)scanHexInt:(unsigned *)value;
- (BOOL)scanLongLong:(long long *)value;
- (BOOL)scanUnsignedLongLong:(unsigned long long *)result;
- (BOOL)scanFloat:(float *)value;
- (BOOL)scanDouble:(double *)value;
- (BOOL)scanString:(nonnull NSString *)string intoString:(NSString **)value;
- (BOOL)scanCharactersFromSet:(nonnull NSCharacterSet *)set intoString:(NSString **)value;
- (BOOL)scanUpToString:(nonnull NSString *)string intoString:(NSString **)value;
- (BOOL)scanUpToCharactersFromSet:(nonnull NSCharacterSet *)set intoString:(NSString **)value;
@property (getter=isAtEnd, readonly) BOOL atEnd;

@end
