/* Copyright (c) 2007 Christopher J. W. Lloyd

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

@class NSTextAttachment, NSTextContainer, NSLayoutManager, NSImage;

@protocol NSTextAttachmentCell <NSObject>

@property (nonatomic, retain, nullable) NSTextAttachment *attachment;


- (NSSize) cellSize;
- (NSPoint) cellBaselineOffset;
- (NSRect) cellFrameForTextContainer: (nonnull NSTextContainer *) textContainer
                proposedLineFragment: (NSRect) proposedRect
                       glyphPosition: (NSPoint) glyphPoint
                      characterIndex: (unsigned) characterIndex;

- (BOOL) wantsToTrackMouse;
- (BOOL) wantsToTrackMouseForEvent: (nonnull NSEvent *) event
                            inRect: (NSRect) rect
                            ofView: (nullable NSView *) view
                  atCharacterIndex: (unsigned) characterIndex;

- (BOOL) trackMouse: (nonnull NSEvent *) event
                  inRect: (NSRect) rect
                  ofView: (nullable NSView *) view
        atCharacterIndex: (unsigned) characterIndex
            untilMouseUp: (BOOL) untilMouseUp;
- (BOOL) trackMouse: (nonnull NSEvent *) event
              inRect: (NSRect) rect
              ofView: (nullable NSView *) view
        untilMouseUp: (BOOL) untilMouseUp;

- (void) highlight: (BOOL) highlight
         withFrame: (NSRect) frame
            inView: (nullable NSView *) view;

- (void) drawWithFrame: (NSRect) frame
                inView: (nullable NSView *) view
        characterIndex: (unsigned) characterIndex
         layoutManager: (nonnull NSLayoutManager *) layoutManager;
- (void) drawWithFrame: (NSRect) frame
                inView: (nullable NSView *) view
        characterIndex: (unsigned) characterIndex;
- (void) drawWithFrame: (NSRect) frame inView: (nullable NSView *) view;

@end

#define _NS_SIDE_NSTextAttachmentCell 0, 1,
@interface NSTextAttachmentCell : NSCell <NSTextAttachmentCell> {
    NSTextAttachment *_attachment;
    NS_EXTRA_IVARS_BEGIN(NSTextAttachmentCell)
    NSImage *_attachmentImage;
    NS_SIDE_IVARS_END(NSTextAttachmentCell)
}

@end
