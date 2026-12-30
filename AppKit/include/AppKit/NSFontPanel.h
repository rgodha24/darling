/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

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

#import <AppKit/NSPanel.h>
#import <AppKit/AppKitIvarLayout.h>

@class NSTextField, NSMatrix, NSButton, NSFont;

typedef NS_OPTIONS(NSUInteger, NSFontPanelModeMask) {
    NSFontPanelModeMaskFace = 1 << 0,
    NSFontPanelModeMaskSize = 1 << 1,
    NSFontPanelModeMaskCollection = 1 << 2,
    NSFontPanelModeMaskUnderlineEffect = 1<<8,
    NSFontPanelModeMaskStrikethroughEffect = 1<<9,
    NSFontPanelModeMaskTextColorEffect = 1<< 10,
    NSFontPanelModeMaskDocumentColorEffect = 1<<11,
    NSFontPanelModeMaskShadowEffect = 1<<12,
    NSFontPanelModeMaskAllEffects = 0XFFF00,
    NSFontPanelModesMaskStandardModes = 0xFFFF,
    NSFontPanelModesMaskAllModes = 0xFFFFFFFF,
};

enum {
    NSFontPanelFaceModeMask = NSFontPanelModeMaskFace,
    NSFontPanelSizeModeMask = NSFontPanelModeMaskSize,
    NSFontPanelCollectionModeMask = NSFontPanelModeMaskCollection,
    NSFontPanelUnderlineEffectModeMask = NSFontPanelModeMaskUnderlineEffect,
    NSFontPanelStrikethroughEffectModeMask = NSFontPanelModeMaskStrikethroughEffect,
    NSFontPanelTextColorEffectModeMask = NSFontPanelModeMaskTextColorEffect,
    NSFontPanelDocumentColorEffectModeMask = NSFontPanelModeMaskDocumentColorEffect,
    NSFontPanelShadowEffectModeMask = NSFontPanelModeMaskShadowEffect,
    NSFontPanelAllEffectsModeMask = NSFontPanelModeMaskAllEffects,
    NSFontPanelStandardModesMask = NSFontPanelModesMaskStandardModes,
    NSFontPanelAllModesMask = NSFontPanelModesMaskAllModes,
};

@class NSFontManager, NSFontPanel;

@protocol NSFontChanging <NSObject>
@optional
- (void) changeFont: (nullable NSFontManager *) sender;
// The panel offers all modes and does not ask.
- (NSFontPanelModeMask) validModesForFontPanel: (nonnull NSFontPanel *) fontPanel;
@end

@interface NSFontPanel : NSPanel {
    NSTextField *_sampleTextField;
    NSMatrix *_familyMatrix;
    NSMatrix *_typefaceMatrix;
    NSTextField *_sizeTextField;
    NSMatrix *_sizeMatrix;

    NSButton *_setButton;
    NSButton *_revertButton;
    NSView *_accessoryView;
    NS_LEGACY_IVAR_PAD(_NSFontPanelReserved, 448)
}

@property (class, nonatomic, readonly) BOOL sharedFontPanelExists;
@property (class, nonatomic, readonly, retain, nonnull) NSFontPanel *sharedFontPanel;

@property (getter=isEnabled) BOOL enabled;
@property (nonatomic, retain, nullable) NSView *accessoryView;


@property (nonatomic, readonly) BOOL worksWhenModal;
- (void) reloadDefaultFontFamilies;

- (void) setPanelFont: (nonnull NSFont *) font isMultiple: (BOOL) isMultiple;
- (nonnull NSFont *) panelConvertFont: (nonnull NSFont *) font;

- (void) set: sender;
- (void) revert: sender;

@end
