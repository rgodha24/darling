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

#import <AppKit/NSActionCell.h>
#import <AppKit/AppKitIvarLayout.h>
#import <AppKit/NSSegmentedControl.h>
#import <AppKit/NSText.h>

@interface NSSegmentedCell : NSActionCell {
    NSMutableArray *_segments;
    NSMutableArray *_segmentComputedWidths;
    NSSegmentStyle _style;
    NSSegmentSwitchTracking _trackingMode;
    NSRect _lastDrawRect;
    NSInteger _selectedSegment;
    NSInteger _firstTrackingSegmentIndex;
    BOOL _firstTrackingSegmentInitialState;
    NS_LEGACY_IVAR_PAD(_NSSegmentedCellReserved, 4)
}

@property (nonatomic) NSInteger segmentCount;
@property(nonatomic) NSSegmentStyle segmentStyle;
@property(nonatomic) NSSegmentSwitchTracking trackingMode;

- (NSInteger) tagForSegment: (NSInteger) segment;
- (nullable NSImage *) imageForSegment: (NSInteger) segment;
- (NSTextAlignment) alignmentForSegment: (NSInteger) segment;
- (BOOL) showsMenuIndicatorForSegment: (NSInteger) segment;
- (BOOL) isEnabledForSegment: (NSInteger) segment;
- (nullable NSString *) labelForSegment: (NSInteger) segment;
- (nullable NSMenu *) menuForSegment: (NSInteger) segment;
- (nullable NSString *) toolTipForSegment: (NSInteger) segment;
- (CGFloat) widthForSegment: (NSInteger) segment;
- (NSImageScaling) imageScalingForSegment: (NSInteger) segment;

@property(nonatomic) NSInteger selectedSegment;
- (BOOL) isSelectedForSegment: (NSInteger) segment;


- (void) setTag: (NSInteger) tag forSegment: (NSInteger) segment;
- (void) setImage: (nullable NSImage *) image forSegment: (NSInteger) segment;
- (void) setEnabled: (BOOL) enabled forSegment: (NSInteger) segment;
- (void) setLabel: (nonnull NSString *) label forSegment: (NSInteger) segment;
- (void) setMenu: (nullable NSMenu *) menu forSegment: (NSInteger) segment;
- (void) setToolTip: (nullable NSString *) string forSegment: (NSInteger) segment;
- (void) setWidth: (CGFloat) width forSegment: (NSInteger) segment;
- (void) setImageScaling: (NSImageScaling) value
              forSegment: (NSInteger) segment;

- (BOOL) selectSegmentWithTag: (NSInteger) tag;
- (void) setSelected: (BOOL) flag forSegment: (NSInteger) segment;
- (void) setSelectedSegment: (NSInteger) segment;

- (void) setAlignment: (NSTextAlignment) alignment forSegment: (NSInteger) segment;
- (void) setShowsMenuIndicator: (BOOL) flag forSegment: (NSInteger) segment;
- (void) makeNextSegmentKey;
- (void) makePreviousSegmentKey;

- (void) drawSegment: (NSInteger) segment
             inFrame: (NSRect) frame
            withView: (nonnull NSView *) view;

@end
