#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>

#import <Foundation/NSArray.h>

NS_ASSUME_NONNULL_BEGIN

@class NSArray<ObjectType>, NSOrthography, NSValue;

@class NSArray<ObjectType>, NSOrthography;

typedef NSString *NSLinguisticTagScheme NS_TYPED_EXTENSIBLE_ENUM;
FOUNDATION_EXPORT NSLinguisticTagScheme const NSLinguisticTagSchemeTokenType;
FOUNDATION_EXPORT NSLinguisticTagScheme const NSLinguisticTagSchemeLexicalClass;
FOUNDATION_EXPORT NSLinguisticTagScheme const NSLinguisticTagSchemeNameType;
FOUNDATION_EXPORT NSLinguisticTagScheme const NSLinguisticTagSchemeNameTypeOrLexicalClass;
FOUNDATION_EXPORT NSLinguisticTagScheme const NSLinguisticTagSchemeLemma;
FOUNDATION_EXPORT NSLinguisticTagScheme const NSLinguisticTagSchemeLanguage;
FOUNDATION_EXPORT NSLinguisticTagScheme const NSLinguisticTagSchemeScript;
typedef NSString *NSLinguisticTag NS_TYPED_EXTENSIBLE_ENUM;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagWord;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagPunctuation;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagWhitespace;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagOther;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagNoun;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagVerb;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagAdjective;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagAdverb;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagPronoun;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagDeterminer;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagParticle;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagPreposition;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagNumber;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagConjunction;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagInterjection;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagClassifier;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagIdiom;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagOtherWord;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagSentenceTerminator;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagOpenQuote;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagCloseQuote;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagOpenParenthesis;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagCloseParenthesis;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagWordJoiner;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagDash;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagOtherPunctuation;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagParagraphBreak;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagOtherWhitespace;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagPersonalName;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagPlaceName;
FOUNDATION_EXPORT NSLinguisticTag const NSLinguisticTagOrganizationName;

typedef NS_OPTIONS(NSUInteger, NSLinguisticTaggerOptions) {
    NSLinguisticTaggerOmitWords       = 1 << 0,
    NSLinguisticTaggerOmitPunctuation = 1 << 1,
    NSLinguisticTaggerOmitWhitespace  = 1 << 2,
    NSLinguisticTaggerOmitOther       = 1 << 3,
    NSLinguisticTaggerJoinNames       = 1 << 4
};

typedef NS_ENUM(NSInteger, NSLinguisticTaggerUnit) {
    NSLinguisticTaggerUnitWord,
    NSLinguisticTaggerUnitSentence,
    NSLinguisticTaggerUnitParagraph,
    NSLinguisticTaggerUnitDocument
};

@interface NSLinguisticTagger : NSObject {
@private
    NSArray *_tagSchemes;
    NSUInteger _options;
    NSString *_string;
    NSOrthography *_orthography;
}

