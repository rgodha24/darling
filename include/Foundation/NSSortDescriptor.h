#import <Foundation/NSArray.h>
#import <Foundation/NSOrderedSet.h>
#import <Foundation/NSSet.h>

@class NSSortDescriptor;

NS_ASSUME_NONNULL_BEGIN

@class NSString;

@interface NSSortDescriptor : NSObject <NSSecureCoding, NSCopying>
{
    NSUInteger _sortDescriptorFlags;
    NSString *_key;
    SEL _selector;
    id _selectorOrBlock;
}

+ (id)sortDescriptorWithKey:(nullable NSString *)key ascending:(BOOL)ascending;
+ (id)sortDescriptorWithKey:(nullable NSString *)key ascending:(BOOL)ascending selector:(nullable SEL)selector;
#if NS_BLOCKS_AVAILABLE
#if __BLOCKS__
+ (id)sortDescriptorWithKey:(nullable NSString *)key ascending:(BOOL)ascending comparator:(NSComparator)comparator;
#endif /* __BLOCKS__ */
#endif
- (id)initWithKey:(nullable NSString *)key ascending:(BOOL)ascending;
- (id)initWithKey:(nullable NSString *)key ascending:(BOOL)ascending selector:(nullable SEL)selector;
@property(nullable, readonly, copy) NSString *key;
@property(readonly) BOOL ascending;
@property(nullable, readonly) SEL selector;
#if NS_BLOCKS_AVAILABLE
#if __BLOCKS__
- (id)initWithKey:(nullable NSString *)key ascending:(BOOL)ascending comparator:(NSComparator)comparator;
#endif /* __BLOCKS__ */
#if __BLOCKS__
@property(readonly) NSComparator comparator;
#endif /* __BLOCKS__ */
#endif
- (NSComparisonResult)compareObject:(id)obj1 toObject:(id)obj2;
@property(readonly, retain) id reversedSortDescriptor;

@end

@interface NSSet<ObjectType> (NSSortDescriptorSorting)

- (NSArray<ObjectType> *)sortedArrayUsingDescriptors:(NSArray<NSSortDescriptor *> *)sortDescriptors;

@end

@interface NSArray<ObjectType> (NSSortDescriptorSorting)

- (NSArray<ObjectType> *)sortedArrayUsingDescriptors:(NSArray<NSSortDescriptor *> *)sortDescriptors;

@end

@interface NSMutableArray<ObjectType> (NSSortDescriptorSorting)

- (void)sortUsingDescriptors:(NSArray<NSSortDescriptor *> *)sortDescriptors;

@end

@interface NSOrderedSet<ObjectType> (NSSortDescriptorSorting)

- (NSArray<ObjectType> *)sortedArrayUsingDescriptors:(NSArray<NSSortDescriptor *> *)sortDescriptors;

@end

@interface NSMutableOrderedSet<ObjectType> (NSSortDescriptorSorting)

- (void)sortUsingDescriptors:(NSArray<NSSortDescriptor *> *)sortDescriptors;

@end

@interface NSSortDescriptor (NSSortDescriptorSecureCoding)
- (void)allowEvaluation;
@end

NS_ASSUME_NONNULL_END
