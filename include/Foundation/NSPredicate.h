#import <Foundation/NSObject.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSOrderedSet.h>

NS_ASSUME_NONNULL_BEGIN

@class NSDictionary<KeyType, ObjectType>, NSString;

typedef NS_OPTIONS(NSUInteger, NSPredicateEvaluationFlags) {
    NSPredicateEvaluationBlocked = 1 << 0,
};

@interface NSPredicate : NSObject <NSSecureCoding, NSCopying>
{
    NSPredicateEvaluationFlags _predicateFlags;
#if __OBJC2__
    NSUInteger reserved;
#endif
}

+ (NSPredicate *)predicateWithFormat:(NSString *)predicateFormat argumentArray:(nullable NSArray *)arguments;
+ (NSPredicate *)predicateWithFormat:(NSString *)predicateFormat, ...;
+ (NSPredicate *)predicateWithFormat:(NSString *)predicateFormat arguments:(va_list)args;
+ (NSPredicate *)predicateWithValue:(BOOL)value;
#if NS_BLOCKS_AVAILABLE
#if __BLOCKS__
+ (NSPredicate*)predicateWithBlock:(BOOL (^)(id _Nullable evaluatedObject, NSDictionary<NSString *, id> * _Nullable bindings))block;
#endif /* __BLOCKS__ */
#endif

@property (readonly, copy) NSString *predicateFormat;
- (NSPredicate *)predicateWithSubstitutionVariables:(NSDictionary<NSString *, id> *)variables;
- (BOOL)evaluateWithObject:(nullable id)object;
- (BOOL)evaluateWithObject:(nullable id)object substitutionVariables:(nullable NSDictionary<NSString *, id> *)bindings;

- (void)allowEvaluation;

@end

@interface NSArray<ObjectType> (NSPredicateSupport)

- (NSArray<ObjectType> *)filteredArrayUsingPredicate:(NSPredicate *)predicate;

@end

@interface NSMutableArray<ObjectType> (NSPredicateSupport)

- (void)filterUsingPredicate:(NSPredicate *)predicate;

@end

@interface NSSet<ObjectType> (NSPredicateSupport)

- (NSSet<ObjectType> *)filteredSetUsingPredicate:(NSPredicate *)predicate;

@end

@interface NSOrderedSet<ObjectType> (NSPredicateSupport)

- (NSOrderedSet *)filteredOrderedSetUsingPredicate:(NSPredicate *)predicate;

@end

@interface NSMutableSet<ObjectType> (NSPredicateSupport)

- (void)filterUsingPredicate:(NSPredicate *)predicate;

@end

NS_ASSUME_NONNULL_END
