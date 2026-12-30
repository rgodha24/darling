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
#import <AppKit/NSObjectController.h>
#import <AppKit/AppKitIvarLayout.h>

@class NSSortDescriptor;

@class NSIndexPath, NSTreeNode;

@interface NSTreeController : NSObjectController <NSCoding, NSCopying> {
    NSString *_childrenKeyPath;
    NSString *_countKeyPath;
    NSString *_leafKeyPath;
    NSArray *_sortDescriptors;
    NSArray *_selectionIndexPaths;
    NSTreeNode *_arrangedRoot;
    BOOL _avoidsEmptySelection;
    BOOL _preservesSelection;
    BOOL _selectsInsertedObjects;
    BOOL _alwaysUsesMultipleValuesMarker;
    NS_LEGACY_IVAR_PAD(_NSTreeControllerReserved, 20)
}

@property (nonatomic, copy, nullable) NSString *childrenKeyPath;
@property (nonatomic, copy, nullable) NSString *countKeyPath;
@property (nonatomic, copy, nullable) NSString *leafKeyPath;
@property (nonatomic, copy, nonnull) NSArray<NSSortDescriptor *> *sortDescriptors;
@property (nonatomic) BOOL avoidsEmptySelection;
@property (nonatomic) BOOL preservesSelection;
@property (nonatomic) BOOL selectsInsertedObjects;
@property (nonatomic) BOOL alwaysUsesMultipleValuesMarker;


// A proxy root node: its childNodes are NSTreeNodes for the content objects.
@property (nonatomic, readonly, retain, nonnull) NSTreeNode *arrangedObjects;
- (void) rearrangeObjects;

@property (nonatomic, readonly, copy, nonnull) NSArray *selectedObjects;
@property (nonatomic, readonly, copy, nonnull) NSArray<NSTreeNode *> *selectedNodes;
@property (nonatomic, readonly, retain, nullable) NSIndexPath *selectionIndexPath;
@property (nonatomic, readonly, copy, nonnull) NSArray<NSIndexPath *> *selectionIndexPaths;
- (BOOL) setSelectionIndexPath: (nullable NSIndexPath *) indexPath;
- (BOOL) setSelectionIndexPaths: (nonnull NSArray<NSIndexPath *> *) indexPaths;
- (BOOL) addSelectionIndexPaths: (nonnull NSArray<NSIndexPath *> *) indexPaths;
- (BOOL) removeSelectionIndexPaths: (nonnull NSArray<NSIndexPath *> *) indexPaths;

@end
