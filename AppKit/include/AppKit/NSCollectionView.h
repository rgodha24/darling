/* Copyright (c) 2009 Christopher J. W. Lloyd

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
#import <AppKit/NSCollectionViewItem.h>
#import <AppKit/AppKitIvarLayout.h>
#import <AppKit/NSView.h>
#import <AppKit/NSDragging.h>
#import <AppKit/NSPasteboard.h>

@class NSColor;

@class NSCollectionViewLayout, NSCollectionView, NSCollectionViewLayoutAttributes, NSNib, NSDraggingSession;
@protocol NSCollectionViewDelegate;
typedef NSString *NSCollectionViewSupplementaryElementKind NS_SWIFT_BRIDGED_TYPEDEF;
typedef NS_ENUM(NSInteger, NSCollectionViewDropOperation) {
    NSCollectionViewDropOn = 0,
    NSCollectionViewDropBefore = 1,
};

typedef NS_OPTIONS(NSUInteger, NSCollectionViewScrollPosition) {
    NSCollectionViewScrollPositionNone = 0,
    NSCollectionViewScrollPositionTop = 1 << 0,
    NSCollectionViewScrollPositionCenteredVertically = 1 << 1,
    NSCollectionViewScrollPositionBottom = 1 << 2,
    NSCollectionViewScrollPositionNearestHorizontalEdge = 1 << 9,
    NSCollectionViewScrollPositionLeft = 1 << 3,
    NSCollectionViewScrollPositionCenteredHorizontally = 1 << 4,
    NSCollectionViewScrollPositionRight = 1 << 5,
    NSCollectionViewScrollPositionLeadingEdge = 1 << 6,
    NSCollectionViewScrollPositionTrailingEdge = 1 << 7,
    NSCollectionViewScrollPositionNearestVerticalEdge = 1 << 8,
};

@protocol NSCollectionViewDataSource <NSObject>
- (NSInteger)collectionView:(nonnull NSCollectionView *)view numberOfItemsInSection:(NSInteger)section;
- (nonnull NSCollectionViewItem *)collectionView:(nonnull NSCollectionView *)view itemForRepresentedObjectAtIndexPath:(nonnull NSIndexPath *)path;
@optional
- (NSInteger)numberOfSectionsInCollectionView:(nonnull NSCollectionView *)view;
- (nonnull NSView *)collectionView:(nonnull NSCollectionView *)collectionView
    viewForSupplementaryElementOfKind:(nonnull NSCollectionViewSupplementaryElementKind)kind
                          atIndexPath:(nonnull NSIndexPath *)indexPath;
@end

@interface NSCollectionView : NSView <NSDraggingSource> {
    NSArray *_content;
    NSCollectionViewItem *_itemPrototype;
    BOOL _isSelectable;
    NSSize _minItemSize;
    NSSize _maxItemSize;
    NSUInteger _maxNumberOfRows;
    NSUInteger _maxNumberOfColumns;
    NSArray *_backgroundColors;
    BOOL _allowsMultipleSelection;
    NSIndexSet *_selectionIndexes;
    NSCollectionViewLayout *_collectionViewLayout;
    NSMutableDictionary *_itemClasses;
    NSSet *_selectionIndexPaths;
    id<NSCollectionViewDataSource> _dataSource;
    id<NSCollectionViewDelegate> _delegate;
    NSMutableDictionary *_loadedItems; // the visible items, by index path
    NSArray *_loadedPaths;              // unused
    // The rest fills 62 of the 116 bytes Apple's legacy (i386) layout has
    NSMutableDictionary *_reuseQueues;     // identifier -> items not shown, ready for reuse
    NSMutableDictionary *_itemNibs;        // identifier -> NSNib registered for it
    NSMutableDictionary *_itemIdentifiers; // item (unretained NSValue) -> identifier it was made for
    NSView *_backgroundView;
    NSIndexPath *_selectionAnchor; // where a keyboard range starts
    NSIndexPath *_selectionLead;   // where the arrow keys move from
    NSSet *_draggedIndexPaths;        // the items of the drag this view is the source of
    NSDragOperation _localDragMaskInverted; // the mask within the application, inverted so that it starts with every operation
    NSDragOperation _outsideDragMask;
    NSIndexPath *_dropIndexPath;      // where a drop would go, as the delegate validated it
    NSInteger _dropOperation;         // an NSCollectionViewDropOperation
    NSDragOperation _dropDragOperation;
    NSCollectionViewItem *_dropTargetItem; // the item shown as the drop target
    NSView *_dropGapIndicator;        // the view shown in the gap a drop goes to
    BOOL _needsPrepareLayout;
    BOOL _backgroundViewScrollsWithContent;
    BOOL _disallowsEmptySelection; // allowsEmptySelection, inverted so that it starts YES
    BOOL _allowsSectionDrop;
    BOOL _opensDropInsertionGaps;
    BOOL _busyWithItems;           // a layout pass or a didEndDisplaying call is under way
    NS_LEGACY_IVAR_PAD(_NSCollectionViewReserved, 54)
}

@property (nonatomic, copy, nonnull) NSArray *content;
@property (nonatomic, retain, nullable) NSCollectionViewItem *itemPrototype;


@property (nonatomic) NSSize minItemSize;
@property (nonatomic) NSSize maxItemSize;

@property (nonatomic) NSUInteger maxNumberOfRows;
@property (nonatomic) NSUInteger maxNumberOfColumns;

@property (nonatomic, copy, null_unspecified) NSArray<NSColor *> *backgroundColors;




@property (readonly, getter=isFirstResponder) BOOL firstResponder;
- (NSCollectionViewItem *) newItemForRepresentedObject: object;

@property (assign, nullable) id<NSCollectionViewDataSource> dataSource;
@property (assign, nullable) id<NSCollectionViewDelegate> delegate;
- (void)reloadData;
@property (nonatomic, readonly) NSInteger numberOfSections;
- (NSInteger)numberOfItemsInSection:(NSInteger)section;
- (nullable NSCollectionViewItem *)itemAtIndexPath:(nonnull NSIndexPath *)path;
@property (retain, nullable) NSCollectionViewLayout *collectionViewLayout;
@property(copy) NSSet<NSIndexPath *> *selectionIndexPaths;
@property(getter=isSelectable) BOOL selectable;
@property BOOL allowsMultipleSelection;
@property BOOL allowsEmptySelection;
@property (copy, nonnull) NSIndexSet *selectionIndexes;

- (void) selectItemsAtIndexPaths: (NSSet<NSIndexPath *> *) indexPaths
                  scrollPosition: (NSCollectionViewScrollPosition) scrollPosition;
- (void) deselectItemsAtIndexPaths: (NSSet<NSIndexPath *> *) indexPaths;
- (IBAction) selectAll: (nullable id) sender;
- (IBAction) deselectAll: (nullable id) sender;

- (void) registerClass: (nullable Class) itemClass forItemWithIdentifier: (nonnull NSUserInterfaceItemIdentifier) identifier;
- (void) registerNib: (nullable NSNib *) nib forItemWithIdentifier: (nonnull NSUserInterfaceItemIdentifier) identifier;
- (nonnull NSCollectionViewItem *) makeItemWithIdentifier: (nonnull NSUserInterfaceItemIdentifier) identifier
                                     forIndexPath: (nonnull NSIndexPath *) indexPath;
- (void) registerClass: (nullable Class) viewClass
    forSupplementaryViewOfKind: (nonnull NSCollectionViewSupplementaryElementKind) kind
                withIdentifier: (nonnull NSUserInterfaceItemIdentifier) identifier;
- (void) registerNib: (nullable NSNib *) nib
    forSupplementaryViewOfKind: (nonnull NSCollectionViewSupplementaryElementKind) kind
                withIdentifier: (nonnull NSUserInterfaceItemIdentifier) identifier;
- (nonnull NSView *) makeSupplementaryViewOfKind: (nonnull NSCollectionViewSupplementaryElementKind) elementKind
                          withIdentifier: (nonnull NSUserInterfaceItemIdentifier) identifier
                            forIndexPath: (nonnull NSIndexPath *) indexPath;

- (NSArray<NSCollectionViewItem *> *) visibleItems;
- (NSSet<NSIndexPath *> *) indexPathsForVisibleItems;
- (nullable NSIndexPath *) indexPathForItem: (nonnull NSCollectionViewItem *) item;
- (nullable NSIndexPath *) indexPathForItemAtPoint: (NSPoint) point;
- (nullable NSCollectionViewLayoutAttributes *) layoutAttributesForItemAtIndexPath: (nonnull NSIndexPath *) indexPath;
- (NSRect) frameForItemAtIndex: (NSUInteger) index;
- (void) scrollToItemsAtIndexPaths: (NSSet<NSIndexPath *> *) indexPaths
                    scrollPosition: (NSCollectionViewScrollPosition) scrollPosition;

@property (retain, nullable) NSView *backgroundView;
@property BOOL backgroundViewScrollsWithContent;

- (void) setDraggingSourceOperationMask: (NSDragOperation) mask forLocal: (BOOL) localDestination;

@end

@interface NSIndexPath (NSCollectionViewAdditions)
+ (NSIndexPath *) indexPathForItem: (NSInteger) item inSection: (NSInteger) section;
@property(readonly) NSInteger item;
@property(readonly) NSInteger section;
@end

@protocol NSCollectionViewDelegate <NSObject>
@optional
- (NSSet<NSIndexPath *> *) collectionView: (nonnull NSCollectionView *) collectionView
           shouldChangeItemsAtIndexPaths: (NSSet<NSIndexPath *> *) indexPaths
                        toHighlightState: (NSCollectionViewItemHighlightState) highlightState;
- (void) collectionView: (nonnull NSCollectionView *) collectionView
    didChangeItemsAtIndexPaths: (NSSet<NSIndexPath *> *) indexPaths
              toHighlightState: (NSCollectionViewItemHighlightState) highlightState;
- (NSSet<NSIndexPath *> *) collectionView: (nonnull NSCollectionView *) collectionView
           shouldSelectItemsAtIndexPaths: (NSSet<NSIndexPath *> *) indexPaths;
- (NSSet<NSIndexPath *> *) collectionView: (nonnull NSCollectionView *) collectionView
         shouldDeselectItemsAtIndexPaths: (NSSet<NSIndexPath *> *) indexPaths;
- (void) collectionView: (nonnull NSCollectionView *) collectionView didSelectItemsAtIndexPaths: (NSSet<NSIndexPath *> *) indexPaths;
- (void) collectionView: (nonnull NSCollectionView *) collectionView
    didDeselectItemsAtIndexPaths: (NSSet<NSIndexPath *> *) indexPaths;

- (void) collectionView: (nonnull NSCollectionView *) collectionView
                       willDisplayItem: (nonnull NSCollectionViewItem *) item
    forRepresentedObjectAtIndexPath: (nonnull NSIndexPath *) indexPath;
- (void) collectionView: (nonnull NSCollectionView *) collectionView
                  didEndDisplayingItem: (nonnull NSCollectionViewItem *) item
    forRepresentedObjectAtIndexPath: (nonnull NSIndexPath *) indexPath;

- (BOOL) collectionView: (nonnull NSCollectionView *) collectionView
    canDragItemsAtIndexPaths: (NSSet<NSIndexPath *> *) indexPaths
                   withEvent: (nonnull NSEvent *) event;
- (nullable id<NSPasteboardWriting>) collectionView: (nonnull NSCollectionView *) collectionView
        pasteboardWriterForItemAtIndexPath: (nonnull NSIndexPath *) indexPath;
- (BOOL) collectionView: (nonnull NSCollectionView *) collectionView
    writeItemsAtIndexPaths: (NSSet<NSIndexPath *> *) indexPaths
              toPasteboard: (nonnull NSPasteboard *) pasteboard;
- (void) collectionView: (nonnull NSCollectionView *) collectionView
        draggingSession: (nonnull NSDraggingSession *) session
       willBeginAtPoint: (NSPoint) screenPoint
   forItemsAtIndexPaths: (NSSet<NSIndexPath *> *) indexPaths;
- (void) collectionView: (nonnull NSCollectionView *) collectionView
        draggingSession: (nonnull NSDraggingSession *) session
           endedAtPoint: (NSPoint) screenPoint
          dragOperation: (NSDragOperation) operation;
- (NSDragOperation) collectionView: (nonnull NSCollectionView *) collectionView
                      validateDrop: (nonnull id<NSDraggingInfo>) draggingInfo
                 proposedIndexPath: (NSIndexPath **) proposedDropIndexPath
                     dropOperation: (NSCollectionViewDropOperation *) proposedDropOperation;
- (BOOL) collectionView: (nonnull NSCollectionView *) collectionView
             acceptDrop: (nonnull id<NSDraggingInfo>) draggingInfo
              indexPath: (nonnull NSIndexPath *) indexPath
          dropOperation: (NSCollectionViewDropOperation) dropOperation;
@end
