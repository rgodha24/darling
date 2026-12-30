#import <Foundation/NSObject.h>
#import <Foundation/NSRange.h>
#import <Foundation/NSTextCheckingResult.h>

#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
@class NSTextCheckingResult;

@class NSSpellServer, NSArray, NSDictionary, NSOrthography;

FOUNDATION_EXPORT NSString *const NSGrammarRange;
FOUNDATION_EXPORT NSString *const NSGrammarUserDescription;
FOUNDATION_EXPORT NSString *const NSGrammarCorrections;

@protocol NSSpellServerDelegate
//@optional

- (NSRange) spellServer: (nonnull NSSpellServer *) sender
        checkGrammarInString: (nonnull NSString *) string
                    language: (nullable NSString *) language
                     details: (NSArray **) outDetails;

- (nullable NSArray<NSTextCheckingResult *> *) spellServer: (nonnull NSSpellServer *) sender
              checkString: (nonnull NSString *) stringToCheck
                   offset: (NSUInteger) offset
                    types: (NSTextCheckingTypes) checkingTypes
                  options: (nullable NSDictionary<NSString *, id> *) options
              orthography: (nullable NSOrthography *) orthography
                wordCount: (NSInteger *) wordCount;

- (void) spellServer: (nonnull NSSpellServer *) sender
        didForgetWord: (nonnull NSString *) word
           inLanguage: (nonnull NSString *) language;

- (void) spellServer: (nonnull NSSpellServer *) sender
        didLearnWord: (nonnull NSString *) word
          inLanguage: (nonnull NSString *) language;

- (NSRange) spellServer: (nonnull NSSpellServer *) sender
        findMisspelledWordInString: (nonnull NSString *) stringToCheck
                          language: (nonnull NSString *) language
                         wordCount: (NSInteger *) wordCount
                         countOnly: (BOOL) countOnly;

- (nullable NSArray<NSString *> *) spellServer: (nonnull NSSpellServer *) sender
        suggestCompletionsForPartialWordRange: (NSRange) range
                                     inString: (nonnull NSString *) string
                                     language: (nonnull NSString *) language;

- (nullable NSArray<NSString *> *) spellServer: (nonnull NSSpellServer *) sender
        suggestGuessesForWord: (nonnull NSString *) word
                   inLanguage: (nonnull NSString *) language;

@end

@interface NSSpellServer : NSObject {
}

@property (nonatomic, assign, nullable) id<NSSpellServerDelegate> delegate;

- (BOOL) isWordInUserDictionaries: (nonnull NSString *) word
                    caseSensitive: (BOOL) caseSensitive;

- (BOOL) registerLanguage: (nullable NSString *) language byVendor: (nullable NSString *) vendor;

- (void) run;


@end
