@class NSArray<ObjectType>;
#import <Foundation/NSOrderedCollectionChange.h>
#import <Foundation/NSIndexSet.h>
#import <Foundation/NSEnumerator.h>

NS_HEADER_AUDIT_BEGIN(nullability, sendability)

typedef NS_OPTIONS(NSUInteger, NSOrderedCollectionDifferenceCalculationOptions) {
    // Insertion changes do not store a reference to the inserted object.
    NSOrderedCollectionDifferenceCalculationOmitInsertedObjects = (1 << 0UL),
    // Removal changes do not store a reference to the removed object.
    NSOrderedCollectionDifferenceCalculationOmitRemovedObjects = (1 << 1UL),
    // Assume objects that were uniquely removed and inserted were moved.
    NSOrderedCollectionDifferenceCalculationInferMoves = (1 << 2UL)
};

@interface NSOrderedCollectionDifference<ObjectType> : NSObject <NSFastEnumeration>
{
@private
    NSArray *_removals;
    NSArray *_insertions;
}

- (nonnull instancetype)initWithChanges:(NSArray<NSOrderedCollectionChange<ObjectType> *> *)changes;
- (nonnull instancetype)initWithInsertIndexes:(nonnull NSIndexSet *)inserts
                      insertedObjects:(nullable NSArray<ObjectType> *)insertedObjects
                        removeIndexes:(nonnull NSIndexSet *)removes
                       removedObjects:(nullable NSArray<ObjectType> *)removedObjects
                    additionalChanges:(NSArray<NSOrderedCollectionChange<ObjectType> *> *)changes NS_DESIGNATED_INITIALIZER;
- (nonnull instancetype)initWithInsertIndexes:(nonnull NSIndexSet *)inserts
                      insertedObjects:(nullable NSArray<ObjectType> *)insertedObjects
                        removeIndexes:(nonnull NSIndexSet *)removes
                       removedObjects:(nullable NSArray<ObjectType> *)removedObjects;

@property (strong, readonly) NSArray<NSOrderedCollectionChange<ObjectType> *> *insertions;
@property (strong, readonly) NSArray<NSOrderedCollectionChange<ObjectType> *> *removals;
@property (assign, readonly) BOOL hasChanges;

#if __BLOCKS__
- (nonnull NSOrderedCollectionDifference<id> *)differenceByTransformingChangesWithBlock:(NSOrderedCollectionChange<id> *(NS_NOESCAPE ^)(NSOrderedCollectionChange<ObjectType> *))block;
#endif /* __BLOCKS__ */
- (nonnull instancetype)inverseDifference;

@end

NS_HEADER_AUDIT_END(nullability, sendability)
