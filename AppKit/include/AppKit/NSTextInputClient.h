#import <Foundation/Foundation.h>

#import <AppKit/NSAttributedString.h>

@protocol NSTextInputClient

- (BOOL) hasMarkedText;
- (NSRange) markedRange;
- (NSRange) selectedRange;
- (void) setMarkedText: (nonnull id) string selectedRange: (NSRange) selectedRange replacementRange: (NSRange) replacementRange;
- (void) unmarkText;
- (nonnull NSArray<NSAttributedStringKey> *) validAttributesForMarkedText;
- (nullable NSAttributedString *) attributedSubstringForProposedRange: (NSRange) range actualRange: (nullable NSRangePointer) actualRange;
- (void) insertText: (nonnull id) string replacementRange: (NSRange) replacementRange;
- (NSUInteger) characterIndexForPoint: (NSPoint) point;
- (NSRect) firstRectForCharacterRange: (NSRange) range actualRange: (nullable NSRangePointer) actualRange;
- (void) doCommandBySelector: (nonnull SEL) selector;

@optional
- (nonnull NSAttributedString *) attributedString;
- (CGFloat) fractionOfDistanceThroughGlyphForPoint: (NSPoint) point;
- (CGFloat) baselineDeltaForCharacterAtIndex: (NSUInteger) anIndex;
- (BOOL) drawsVerticallyForCharacterAtIndex: (NSUInteger) charIndex;
- (NSInteger) windowLevel;

@end
