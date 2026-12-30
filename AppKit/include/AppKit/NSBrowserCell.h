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

#import <AppKit/NSCell.h>
#import <AppKit/AppKitIvarLayout.h>

#define _NS_SIDE_NSBrowserCell 0, 1,
@interface NSBrowserCell : NSCell {
    NS_EXTRA_IVARS_BEGIN(NSBrowserCell)
    NSImage *_alternateImage;
    BOOL _isLeaf;
    BOOL _isLoaded;
    NS_SIDE_IVARS_END(NSBrowserCell)
}

@property (class, nonatomic, readonly, retain, nullable) NSImage *branchImage;
@property (class, nonatomic, readonly, retain, nullable) NSImage *highlightedBranchImage;

@property (getter=isLeaf) BOOL leaf;
@property (getter=isLoaded) BOOL loaded;
@property (nonatomic, retain, nullable) NSImage *alternateImage;

- (void) setImage: (NSImage *) value;

- (void) set;
- (void) reset;

- (nullable NSColor *) highlightColorInView: (nonnull NSView *) view;

- (NSColor *) highlightColorWithFrame: (NSRect) frame inView: (NSView *) view;

@end
