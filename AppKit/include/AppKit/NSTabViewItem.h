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

#import <Foundation/Foundation.h>
#import <AppKit/AppKitIvarLayout.h>

NS_ASSUME_NONNULL_BEGIN

@class NSView, NSColor, NSImage, NSTabView, NSViewController;

typedef NS_ENUM(NSUInteger, NSTabState) {
    NSSelectedTab,
    NSBackgroundTab,
    NSPressedTab,
};

#define _NS_SIDE_NSTabViewItem 0, 1,
// Legacy ObjC ABI (i386): the instance size must not change; new state goes to the side structure.
@interface NSTabViewItem : NSObject {
    id _identifier;
    NSString *_label;
    NSView *_view;
    NSColor *_color;
    NSTabView *_tabView;
    id _initialFirstResponder;
    NSTabState _state;
    NSRect _lastRect;
    NSViewController *_viewController;
    BOOL _loadingControllerView;
    NS_LEGACY_IVAR_PAD(_NSTabViewItemReserved, 16)
    NS_EXTRA_IVARS_BEGIN(NSTabViewItem)
        NSImage *_image;
        NSString *_toolTip;
    NS_SIDE_IVARS_END(NSTabViewItem)
}

+ (instancetype) tabViewItemWithViewController: (NSViewController *) viewController;

- (instancetype)initWithIdentifier:(nullable id)identifier;

@property(nullable, strong) id identifier;
@property(nullable, strong) NSViewController *viewController;
@property(copy) NSString *label;
@property(copy) NSColor *color;
@property(nullable, readonly, strong) NSTabView *tabView;
@property(readonly) NSTabState tabState;
@property(nullable, weak) NSView *initialFirstResponder;
// Shown by the toolbar of an NSTabViewController. The tab view does not draw the image or show the tool tip of a tab yet.
@property(nullable, strong) NSImage *image;
@property(nullable, copy) NSString *toolTip;

@property(nullable, strong) NSView *view;

- (void) drawLabel: (BOOL) truncateLabel inRect: (NSRect) rect;
- (NSSize) sizeOfLabel: (BOOL) truncateLabel;

@end

NS_ASSUME_NONNULL_END
