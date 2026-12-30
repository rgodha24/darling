/* Copyright (c) 2011 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
the Software, and to permit persons to whom the Software is furnished to do so,
subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/AppKitExport.h>
#import <AppKit/AppKitIvarLayout.h>
#import <Foundation/NSGeometry.h>
#import <Foundation/NSObject.h>
#import <Foundation/NSTextCheckingResult.h>

#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
@class NSTextCheckingResult;

@class NSView, NSMenu, NSViewController, NSPanel, NSMutableDictionary,
        NSMutableSet;

APPKIT_EXPORT NSNotificationName const NSSpellCheckerDidChangeAutomaticTextReplacementNotification;
APPKIT_EXPORT NSNotificationName const NSSpellCheckerDidChangeAutomaticTextCompletionNotification;
APPKIT_EXPORT NSNotificationName const NSSpellCheckerDidChangeAutomaticSpellingCorrectionNotification;
APPKIT_EXPORT NSNotificationName const NSSpellCheckerDidChangeAutomaticQuoteSubstitutionNotification;
APPKIT_EXPORT NSNotificationName const NSSpellCheckerDidChangeAutomaticDashSubstitutionNotification;

typedef NSString *NSTextCheckingOptionKey NS_TYPED_ENUM;
APPKIT_EXPORT NSTextCheckingOptionKey const NSTextCheckingOrthographyKey;
APPKIT_EXPORT NSTextCheckingOptionKey const NSTextCheckingQuotesKey;
#ifdef DARLING
// not in the macOS SDK; code built against it declares it itself
APPKIT_EXPORT NSString *const NSTextCheckingInsertionPointKey;
#endif
APPKIT_EXPORT NSTextCheckingOptionKey const NSTextCheckingReplacementsKey;
APPKIT_EXPORT NSTextCheckingOptionKey const NSTextCheckingReferenceDateKey;
APPKIT_EXPORT NSTextCheckingOptionKey const NSTextCheckingReferenceTimeZoneKey;
APPKIT_EXPORT NSTextCheckingOptionKey const NSTextCheckingDocumentURLKey;
APPKIT_EXPORT NSTextCheckingOptionKey const NSTextCheckingDocumentTitleKey;
APPKIT_EXPORT NSTextCheckingOptionKey const NSTextCheckingDocumentAuthorKey;

typedef NS_ENUM(NSInteger, NSCorrectionIndicatorType) {
    NSCorrectionIndicatorTypeDefault = 0,
    NSCorrectionIndicatorTypeReversion,
    NSCorrectionIndicatorTypeGuesses,
};

typedef NS_ENUM(NSInteger, NSCorrectionResponse) {
    NSCorrectionResponseNone,
    NSCorrectionResponseAccepted,
    NSCorrectionResponseRejected,
    NSCorrectionResponseIgnored,
    NSCorrectionResponseEdited,
    NSCorrectionResponseReverted,
};

@interface NSSpellChecker : NSObject {
    NSPanel *_spellingPanel;
    NSViewController *_spellingViewController;
    NSView *_accessoryView;
    NSPanel *_substitutionsPanel;
    NSMutableDictionary *_tagToData;
    NSMutableSet *_learnedWords;
    NSString *_language;
    BOOL _automaticallyIdentifiesLanguages;
    NS_LEGACY_IVAR_PAD(_NSSpellCheckerReserved, 48)
}

#pragma mark -
#pragma mark Getting the Spell Checker

@property(class, readonly, retain, nonnull) NSSpellChecker *sharedSpellChecker;
@property (class, nonatomic, readonly) BOOL sharedSpellCheckerExists;

#pragma mark -
#pragma mark Configuring Spell Checkers Languages

@property(nonnull, readonly, copy) NSArray<NSString *> *availableLanguages;
@property (nonatomic, readonly, copy, nonnull) NSArray<NSString *> *userPreferredLanguages;
@property (nonatomic) BOOL automaticallyIdentifiesLanguages;
- (nonnull NSString *) language;
- (BOOL) setLanguage: (nonnull NSString *) language;

#pragma mark -
#pragma mark Managing Panels

@property (nonatomic, readonly, retain, nonnull) NSPanel *spellingPanel;
@property (nonatomic, readonly, retain, nonnull) NSPanel *substitutionsPanel;
- (void) updateSpellingPanelWithGrammarString: (nonnull NSString *) problemString
                                       detail: (nonnull NSDictionary<NSString *, id> *) detail;
- (void) updatePanels;
@property (nonatomic, retain, nullable) NSView *accessoryView;
@property (nonatomic, readonly, retain, nullable) NSViewController *substitutionsPanelAccessoryViewController;
- (void) setSubstitutionsPanelAccessoryViewController:
        (NSViewController *) viewController;

#pragma mark -
#pragma mark Checking Strings for Spelling and Grammar

- (NSInteger) countWordsInString: (nonnull NSString *) string
                        language: (nullable NSString *) language;
- (NSRange) checkSpellingOfString: (nonnull NSString *) string
                       startingAt: (NSInteger) offset;
- (NSRange) checkSpellingOfString: (nonnull NSString *) string
                       startingAt: (NSInteger) offset
                         language: (nullable NSString *) language
                             wrap: (BOOL) wrap
           inSpellDocumentWithTag: (NSInteger) tag
                        wordCount: (NSInteger *) wordCount;
- (NSRange) checkGrammarOfString: (nonnull NSString *) string
                      startingAt: (NSInteger) start
                        language: (nullable NSString *) language
                            wrap: (BOOL) wrap
          inSpellDocumentWithTag: (NSInteger) documentTag
                         details: (NSArray **) outDetails;
- (nonnull NSArray<NSTextCheckingResult *> *) checkString: (nonnull NSString *) string
                         range: (NSRange) range
                         types: (NSTextCheckingTypes) types
                       options: (nullable NSDictionary<NSTextCheckingOptionKey, id> *) options
        inSpellDocumentWithTag: (NSInteger) tag
                   orthography: (NSOrthography **) orthography
                     wordCount: (NSInteger *) wordCount;

#if defined(NS_BLOCKS) || defined(__BLOCKS__)
- (NSInteger) requestCheckingOfString: (nonnull NSString *) stringToCheck
                                range: (NSRange) range
                                types: (NSTextCheckingTypes) checkingTypes
                              options: (nullable NSDictionary<NSTextCheckingOptionKey, id> *) options
               inSpellDocumentWithTag: (NSInteger) tag
                    completionHandler:
                            (void (^ _Nullable)(NSInteger sequenceNumber,
                                      NSArray *results,
                                      NSOrthography *orthography,
                                      NSInteger wordCount)) completionHandler;

- (NSInteger) requestCandidatesForSelectedRange: (NSRange) selectedRange
                                       inString: (nonnull NSString *) stringToCheck
                                          types: (NSTextCheckingTypes) checkingTypes
                                        options: (nullable NSDictionary<NSTextCheckingOptionKey, id> *) options
                         inSpellDocumentWithTag: (NSInteger) tag
                              completionHandler:
                                      (void (^ _Nullable)(NSInteger sequenceNumber,
                                                NSArray<NSTextCheckingResult *> *candidates))
                                              completionHandler;
#endif

- (nullable NSArray<NSString *> *) guessesForWordRange: (NSRange) range
                         inString: (nonnull NSString *) string
                         language: (nullable NSString *) language
           inSpellDocumentWithTag: (NSInteger) tag;

#pragma mark -
#pragma mark Managing the Spell-Checking Process

+ (NSInteger) uniqueSpellDocumentTag;
- (void) closeSpellDocumentWithTag: (NSInteger) tag;
- (void) ignoreWord: (nonnull NSString *) word inSpellDocumentWithTag: (NSInteger) tag;
- (void) setIgnoredWords: (nonnull NSArray<NSString *> *) ignoredWords
        inSpellDocumentWithTag: (NSInteger) tag;
- (nullable NSArray<NSString *> *) ignoredWordsInSpellDocumentWithTag: (NSInteger) tag;
- (void) setWordFieldStringValue: (nonnull NSString *) string;
- (void) updateSpellingPanelWithMisspelledWord: (nonnull NSString *) word;
- (nullable NSArray<NSString *> *) completionsForPartialWordRange: (NSRange) partialWordRange
                                    inString: (nonnull NSString *) string
                                    language: (nullable NSString *) language
                      inSpellDocumentWithTag: (NSInteger) tag;
- (BOOL) hasLearnedWord: (nonnull NSString *) word;
- (void) unlearnWord: (nonnull NSString *) word;
- (void) learnWord: (nonnull NSString *) word;
- (nonnull NSArray<NSString *> *) userQuotesArrayForLanguage: (nonnull NSString *) language;
@property (nonatomic, readonly, copy, nonnull) NSDictionary<NSString *, NSString *> *userReplacementsDictionary;

#pragma mark -
#pragma mark Data Detector Interaction

- (nullable NSMenu *) menuForResult: (nonnull NSTextCheckingResult *) result
                    string: (nonnull NSString *) checkedString
                   options: (nullable NSDictionary<NSTextCheckingOptionKey, id> *) options
                atLocation: (NSPoint) location
                    inView: (nonnull NSView *) view;

#pragma mark -
#pragma mark Automatic Spelling Correction

- (nullable NSString *) correctionForWordRange: (NSRange) range
                             inString: (nonnull NSString *) string
                             language: (nonnull NSString *) language
               inSpellDocumentWithTag: (NSInteger) tag;
@property (class, readonly, getter=isAutomaticSpellingCorrectionEnabled) BOOL automaticSpellingCorrectionEnabled;

#if defined(NS_BLOCKS) || defined(__BLOCKS__)
- (void) showCorrectionIndicatorOfType: (NSCorrectionIndicatorType) type
                         primaryString: (nonnull NSString *) primaryString
                    alternativeStrings: (nonnull NSArray<NSString *> *) alternativeStrings
                       forStringInRect: (NSRect) rect
                                  view: (nonnull NSView *) view
                     completionHandler: (void (^ _Nullable)(NSString *acceptedString))
                                                completionBlock;
#endif

- (void) dismissCorrectionIndicatorForView: (nonnull NSView *) view;
- (void) recordResponse: (NSCorrectionResponse) response
                  toCorrection: (nonnull NSString *) correction
                       forWord: (nonnull NSString *) word
                      language: (nullable NSString *) language
        inSpellDocumentWithTag: (NSInteger) tag;

#pragma mark -
#pragma mark Automatic Text Replacement

@property (class, readonly, getter=isAutomaticTextReplacementEnabled) BOOL automaticTextReplacementEnabled;

#pragma mark -
#pragma mark Automatic Substitution Settings

// The user's settings (NSGlobalDomain keys such as
// NSAutomaticQuoteSubstitutionEnabled); NO when unset.
@property (class, readonly, getter=isAutomaticQuoteSubstitutionEnabled) BOOL automaticQuoteSubstitutionEnabled;
@property (class, readonly, getter=isAutomaticDashSubstitutionEnabled) BOOL automaticDashSubstitutionEnabled;
@property (class, readonly, getter=isAutomaticCapitalizationEnabled) BOOL automaticCapitalizationEnabled;
@property (class, readonly, getter=isAutomaticPeriodSubstitutionEnabled) BOOL automaticPeriodSubstitutionEnabled;
@property (class, readonly, getter=isAutomaticTextCompletionEnabled) BOOL automaticTextCompletionEnabled;

@end