+ (NSArray<NSLinguisticTagScheme> *)availableTagSchemesForLanguage:(NSString *)language;
- (id)initWithTagSchemes:(NSArray<NSLinguisticTagScheme> *)tagSchemes options:(NSUInteger)opts;
@property (nonatomic, readonly, copy) NSArray<NSLinguisticTagScheme> *tagSchemes;
@property (nonatomic, copy, nullable) NSString *string;
- (void)setOrthography:(nullable NSOrthography *)orthography range:(NSRange)range;
- (nullable NSOrthography *)orthographyAtIndex:(NSUInteger)charIndex effectiveRange:(nullable NSRangePointer)effectiveRange;
- (void)stringEditedInRange:(NSRange)newRange changeInLength:(NSInteger)delta;
#if NS_BLOCKS_AVAILABLE
#if __BLOCKS__
- (void)enumerateTagsInRange:(NSRange)range scheme:(NSLinguisticTagScheme)tagScheme options:(NSLinguisticTaggerOptions)opts usingBlock:(void (^)(NSString *tag, NSRange tokenRange, NSRange sentenceRange, BOOL *stop))block;
#endif /* __BLOCKS__ */
#endif
- (NSRange)sentenceRangeForRange:(NSRange)range;
- (nullable NSLinguisticTag)tagAtIndex:(NSUInteger)charIndex scheme:(NSLinguisticTagScheme)tagScheme tokenRange:(nullable NSRangePointer)tokenRange sentenceRange:(nullable NSRangePointer)sentenceRange;
- (NSArray<NSString *> *)tagsInRange:(NSRange)range scheme:(NSString *)tagScheme options:(NSLinguisticTaggerOptions)opts tokenRanges:(NSArray<NSValue *> * _Nullable * _Nullable)tokenRanges;
- (nullable NSArray<NSString *> *)possibleTagsAtIndex:(NSUInteger)charIndex scheme:(NSString *)tagScheme tokenRange:(nullable NSRangePointer)tokenRange sentenceRange:(nullable NSRangePointer)sentenceRange scores:(NSArray<NSValue *> * _Nullable * _Nullable)scores;
@property (readonly, nullable, copy) NSString *dominantLanguage;
+ (nullable NSString *)dominantLanguageForString:(NSString *)string;
+ (NSArray<NSLinguisticTagScheme> *)availableTagSchemesForUnit:(NSLinguisticTaggerUnit)unit language:(NSString *)language;
- (NSRange)tokenRangeAtIndex:(NSUInteger)charIndex unit:(NSLinguisticTaggerUnit)unit;
#if __BLOCKS__
- (void)enumerateTagsInRange:(NSRange)range unit:(NSLinguisticTaggerUnit)unit scheme:(NSLinguisticTagScheme)scheme options:(NSLinguisticTaggerOptions)options usingBlock:(void (^)(NSString *tag, NSRange tokenRange, BOOL *stop))block;
#endif /* __BLOCKS__ */
- (nullable NSLinguisticTag)tagAtIndex:(NSUInteger)charIndex unit:(NSLinguisticTaggerUnit)unit scheme:(NSLinguisticTagScheme)scheme tokenRange:(nullable NSRangePointer)tokenRange;
- (NSArray<NSString *> *)tagsInRange:(NSRange)range unit:(NSLinguisticTaggerUnit)unit scheme:(NSLinguisticTagScheme)scheme options:(NSLinguisticTaggerOptions)options tokenRanges:(NSArray<NSValue *> * _Nullable * _Nullable)tokenRanges;
+ (nullable NSLinguisticTag)tagForString:(NSString *)string atIndex:(NSUInteger)charIndex unit:(NSLinguisticTaggerUnit)unit scheme:(NSLinguisticTagScheme)scheme orthography:(nullable NSOrthography *)orthography tokenRange:(nullable NSRangePointer)tokenRange;
+ (NSArray<NSString *> *)tagsForString:(NSString *)string range:(NSRange)range unit:(NSLinguisticTaggerUnit)unit scheme:(NSLinguisticTagScheme)scheme options:(NSLinguisticTaggerOptions)options orthography:(nullable NSOrthography *)orthography tokenRanges:(NSArray<NSValue *> * _Nullable * _Nullable)tokenRanges;
#if __BLOCKS__
+ (void)enumerateTagsForString:(NSString *)string range:(NSRange)range unit:(NSLinguisticTaggerUnit)unit scheme:(NSLinguisticTagScheme)scheme options:(NSLinguisticTaggerOptions)options orthography:(nullable NSOrthography *)orthography usingBlock:(void (^)(NSString *tag, NSRange tokenRange, BOOL *stop))block;
#endif /* __BLOCKS__ */

@end

@interface NSString (NSLinguisticAnalysis)

- (NSArray<NSString *> *)linguisticTagsInRange:(NSRange)range scheme:(NSLinguisticTagScheme)tagScheme options:(NSLinguisticTaggerOptions)opts orthography:(nullable NSOrthography *)orthography tokenRanges:(NSArray<NSValue *> * _Nullable * _Nullable)tokenRanges;
#if NS_BLOCKS_AVAILABLE
#if __BLOCKS__
- (void)enumerateLinguisticTagsInRange:(NSRange)range scheme:(NSLinguisticTagScheme)tagScheme options:(NSLinguisticTaggerOptions)opts orthography:(nullable NSOrthography *)orthography usingBlock:(void (^)(NSString *tag, NSRange tokenRange, NSRange sentenceRange, BOOL *stop))block;
#endif /* __BLOCKS__ */
#endif

@end

NS_ASSUME_NONNULL_END
