/* Copyright (c) 2006-2007 Christopher J. W. Lloyd
   Copyright (c) 2007 Johannes Fortmann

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

#import <AppKit/NSObjectController.h>
#import <AppKit/AppKitIvarLayout.h>

@class NSSortDescriptor;

@class NSPredicate, NSIndexSet, NSMutableIndexSet;

@interface NSArrayController : NSObjectController {
    struct {
        NSUInteger avoidsEmptySelection : 1;
        NSUInteger clearsFilterPredicateOnInsertion : 1;
        NSUInteger filterRestrictsInsertion : 1;
        NSUInteger preservesSelection : 1;
        NSUInteger selectsInsertedObjects : 1;
        NSUInteger alwaysUsesMultipleValuesMarker : 1;
        NSUInteger automaticallyRearrangesObjects : 1;
    } _flags;
    NSMutableIndexSet *_selectionIndexes;
    NSArray *_sortDescriptors;
    id _filterPredicate;
    NSMutableArray *_arrangedObjects; // A cache of the current arrangement
    NS_LEGACY_IVAR_PAD(_NSArrayControllerReserved, 20)
}

#pragma mark -
#pragma mark Managing Sort Descriptors

@property (nonatomic, copy, nonnull) NSArray<NSSortDescriptor *> *sortDescriptors;

#pragma mark -
#pragma mark Arranging Objects

- (nonnull NSArray *) arrangeObjects: (nonnull NSArray *) objects;
@property (nonatomic, readonly, retain, nonnull) id arrangedObjects;
- (void) rearrangeObjects;

#pragma mark -
#pragma mark Selection Attributes

@property (nonatomic) BOOL avoidsEmptySelection;
@property (nonatomic) BOOL preservesSelection;
@property (nonatomic) BOOL alwaysUsesMultipleValuesMarker;

#pragma mark -
#pragma mark Managing Selections

@property (nonatomic, readonly) NSUInteger selectionIndex;
- (BOOL) setSelectionIndex: (NSUInteger) index;
@property (nonatomic) BOOL selectsInsertedObjects;
- (BOOL) setSelectionIndexes: (nonnull NSIndexSet *) indices;
@property (nonatomic, readonly, copy, nonnull) NSIndexSet *selectionIndexes;
- (BOOL) addSelectionIndexes: (nonnull NSIndexSet *) indices;
- (BOOL) removeSelectionIndexes: (nonnull NSIndexSet *) indices;
- (BOOL) setSelectedObjects: (nonnull NSArray *) objects;
@property (nonatomic, readonly, copy, null_unspecified) NSArray *selectedObjects;
- (BOOL) addSelectedObjects: (nonnull NSArray *) objects;
- (BOOL) removeSelectedObjects: (nonnull NSArray *) objects;
- (void) selectNext: sender;
@property (nonatomic, readonly) BOOL canSelectNext;
- (void) selectPrevious: sender;
@property (nonatomic, readonly) BOOL canSelectPrevious;

#pragma mark -
#pragma mark Inserting

@property (nonatomic, readonly) BOOL canInsert;
- (void) insert: (nullable id) sender;

#pragma mark -
#pragma mark Adding and Removing Objects

- (void) add: (nullable id) sender;
- (void) addObject: (nonnull id) object;
- (void) addObjects: (nonnull NSArray *) objects;
- (void) insertObject: (nonnull id) object atArrangedObjectIndex: (NSUInteger) index;
- (void) insertObjects: (nonnull NSArray *) objects
        atArrangedObjectIndexes: (nonnull NSIndexSet *) indices;
- (void) removeObjectAtArrangedObjectIndex: (NSUInteger) index;
- (void) removeObjectsAtArrangedObjectIndexes: (nonnull NSIndexSet *) indices;
- (void) remove: (nullable id) sender;
- (void) removeObject: (nonnull id) object;
- (void) removeObjects: (nonnull NSArray *) objects;

#pragma mark -
#pragma mark Filtering Content

@property (nonatomic) BOOL clearsFilterPredicateOnInsertion;
@property (nonatomic, retain, nullable) NSPredicate *filterPredicate;

#pragma mark -
#pragma mark Automatic Content Rearranging

@property (nonatomic) BOOL automaticallyRearrangesObjects;
@property (nonatomic, readonly, copy, nullable) NSArray<NSString *> *automaticRearrangementKeyPaths;
- (void) didChangeArrangementCriteria;

@end
