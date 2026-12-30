/*
 This file is part of Darling.

 Copyright (C) 2026 Darling developers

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

// The Objective-C class behind the Swift NSDiffableDataSourceSnapshotReference (macOS 10.15). The members are the ones
// Apple's documentation lists. How it treats misuse is not in the public documentation (it documents only that an
// unknown section in numberOfItemsInSection: throws), so GUESS: a duplicate identifier, or an anchor, section or
// item that is not in the snapshot, raises NSInvalidArgumentException; a lookup that returns "not found" in the
// documentation (indexOf..., sectionIdentifierForSectionContainingItemIdentifier:) does not raise.

#import <Foundation/Foundation.h>

NS_SWIFT_NAME(NSDiffableDataSourceSnapshotReference)
@interface NSDiffableDataSourceSnapshot : NSObject <NSCopying> {
@private
    // Storage, see the implementation. Declared here because the 32-bit runtime has no ivars in @implementation.
    NSMutableArray *_sections;
    NSMutableArray *_items;
    NSMutableArray *_reloadedSections;
    NSMutableArray *_reloadedItems;
}

@property(readonly) NSInteger numberOfItems;
@property(readonly) NSInteger numberOfSections;
@property (readonly, copy, nonnull) NSArray *sectionIdentifiers;
@property (readonly, copy, nonnull) NSArray *itemIdentifiers;

- (NSInteger) numberOfItemsInSection: (nonnull id) sectionIdentifier;
- (nonnull NSArray *) itemIdentifiersInSectionWithIdentifier: (nonnull id) sectionIdentifier;
- (NSInteger) indexOfItemIdentifier: (nonnull id) itemIdentifier;
- (NSInteger) indexOfSectionIdentifier: (nonnull id) sectionIdentifier;
- (nullable id) sectionIdentifierForSectionContainingItemIdentifier: (nonnull id) itemIdentifier;

- (void) appendSectionsWithIdentifiers: (nonnull NSArray *) sectionIdentifiers;
- (void) appendItemsWithIdentifiers: (nonnull NSArray *) identifiers;
- (void) appendItemsWithIdentifiers: (nonnull NSArray *) identifiers intoSectionWithIdentifier: (nonnull id) sectionIdentifier;
- (void) insertSectionsWithIdentifiers: (nonnull NSArray *) sectionIdentifiers beforeSectionWithIdentifier: (nonnull id) toSectionIdentifier;
- (void) insertSectionsWithIdentifiers: (nonnull NSArray *) sectionIdentifiers afterSectionWithIdentifier: (nonnull id) toSectionIdentifier;
- (void) insertItemsWithIdentifiers: (nonnull NSArray *) identifiers beforeItemWithIdentifier: (nonnull id) itemIdentifier;
- (void) insertItemsWithIdentifiers: (nonnull NSArray *) identifiers afterItemWithIdentifier: (nonnull id) itemIdentifier;

- (void) deleteSectionsWithIdentifiers: (nonnull NSArray *) sectionIdentifiers;
- (void) deleteItemsWithIdentifiers: (nonnull NSArray *) identifiers;
- (void) deleteAllItems;

- (void) moveSectionWithIdentifier: (nonnull id) fromSectionIdentifier beforeSectionWithIdentifier: (nonnull id) toSectionIdentifier;
- (void) moveSectionWithIdentifier: (nonnull id) fromSectionIdentifier afterSectionWithIdentifier: (nonnull id) toSectionIdentifier;
- (void) moveItemWithIdentifier: (nonnull id) fromIdentifier beforeItemWithIdentifier: (nonnull id) toIdentifier;
- (void) moveItemWithIdentifier: (nonnull id) fromIdentifier afterItemWithIdentifier: (nonnull id) toIdentifier;

- (void) reloadSectionsWithIdentifiers: (nonnull NSArray *) sectionIdentifiers;
- (void) reloadItemsWithIdentifiers: (nonnull NSArray *) identifiers;

@end

// GUESS (not in the public documentation): reloadSections/reloadItems only mark identifiers. No data source in this
// tree applies a snapshot yet, so the marks are read through these two accessors by whoever adds one.
@interface NSDiffableDataSourceSnapshot (ReloadMarks)
@property(readonly, copy) NSArray *reloadedSectionIdentifiers;
@property(readonly, copy) NSArray *reloadedItemIdentifiers;
@end
