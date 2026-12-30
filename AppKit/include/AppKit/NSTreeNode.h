/*
 This file is part of Darling.

 Copyright (C) 2019 Lubos Dolezel

 Darling is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 Darling is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with Darling.  If not, see <http://www.gnu.org/licenses/>.
*/

#import <Foundation/NSObject.h>
#import <AppKit/AppKitIvarLayout.h>

#import <Foundation/NSArray.h>
@class NSSortDescriptor, NSTreeNode;

@class NSArray, NSMutableArray, NSIndexPath;

@interface NSTreeNode : NSObject {
    id _representedObject;
    NSTreeNode *_parentNode;
    NSMutableArray *_childNodes;
    NS_LEGACY_IVAR_PAD(_NSTreeNodeReserved, 16)
}

+ (instancetype) treeNodeWithRepresentedObject: (id) modelObject;
- (nonnull instancetype) initWithRepresentedObject: (nullable id) modelObject;

@property (nonatomic, readonly, retain, nullable) id representedObject;
@property (nonatomic, readonly, nullable) NSTreeNode *parentNode;
@property (nonatomic, readonly, copy, nullable) NSArray<NSTreeNode *> *childNodes;
// A proxy for changing the children: a node inserted through it gets the receiver as its parent
// and leaves its previous parent; a removed node has no parent.
@property (nonatomic, readonly, retain, nonnull) NSMutableArray *mutableChildNodes;
- (void) sortWithSortDescriptors: (nonnull NSArray<NSSortDescriptor *> *) sortDescriptors recursively: (BOOL) recursively;
@property (readonly, getter=isLeaf) BOOL leaf;
@property (nonatomic, readonly, retain, nonnull) NSIndexPath *indexPath;
- (nullable NSTreeNode *) descendantNodeAtIndexPath: (nonnull NSIndexPath *) indexPath;

@end
