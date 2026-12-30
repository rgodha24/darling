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

#import <AppKit/NSView.h>
#import <AppKit/AppKitIvarLayout.h>

typedef NSString *NSRulerViewUnitName NS_TYPED_EXTENSIBLE_ENUM;

@class NSString, NSMutableArray, NSScrollView, NSRulerMarker, NSMeasurementUnit;

typedef NS_ENUM(NSUInteger, NSRulerOrientation) {
    NSHorizontalRuler,
    NSVerticalRuler,
};

@interface NSRulerView : NSView {
    NSScrollView *_scrollView;
    NSView *_clientView;
    NSView *_accessoryView;
    NSMutableArray *_markers;
    NSMeasurementUnit *_measurementUnit;
    NSMutableArray *_rulerlineLocations;

    CGFloat _originOffset;
    CGFloat _ruleThickness;
    CGFloat _thicknessForMarkers;
    CGFloat _thicknessForAccessoryView;

    NSRulerOrientation _orientation;
    NS_LEGACY_IVAR_PAD(_NSRulerViewReserved, 20)
}

+ (void) registerUnitWithName: (nonnull NSRulerViewUnitName) name
                        abbreviation: (nonnull NSString *) abbreviation
        unitToPointsConversionFactor: (CGFloat) conversionFactor
                         stepUpCycle: (nonnull NSArray<NSNumber *> *) stepUpCycle
                       stepDownCycle: (nonnull NSArray<NSNumber *> *) stepDownCycle;

- initWithScrollView: (NSScrollView *) scrollView
         orientation: (NSRulerOrientation) orientation;

@property (nonatomic, retain, nullable) NSScrollView *scrollView;
@property (nonatomic, retain, nullable) NSView *clientView;
@property (nonatomic, retain, nullable) NSView *accessoryView;
@property (nonatomic, copy, nullable) NSArray<NSRulerMarker *> *markers;
@property (nonatomic, copy, nonnull) NSRulerViewUnitName measurementUnits;
@property (nonatomic) NSRulerOrientation orientation;
@property (nonatomic) CGFloat ruleThickness;
@property (nonatomic) CGFloat reservedThicknessForMarkers;
@property (nonatomic) CGFloat reservedThicknessForAccessoryView;
@property (nonatomic) CGFloat originOffset;
@property (nonatomic, readonly) CGFloat baselineLocation;
@property (nonatomic, readonly) CGFloat requiredThickness;

- (void) addMarker: (nonnull NSRulerMarker *) marker;
- (void) removeMarker: (nonnull NSRulerMarker *) marker;

- (BOOL) trackMarker: (nonnull NSRulerMarker *) marker
        withMouseEvent: (nonnull NSEvent *) event;

- (void) moveRulerlineFromLocation: (CGFloat) fromLocation
                        toLocation: (CGFloat) toLocation;

- (void) invalidateHashMarks;

- (void) drawHashMarksAndLabelsInRect: (NSRect) rect;
- (void) drawMarkersInRect: (NSRect) rect;

@end

@interface NSRulerView (NSRulerViewDocumented)

@property (readonly, getter=isFlipped) BOOL flipped;

@end

@interface NSView (NSRulerMarker_clientView)

- (void) rulerView: (nonnull NSRulerView *) rulerView
        willSetClientView: (nonnull NSView *) clientView;

- (void) rulerView: (nonnull NSRulerView *) rulerView
        handleMouseDown: (nonnull NSEvent *) event;

- (BOOL) rulerView: (nonnull NSRulerView *) rulerView
        shouldAddMarker: (nonnull NSRulerMarker *) marker;
- (CGFloat) rulerView: (nonnull NSRulerView *) rulerView
        willAddMarker: (nonnull NSRulerMarker *) marker
           atLocation: (CGFloat) location;
- (void) rulerView: (nonnull NSRulerView *) rulerView
        didAddMarker: (nonnull NSRulerMarker *) marker;

- (BOOL) rulerView: (nonnull NSRulerView *) rulerView
        shouldRemoveMarker: (nonnull NSRulerMarker *) marker;
- (void) rulerView: (nonnull NSRulerView *) rulerView
        didRemoveMarker: (nonnull NSRulerMarker *) marker;

- (BOOL) rulerView: (nonnull NSRulerView *) rulerView
        shouldMoveMarker: (nonnull NSRulerMarker *) marker;
- (CGFloat) rulerView: (nonnull NSRulerView *) rulerView
        willMoveMarker: (nonnull NSRulerMarker *) marker
            toLocation: (CGFloat) location;
- (void) rulerView: (nonnull NSRulerView *) rulerView
        didMoveMarker: (nonnull NSRulerMarker *) marker;

@end
