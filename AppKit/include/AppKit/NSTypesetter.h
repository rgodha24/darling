#import <AppKit/NSFont.h>
#import <AppKit/NSGlyphGenerator.h>
#import <AppKit/AppKitIvarLayout.h>
#import <AppKit/NSLayoutManager.h>
#import <AppKit/NSText.h>

#import <AppKit/NSAttributedString.h>
@class NSArray;

@class NSLayoutManager, NSParagraphStyle, NSTextTab;

typedef NS_ENUM(NSInteger, NSTypesetterBehavior) {
    NSTypesetterLatestBehavior,
};

typedef NS_OPTIONS(NSUInteger, NSTypesetterControlCharacterAction) {
    NSTypesetterZeroAdvancementAction,
    NSTypesetterWhitespaceAction,
    NSTypesetterHorizontalTabAction,
    NSTypesetterLineBreakAction,
    NSTypesetterParagraphBreakAction,
    NSTypesetterContainerBreakAction,
};

// Tells the implementation (UIFoundation) that the instance variables are in
// the extra-state structure, to be reached with NS_EXTRA.
#define _NS_HAS_EXTRA_IVARS_NSTypesetter 1

@interface NSTypesetter : NSObject <NSGlyphStorage> {
    NS_LEGACY_IVAR_PAD(_NSTypesetterReserved, 4)
    NS_EXTRA_IVARS_BEGIN(NSTypesetter)
    NSTypesetterBehavior _behavior;
    CGFloat _hyphenationFactor;
    CGFloat _lineFragmentPadding;
    BOOL _usesFontLeading;
    BOOL _bidiProcessingEnabled;
    NSLayoutManager *_layoutManager;
    NSArray *_textContainers;
    NSAttributedString *_attributedString;
    NSString *_string;
    NSTextContainer *_currentTextContainer;
    NSParagraphStyle *_currentParagraphStyle;
    NS_EXTRA_IVARS_END(NSTypesetter)
}

@property (class, nonatomic, readonly) NSTypesetterBehavior defaultTypesetterBehavior;

+ (NSSize) printingAdjustmentInLayoutManager: (nonnull NSLayoutManager *) layoutManager
                forNominallySpacedGlyphRange: (NSRange) glyphRange
                                packedGlyphs:
                                        (const unsigned char *) packedGlyphs
                                       count: (NSUInteger) count;

+ sharedSystemTypesetterForBehavior: (NSTypesetterBehavior) behavior;

+ sharedSystemTypesetter;

@property (nonatomic) NSTypesetterBehavior typesetterBehavior;
@property (nonatomic) float hyphenationFactor;
@property (nonatomic) CGFloat lineFragmentPadding;
@property (nonatomic) BOOL usesFontLeading;
@property (nonatomic) BOOL bidiProcessingEnabled;


// glyph storage

- (NSRange) characterRangeForGlyphRange: (NSRange) glyphRange
                       actualGlyphRange: (NSRange *) actualGlyphRange;
- (NSRange) glyphRangeForCharacterRange: (NSRange) characterRange
                   actualCharacterRange: (NSRange *) actualCharacterRange;
- (NSUInteger) getGlyphsInRange: (NSRange) glyphRange
                         glyphs: (NSGlyph *) glyphs
               characterIndexes: (NSUInteger *) characterIndexes
              glyphInscriptions: (NSGlyphInscription *) glyphInscriptions
                    elasticBits: (BOOL *) elasticBits
                     bidiLevels: (unsigned char *) bidiLevels;
- (void) getLineFragmentRect: (NSRect *) fragmentRect
                       usedRect: (NSRect *) usedRect
                  remainingRect: (NSRect *) remainingRect
        forStartingGlyphAtIndex: (NSUInteger) startingGlyphIndex
                   proposedRect: (NSRect) proposedRect
                    lineSpacing: (CGFloat) lineSpacing
         paragraphSpacingBefore: (CGFloat) paragraphSpacingBefore
          paragraphSpacingAfter: (CGFloat) paragraphSpacingAfter;
- (void) setLineFragmentRect: (NSRect) fragmentRect
               forGlyphRange: (NSRange) glyphRange
                    usedRect: (NSRect) usedRect
              baselineOffset: (CGFloat) baselineOffset;
- (void) substituteGlyphsInRange: (NSRange) glyphRange
                      withGlyphs: (NSGlyph *) glyphs;
- (void) insertGlyph: (NSGlyph) glyph
          atGlyphIndex: (NSUInteger) glyphIndex
        characterIndex: (NSUInteger) characterIndex;

- (void) deleteGlyphsInRange: (NSRange) glyphRange;
- (void) setNotShownAttribute: (BOOL) flag forGlyphRange: (NSRange) range;

