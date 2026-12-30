#import <Foundation/NSObject.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSPointerFunctions.h>

@class NSPointerArray;

NS_ASSUME_NONNULL_BEGIN

@class NSArray<ObjectType>, NSPointerFunctions;

@class NSWeakCallback;

struct NSSlice {
    void **items;
    BOOL wantsStrong;
    BOOL wantsWeak;
    BOOL wantsARC;
    BOOL shouldCopyIn;
    BOOL usesStrong;
    BOOL usesWeak;
    BOOL usesARC;
    BOOL usesSentinel;
    BOOL pointerPersonality;
    BOOL integerPersonality;
    BOOL simpleReadClear;
    __unsafe_unretained NSWeakCallback *callback;
    NSUInteger (*sizeFunction)(const void *item);
    NSUInteger (*hashFunction)(const void *item, NSUInteger (*size)(const void *item));
    BOOL (*isEqualFunction)(const void *item1, const void*item2, NSUInteger (*size)(const void *item));
    NSString *(*describeFunction)(const void *item);
    void *(*acquireFunction)(const void *src, NSUInteger (*size)(const void *item), BOOL shouldCopy);
    void (*relinquishFunction)(const void *item, NSUInteger (*size)(const void *item));
    void *(*allocateFunction)(size_t count);
    void (*freeFunction)(void **buffer, NSUInteger size);
    void *(*readAt)(void **ptr, BOOL *wasSentinel);
    void (*clearAt)(void **ptr);
    void (*storeAt)(void **buffer, void *item, NSUInteger index);
};


@interface NSPointerArray : NSObject <NSFastEnumeration, NSCopying, NSSecureCoding>
{
#if __OBJC2__
    struct NSSlice slice;
    NSUInteger count;
    NSUInteger capacity;
    NSUInteger options;
    NSUInteger mutations;
    BOOL needsCompaction;
#endif // the legacy ABI allows no instance state here: see NSConcretePointerArray
}

+ (id)pointerArrayWithOptions:(NSPointerFunctionsOptions)options;
+ (id)pointerArrayWithPointerFunctions:(NSPointerFunctions *)functions;
- (id)initWithOptions:(NSPointerFunctionsOptions)options;
- (id)initWithPointerFunctions:(NSPointerFunctions *)functions;
@property (readonly, strong) NSPointerFunctions *pointerFunctions;
- (nullable void *)pointerAtIndex:(NSUInteger)index;
- (void)addPointer:(nullable void *)pointer;
- (void)removePointerAtIndex:(NSUInteger)index;
- (void)insertPointer:(nullable void *)item atIndex:(NSUInteger)index;
- (void)replacePointerAtIndex:(NSUInteger)index withPointer:(nullable void *)item;
- (void)compact;
@property (readonly) NSUInteger count;
- (void)setCount:(NSUInteger)count;

@end

@interface NSPointerArray (NSPointerArrayDocumented)

+ (id) pointerArrayWithStrongObjects;
+ (id) pointerArrayWithWeakObjects;

@end

@interface NSPointerArray (NSPointerArrayConveniences)

+ (NSPointerArray *)strongObjectsPointerArray;
+ (NSPointerArray *)weakObjectsPointerArray;
@property (readonly, copy) NSArray *allObjects;

@end

NS_ASSUME_NONNULL_END
