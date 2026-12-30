#import <Foundation/NSObject.h>
#import <Foundation/NSRange.h>

#import <Foundation/NSAttributedString.h>
NS_ASSUME_NONNULL_BEGIN

@class NSAttributedString, NSDictionary<KeyType, ObjectType>, NSString;

@class NSString;
@class NSAttributedString;
@class NSDictionary<KeyType, ObjectType>;

typedef NS_ENUM(NSInteger, NSFormattingContext) {
    NSFormattingContextUnknown = 0,
    NSFormattingContextDynamic,
    NSFormattingContextStandalone,
    NSFormattingContextListItem,
    NSFormattingContextBeginningOfSentence,
    NSFormattingContextMiddleOfSentence,
};

typedef NS_ENUM(NSInteger, NSFormattingUnitStyle) {
    NSFormattingUnitStyleShort = 1,
    NSFormattingUnitStyleMedium,
    NSFormattingUnitStyleLong,
};

@interface NSFormatter : NSObject <NSCopying, NSCoding>

- (nullable NSString *)stringForObjectValue:(nullable id)obj;
- (nullable NSAttributedString *)attributedStringForObjectValue:(id)obj withDefaultAttributes:(nullable NSDictionary<NSAttributedStringKey, id> *)attrs;
- (nullable NSString *)editingStringForObjectValue:(id)obj;
- (BOOL)getObjectValue:(out id _Nullable * _Nullable)obj forString:(NSString *)string errorDescription:(out NSString * _Nullable * _Nullable)error;
- (BOOL)isPartialStringValid:(NSString *)partialString newEditingString:(NSString * _Nullable * _Nullable)newString errorDescription:(NSString * _Nullable * _Nullable)error;
- (BOOL)isPartialStringValid:(NSString **)partialStringPtr proposedSelectedRange:(nullable NSRangePointer)proposedSelRangePtr originalString:(NSString *)origString originalSelectedRange:(NSRange)origSelRange errorDescription:(NSString * _Nullable * _Nullable)error;

@end

NS_ASSUME_NONNULL_END