- (void) setDrawsOutsideLineFragment: (BOOL) flag
                       forGlyphRange: (NSRange) range;
- (void) setLocation: (NSPoint) location
            withAdvancements: (const CGFloat *) nominalAdvancements
        forStartOfGlyphRange: (NSRange) glyphRange;
- (void) setAttachmentSize: (NSSize) size forGlyphRange: (NSRange) glyphRange;
- (void) setBidiLevels: (const unsigned char *) bidiLevels
         forGlyphRange: (NSRange) glyphRange;

// layout

- (void) willSetLineFragmentRect: (NSRect *) fragmentRect
                   forGlyphRange: (NSRange) glyphRange
                        usedRect: (NSRect *) usedRect
                  baselineOffset: (CGFloat *) baselineOffset;
- (BOOL) shouldBreakLineByHyphenatingBeforeCharacterAtIndex:
        (NSUInteger) characterIndex;

- (BOOL) shouldBreakLineByWordBeforeCharacterAtIndex:
        (NSUInteger) characterIndex;

- (float) hyphenationFactorForGlyphAtIndex: (NSUInteger) glyphIndex;

- (UTF32Char) hyphenCharacterForGlyphAtIndex: (NSUInteger) glyphIndex;

- (NSRect) boundingBoxForControlGlyphAtIndex: (NSUInteger) glyphIndex
                            forTextContainer: (nonnull NSTextContainer *) textContainer
                        proposedLineFragment: (NSRect) proposedRect
                               glyphPosition: (NSPoint) glyphPosition
                              characterIndex: (NSUInteger) characterIndex;
//--

@property (nonatomic, copy, nullable) NSAttributedString *attributedString;
@property (nonatomic, readonly, copy, nonnull) NSDictionary<NSAttributedStringKey, id> *attributesForExtraLineFragment;

@property (nonatomic, readonly, retain, nullable) NSLayoutManager *layoutManager;

@property (nonatomic, readonly, copy, nullable) NSArray *textContainers;
@property (nonatomic, readonly, retain, nullable) NSTextContainer *currentTextContainer;

@property (nonatomic, readonly, retain, nullable) NSParagraphStyle *currentParagraphStyle;
@property (nonatomic, readonly) NSRange paragraphCharacterRange;
@property (nonatomic, readonly) NSRange paragraphGlyphRange;
@property (nonatomic, readonly) NSRange paragraphSeparatorCharacterRange;
@property (nonatomic, readonly) NSRange paragraphSeparatorGlyphRange;
- (NSTypesetterControlCharacterAction) actionForControlCharacterAtIndex:
        (NSUInteger) characterIndex;
- (nonnull NSFont *) substituteFontForFont: (nonnull NSFont *) font;

- (void) setHardInvalidation: (BOOL) invalidate
               forGlyphRange: (NSRange) glyphRange;
- (void) setParagraphGlyphRange: (NSRange) glyphRange
            separatorGlyphRange: (NSRange) separatorGlyphRange;

- (void) beginLineWithGlyphAtIndex: (NSUInteger) glyphIndex;
- (void) endLineWithGlyphRange: (NSRange) glyphRange;

- (void) beginParagraph;
- (void) endParagraph;

- (CGFloat) baselineOffsetInLayoutManager: (nonnull NSLayoutManager *) layoutManager
                               glyphIndex: (NSUInteger) glyphIndex;
- (nullable NSTextTab *) textTabForGlyphLocation: (CGFloat) location
                       writingDirection: (NSWritingDirection) direction
                            maxLocation: (CGFloat) maxLocation;

- (void) getLineFragmentRect: (NSRect *) fragmentRect
                               usedRect: (NSRect *) usedRect
        forParagraphSeparatorGlyphRange: (NSRange) glyphRange
                       atProposedOrigin: (NSPoint) proposedOrigin;

- (CGFloat) lineSpacingAfterGlyphAtIndex: (NSUInteger) glyphIndex
            withProposedLineFragmentRect: (NSRect) rect;
- (CGFloat) paragraphSpacingAfterGlyphAtIndex: (NSUInteger) glyphIndex
                 withProposedLineFragmentRect: (NSRect) rect;
- (CGFloat) paragraphSpacingBeforeGlyphAtIndex: (NSUInteger) glyphIndex
                  withProposedLineFragmentRect: (NSRect) rect;

- (NSUInteger) layoutParagraphAtPoint: (NSPoint *) point;

- (void) layoutGlyphsInLayoutManager: (nonnull NSLayoutManager *) layoutManager
                startingAtGlyphIndex: (NSUInteger) startGlyphIndex
            maxNumberOfLineFragments: (NSUInteger) maxFragments
                      nextGlyphIndex: (NSUInteger *) nextGlyph;

@end
